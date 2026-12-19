/* manifest.c - 격리 기록 입출력과 재시작 복구 (FEAT-16) */
#include "filedefencer.h"
#include <fcntl.h>
#include <sys/stat.h>

_Static_assert(sizeof(struct qrecord) == 1200, "qrecord 크기는 고정이어야 한다");

const char *state_name(uint32_t st)
{
    switch (st) {
    case ST_PENDING:
        return "PENDING";
    case ST_QUARANTINED:
        return "QUARANTINED";
    case ST_RELEASED:
        return "RELEASED";
    case ST_ABORTED:
        return "ABORTED";
    case ST_CONFLICT:
        return "CONFLICT";
    default:
        return "UNKNOWN";
    }
}

int manifest_open(const char *qdir)
{
    char path[PATH_MAX + 32];
    snprintf(path, sizeof path, "%s/manifest.bin", qdir);
    return open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
}

/* 끝에 PENDING 레코드를 추가하고 fsync한다. 새 id를 돌려준다. */
int manifest_append_pending(int fd, struct qrecord *r, uint32_t *idp)
{
    struct stat st;
    off_t sz;
    uint32_t id;

    if (fstat(fd, &st) < 0)
        return -1;
    sz = st.st_size;
    if (sz % QREC_SIZE) { /* 이전에 잘린 끝이 남아 있으면 정렬한다 */
        sz -= sz % QREC_SIZE;
        if (ftruncate(fd, sz) < 0)
            return -1;
    }
    id = (uint32_t)(sz / QREC_SIZE) + 1;
    r->magic = QREC_MAGIC;
    r->id = id;
    r->state = ST_PENDING;
    if (quarantine_name_make(id, r->orig_path, r->qname, sizeof r->qname) < 0)
        return -1;
    if (record_lock(fd, id, F_WRLCK) < 0)
        return -1;
    if (pwrite_full(fd, r, (size_t)QREC_SIZE, sz) != (ssize_t)QREC_SIZE || fsync(fd) < 0) {
        int e = errno;
        if (ftruncate(fd, sz) < 0) {
            /* 되돌리기 실패: 다음 시작 때 recover가 잘린 끝을 처리한다 */
        }
        record_lock(fd, id, F_UNLCK);
        errno = e;
        return -1;
    }
    record_lock(fd, id, F_UNLCK);
    *idp = id;
    return 0;
}

int manifest_read(int fd, uint32_t id, struct qrecord *out)
{
    ssize_t n;
    if (id == 0)
        return -1;
    if (record_lock(fd, id, F_RDLCK) < 0)
        return -1;
    n = pread(fd, out, (size_t)QREC_SIZE, (off_t)(id - 1) * QREC_SIZE);
    record_lock(fd, id, F_UNLCK);
    if (n != (ssize_t)QREC_SIZE || out->magic != QREC_MAGIC)
        return -1;
    return 0;
}

/* 레코드의 상태 필드만 갱신하고 fsync한다 */
int manifest_set_state(int fd, uint32_t id, uint32_t state)
{
    struct qrecord r;
    off_t base = (off_t)(id - 1) * QREC_SIZE;
    ssize_t n;
    int rc = -1;

    if (id == 0 || record_lock(fd, id, F_WRLCK) < 0)
        return -1;
    n = pread(fd, &r, (size_t)QREC_SIZE, base);
    if (n == (ssize_t)QREC_SIZE && r.magic == QREC_MAGIC) {
        uint32_t st = state;
        if (pwrite_full(fd, &st, sizeof st, base + (off_t)offsetof(struct qrecord, state)) == (ssize_t)sizeof st &&
            fsync(fd) == 0)
            rc = 0;
    }
    record_lock(fd, id, F_UNLCK);
    return rc;
}

/* 시작할 때 manifest를 점검한다.
 * - 끝이 잘려 있으면 잘린 부분만 버린다.
 * - PENDING 레코드는 원본·격리본의 존재 여부로 정리한다 (어느 쪽 파일도 지우거나 덮어쓰지 않는다). */
int manifest_recover(int fd, const char *qdir, struct ctx *c)
{
    struct stat st;
    uint32_t n, id;
    int pending = 0;

    if (fstat(fd, &st) < 0)
        return -1;
    if (st.st_size % QREC_SIZE) {
        off_t keep = st.st_size - st.st_size % QREC_SIZE;
        log_event(c, FDL_WARN, "manifest 끝이 잘려 있어 불완전한 마지막 레코드를 버립니다 (%lld바이트)",
                  (long long)(st.st_size - keep));
        if (ftruncate(fd, keep) < 0 || fsync(fd) < 0)
            return -1;
        st.st_size = keep;
    }
    n = (uint32_t)(st.st_size / QREC_SIZE);
    if (n == 0)
        return 0;

    for (id = 1; id <= n; id++) {
        struct qrecord r;
        struct stat s1;
        char qpath[PATH_MAX + 160];
        int orig_exists, q_exists;
        uint32_t newstate;
        const char *why;

        if (manifest_read(fd, id, &r) < 0) {
            log_event(c, FDL_ERROR, "manifest 점검: id=%u 레코드가 손상되었습니다 (magic 불일치) -> CORRUPT, 건너뜁니다", id);
            continue;
        }
        if (r.state != ST_PENDING)
            continue;
        pending++;
        orig_exists = lstat(r.orig_path, &s1) == 0;
        snprintf(qpath, sizeof qpath, "%s/%s", qdir, r.qname);
        q_exists = lstat(qpath, &s1) == 0;

        if (orig_exists && !q_exists) {
            newstate = ST_ABORTED;
            why = "원본 있음·격리본 없음 (이동되기 전에 종료됨)";
        } else if (!orig_exists && q_exists) {
            newstate = ST_QUARANTINED;
            why = "원본 없음·격리본 있음 (이동 후 상태 갱신 전에 종료됨)";
        } else if (orig_exists && q_exists) {
            newstate = ST_CONFLICT;
            why = NULL;
        } else {
            newstate = ST_ABORTED;
            why = "원본·격리본 모두 없음 (외부에서 삭제됨)";
        }
        if (manifest_set_state(fd, id, newstate) < 0) {
            log_event(c, FDL_ERROR, "manifest 점검: id=%u 상태 갱신 실패: %s", id, strerror(errno));
            continue;
        }
        if (newstate == ST_CONFLICT)
            log_event(c, FDL_ERROR, "manifest 점검: id=%u 원본과 격리본이 모두 존재 -> CONFLICT (삭제·덮어쓰기 안 함, 직접 확인 필요)", id);
        else
            log_event(c, FDL_INFO, "manifest 점검: id=%u %s -> %s", id, why, state_name(newstate));
    }
    log_event(c, FDL_INFO, "manifest 점검 완료: 레코드 %u개, PENDING %d건 정리", n, pending);
    return pending;
}
