/* release.c - 격리 목록 조회와 격리 해제 (FEAT-13) */
#include "filedefencer.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>

/* list: 레코드마다 읽기 잠금(F_RDLCK)을 걸고 읽는다 */
int cmd_list(const struct config *cfg)
{
    char path[PATH_MAX + 32];
    struct stat st;
    uint32_t n, id;
    int fd;

    snprintf(path, sizeof path, "%s/manifest.bin", cfg->qdir);
    printf("%-3s %-12s %-6s %-19s  %s\n", "ID", "STATE", "SIZE", "QUARANTINED_AT", "ORIGINAL_PATH");
    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        if (errno == ENOENT)
            return FD_EXIT_OK; /* 아직 격리 기록이 없음 */
        fprintf(stderr, "filedefencer: manifest를 열 수 없습니다: %s: %s\n", path, strerror(errno));
        return FD_EXIT_RUN;
    }
    if (fstat(fd, &st) < 0) {
        close(fd);
        return FD_EXIT_RUN;
    }
    n = (uint32_t)(st.st_size / QREC_SIZE);
    for (id = 1; id <= n; id++) {
        struct qrecord r;
        if (manifest_read(fd, id, &r) < 0) {
            printf("%-3u %-12s\n", id, "CORRUPT");
            continue;
        }
        {
            char when[32];
            struct tm tm;
            time_t t = (time_t)r.quarantined_at;
            localtime_r(&t, &tm);
            strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &tm);
            printf("%-3u %-12s %-6llu %-19s  %s\n", r.id, state_name(r.state), (unsigned long long)r.size, when,
                   r.orig_path);
        }
    }
    close(fd);
    return FD_EXIT_OK;
}

static int release_fail(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static int release_fail(const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "filedefencer: 격리를 해제할 수 없습니다: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    return FD_EXIT_RELEASE;
}

/* release: 원래 경로가 비어 있을 때만 되돌린다. 기존 파일은 덮어쓰지 않는다. */
int cmd_release(const struct config *cfg)
{
    char path[PATH_MAX + 32], qpath[PATH_MAX + 160];
    struct qrecord r;
    struct stat st, os;
    uint32_t id = cfg->release_id;
    int fd, rc;

    snprintf(path, sizeof path, "%s/manifest.bin", cfg->qdir);
    fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        if (errno == ENOENT)
            return release_fail("격리 기록이 없습니다 (id=%u)", id);
        fprintf(stderr, "filedefencer: manifest를 열 수 없습니다: %s: %s\n", path, strerror(errno));
        return FD_EXIT_RUN;
    }
    if (fstat(fd, &st) < 0) {
        close(fd);
        return FD_EXIT_RUN;
    }
    if (id > (uint32_t)(st.st_size / QREC_SIZE)) {
        close(fd);
        return release_fail("없는 id입니다: %u", id);
    }
    if (record_lock(fd, id, F_WRLCK) < 0) {
        close(fd);
        return FD_EXIT_RUN;
    }
    /* 레코드 잠금을 쥔 채 읽고 검사한다 (manifest_read도 같은 영역에 잠금을 걸지만 같은 프로세스라 문제 없다) */
    if (pread(fd, &r, (size_t)QREC_SIZE, (off_t)(id - 1) * QREC_SIZE) != (ssize_t)QREC_SIZE || r.magic != QREC_MAGIC) {
        record_lock(fd, id, F_UNLCK);
        close(fd);
        return release_fail("id=%u 레코드가 손상되었습니다", id);
    }
    if (r.state != ST_QUARANTINED) {
        record_lock(fd, id, F_UNLCK);
        close(fd);
        if (r.state == ST_RELEASED)
            return release_fail("이미 해제된 id입니다: %u", id);
        if (r.state == ST_CONFLICT)
            return release_fail("충돌(CONFLICT) 상태입니다: id=%u (원본과 격리본을 직접 확인하세요)", id);
        return release_fail("해제할 수 없는 상태입니다: id=%u (%s)", id, state_name(r.state));
    }
    snprintf(qpath, sizeof qpath, "%s/%s", cfg->qdir, r.qname);
    if (lstat(qpath, &st) < 0) {
        record_lock(fd, id, F_UNLCK);
        close(fd);
        return release_fail("격리 파일이 없습니다: %s", qpath);
    }
    if (lstat(r.orig_path, &os) == 0) {
        record_lock(fd, id, F_UNLCK);
        close(fd);
        return release_fail("대상 경로에 이미 파일이 있습니다: %s", r.orig_path);
    }
    /* RENAME_NOREPLACE: 확인과 이동 사이에 같은 이름이 생겨도 덮어쓰지 않는다 */
    rc = renameat2(AT_FDCWD, qpath, AT_FDCWD, r.orig_path, RENAME_NOREPLACE);
    if (rc < 0 && (errno == EINVAL || errno == ENOSYS))
        rc = rename(qpath, r.orig_path); /* 지원하지 않는 파일시스템: 위의 lstat 확인에 의존 */
    if (rc < 0) {
        int e = errno;
        record_lock(fd, id, F_UNLCK);
        close(fd);
        if (e == EEXIST)
            return release_fail("대상 경로에 이미 파일이 있습니다: %s", r.orig_path);
        if (e == EXDEV)
            return release_fail("다른 파일시스템이라 되돌릴 수 없습니다: %s", r.orig_path);
        if (e == ENOENT)
            return release_fail("원래 디렉토리가 없습니다: %s", r.orig_path);
        return release_fail("%s: %s", r.orig_path, strerror(e));
    }
    if (r.ftype == FT_REG && chmod(r.orig_path, (mode_t)(r.mode & 07777)) < 0)
        fprintf(stderr, "filedefencer: 경고: 권한을 되돌리지 못했습니다: %s: %s\n", r.orig_path, strerror(errno));
    record_lock(fd, id, F_UNLCK);
    if (manifest_set_state(fd, id, ST_RELEASED) < 0)
        fprintf(stderr, "filedefencer: 경고: manifest 상태 갱신 실패: %s\n", strerror(errno));
    close(fd);
    if (r.ftype == FT_REG)
        printf("격리 해제 완료: %s (mode %04o)\n", r.orig_path, r.mode & 07777);
    else
        printf("격리 해제 완료: %s (심볼릭 링크)\n", r.orig_path);
    return FD_EXIT_OK;
}
