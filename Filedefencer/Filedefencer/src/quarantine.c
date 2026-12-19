/* quarantine.c - 격리 후보 관리와 의심 파일 격리 (FEAT-12) */
#include "filedefencer.h"
#include <sys/stat.h>
#include <time.h>

/* ---------- 격리 후보 ---------- */
static const char *reason_str(int r)
{
    switch (r) {
    case CAND_ENT:
        return "높은 엔트로피";
    case CAND_RENAME:
        return "의심 이름 변경";
    default:
        return "랜섬 노트";
    }
}

static struct cand *cand_find(struct ctx *c, const char *path)
{
    int i;
    for (i = 0; i < MAX_CAND; i++)
        if (c->cands[i].used && strcmp(c->cands[i].path, path) == 0)
            return &c->cands[i];
    return NULL;
}

void cand_add(struct ctx *c, const char *path, int reason, int64_t now)
{
    struct cand *e = cand_find(c, path);
    int i, victim = 0;
    int64_t oldest = INT64_MAX;

    if (strlen(path) >= sizeof e->path)
        return;
    if (e) {
        e->reason = reason;
        e->sec = now;
        e->done = 0;
        return;
    }
    for (i = 0; i < MAX_CAND; i++) {
        if (!c->cands[i].used) {
            victim = i;
            oldest = -1;
            break;
        }
        if (c->cands[i].sec < oldest) {
            oldest = c->cands[i].sec;
            victim = i;
        }
    }
    e = &c->cands[victim];
    e->used = 1;
    e->done = 0;
    e->reason = reason;
    e->sec = now;
    snprintf(e->path, sizeof e->path, "%s", path);
}

/* 이름이 바뀐 후보는 새 경로로 따라간다. 의심 이름 변경이면 즉시 격리 대상이 된다. */
void cand_rename(struct ctx *c, const char *old_path, const char *new_path, int suspicious, int64_t now)
{
    struct cand *e = cand_find(c, old_path);
    if (e) {
        if (strlen(new_path) >= sizeof e->path)
            return;
        snprintf(e->path, sizeof e->path, "%s", new_path);
        if (suspicious)
            e->reason = CAND_RENAME;
        e->sec = now;
        e->done = 0;
    } else if (suspicious) {
        cand_add(c, new_path, CAND_RENAME, now);
    }
}

void cand_remove(struct ctx *c, const char *path)
{
    struct cand *e = cand_find(c, path);
    if (e)
        e->used = 0;
}

void cand_expire(struct ctx *c, int64_t now)
{
    int i;
    for (i = 0; i < MAX_CAND; i++)
        if (c->cands[i].used && now - c->cands[i].sec > c->cfg.window + 5)
            c->cands[i].used = 0;
    for (i = 0; i < MAX_SUP; i++)
        if (c->sups[i].used && c->sups[i].until < now)
            c->sups[i].used = 0;
}

/* ---------- 자기 이벤트 억제 ---------- */
void sup_add(struct ctx *c, const char *path, int64_t now)
{
    int i, slot = 0;
    for (i = 0; i < MAX_SUP; i++) {
        if (!c->sups[i].used || c->sups[i].until < now) {
            slot = i;
            break;
        }
        if (c->sups[i].until < c->sups[slot].until)
            slot = i;
    }
    c->sups[slot].used = 1;
    c->sups[slot].until = now + 5;
    snprintf(c->sups[slot].path, sizeof c->sups[slot].path, "%s", path);
}

int sup_check(struct ctx *c, const char *path, int64_t now)
{
    int i;
    for (i = 0; i < MAX_SUP; i++)
        if (c->sups[i].used && c->sups[i].until >= now && strcmp(c->sups[i].path, path) == 0)
            return 1;
    return 0;
}

/* ---------- 선택과 실행 ---------- */
/* 지금 격리해도 되는 후보의 인덱스를 모은다 (한 번에 최대 max개).
 * 엔트로피만으로 올라온 후보는 1초 이상 변화가 없을 때만 대상이 된다 (곧 이름이 바뀔 수 있으므로). */
int quarantine_select_candidates(struct ctx *c, int *out_idx, int max)
{
    int i, n = 0;
    int64_t now = now_mono();
    for (i = 0; i < MAX_CAND && n < max; i++) {
        struct cand *e = &c->cands[i];
        if (!e->used || e->done)
            continue;
        if (e->reason == CAND_ENT && now - e->sec < 1)
            continue;
        out_idx[n++] = i;
    }
    return n;
}

void quarantine_process(struct ctx *c)
{
    int idx[256];
    int n = quarantine_select_candidates(c, idx, 256), i;
    for (i = 0; i < n; i++) {
        struct cand *e = &c->cands[idx[i]];
        char path[FD_PATH];
        if (g_stop) /* 진행 중이던 한 건은 끝났으므로 여기서 멈춘다 */
            break;
        snprintf(path, sizeof path, "%s", e->path);
        quarantine_file(c, path, reason_str(e->reason));
        e->done = 1;
    }
}

int quarantine_name_make(uint32_t id, const char *path, char *out, size_t outsz)
{
    const char *base = path_basename(path);
    char name[101];
    snprintf(name, sizeof name, "%s", base); /* 너무 긴 이름은 자른다 */
    if (snprintf(out, outsz, "%06u_%s.q", id, name) >= (int)outsz)
        return -1;
    return 0;
}

/* 테스트용: FILEDEFENCER_CRASH_AT=after_pending|after_rename 이면 그 지점에서 SIGKILL로 죽는다.
 * FILEDEFENCER_CRASH_NTH=N 이면 N번째 격리에서 죽는다 (기본 1). */
static void crash_point(const char *where)
{
    static int calls;
    const char *at = getenv("FILEDEFENCER_CRASH_AT");
    const char *nth = getenv("FILEDEFENCER_CRASH_NTH");
    if (!at || strcmp(at, where) != 0)
        return;
    if (strcmp(where, "after_pending") == 0)
        calls++;
    else if (calls == 0)
        calls = 1;
    if (calls >= (nth ? atoi(nth) : 1))
        kill(getpid(), SIGKILL);
}

/* 반환: 0 격리함, 1 건너뜀(사라짐·특수 파일·dry-run 등), -1 실패 */
int quarantine_file(struct ctx *c, const char *path, const char *reason)
{
    struct stat st;
    struct qrecord rec;
    char qpath[PATH_MAX + 160];
    uint32_t id = 0;
    int ftype;
    int64_t now = now_mono();

    if (lstat(path, &st) < 0) {
        if (errno == ENOENT)
            return 1;
        log_event(c, FDL_WARN, "격리 건너뜀(lstat 실패): %s: %s", path, strerror(errno));
        return -1;
    }
    if (S_ISREG(st.st_mode))
        ftype = FT_REG;
    else if (S_ISLNK(st.st_mode))
        ftype = FT_LNK;
    else {
        log_event(c, FDL_WARN, "격리 건너뜀(특수 파일): %s", path);
        return 1;
    }
    if (strlen(path) >= sizeof rec.orig_path) {
        log_event(c, FDL_WARN, "격리 건너뜀(경로가 너무 김): %s", path);
        return 1;
    }
    if (c->cfg.dry_run) {
        log_event(c, FDL_QUAR, "[dry-run] 격리 대상: %s (%s)", path, reason);
        return 1;
    }

    memset(&rec, 0, sizeof rec);
    rec.mode = (uint32_t)(st.st_mode & 07777);
    rec.uid = (uint32_t)st.st_uid;
    rec.gid = (uint32_t)st.st_gid;
    rec.ftype = (uint32_t)ftype;
    rec.size = (uint64_t)st.st_size;
    rec.quarantined_at = (uint64_t)time(NULL);
    snprintf(rec.orig_path, sizeof rec.orig_path, "%s", path);

    /* (a) PENDING 기록 + fsync */
    if (manifest_append_pending(c->mfd, &rec, &id) < 0) {
        log_event(c, FDL_ERROR, "manifest 기록 실패: %s (격리하지 않음: %s)", strerror(errno), path);
        return -1;
    }
    crash_point("after_pending");

    /* (b) 파일 이동 (같은 파일시스템에서의 rename) */
    snprintf(qpath, sizeof qpath, "%s/%s", c->cfg.qdir, rec.qname);
    sup_add(c, path, now);
    if (rename(path, qpath) < 0) {
        int e = errno;
        manifest_set_state(c->mfd, id, ST_ABORTED);
        if (e == EXDEV)
            log_event(c, FDL_WARN, "격리하지 않음(다른 파일시스템, EXDEV): %s", path);
        else if (e != ENOENT)
            log_event(c, FDL_ERROR, "격리 실패(rename): %s: %s", path, strerror(e));
        return e == ENOENT ? 1 : -1;
    }
    crash_point("after_rename");

    /* 일반 파일만 권한을 0400으로 낮춘다. 심볼릭 링크는 chmod가 대상 파일을 바꾸므로 하지 않는다. */
    if (ftype == FT_REG) {
        struct stat q;
        if (lstat(qpath, &q) == 0 && S_ISREG(q.st_mode)) {
            if (chmod(qpath, 0400) < 0)
                log_event(c, FDL_WARN, "격리 파일 권한 변경 실패: %s: %s", qpath, strerror(errno));
        }
    }

    /* (c) QUARANTINED 로 갱신 */
    if (manifest_set_state(c->mfd, id, ST_QUARANTINED) < 0)
        log_event(c, FDL_ERROR, "manifest 상태 갱신 실패: id=%u: %s", id, strerror(errno));
    c->quarantined++;
    log_event(c, FDL_QUAR, "id=%u %s -> %s", id, path, qpath);
    return 0;
}
