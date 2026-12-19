/* events.c - inotify 이벤트 읽기·해석, rename 쌍 매칭, 큐 넘침 처리 (FEAT-04, FEAT-05) */
#include "filedefencer.h"
#include <sys/inotify.h>

static void touch_dir(struct ctx *c, const char *path, int64_t now)
{
    window_add(&c->win, K_DIR, path, now);
}

static void set_last(struct ctx *c, const char *path)
{
    snprintf(c->last_path, sizeof c->last_path, "%s", path);
}

/* ---------- 종류별 처리 ---------- */
static void on_create(struct ctx *c, const char *path)
{
    int64_t now = now_mono();
    c->events++;
    if (c->cfg.verbose)
        log_event(c, FDL_DEBUG, "CREATE %s", path);
    touch_dir(c, path, now);
    if (name_is_ransom_note(path)) {
        window_add(&c->win, K_NOTE, path, now);
        cand_add(c, path, CAND_NOTE, now);
        if (c->cfg.verbose)
            log_event(c, FDL_DEBUG, "랜섬 노트 이름 감지: %s", path);
    }
    set_last(c, path);
    score_evaluate(c);
}

static void on_write(struct ctx *c, const char *path)
{
    int64_t now = now_mono();
    c->events++;
    if (c->cfg.verbose)
        log_event(c, FDL_DEBUG, "CLOSE_WRITE %s", path);
    window_add(&c->win, K_MOD, path, now);
    touch_dir(c, path, now);

    if (!is_entropy_exempt(path, &c->cfg)) {
        double e = 0.0;
        int rc = entropy_sample_file(path, &e);
        if (rc == 0) {
            if (c->cfg.verbose)
                log_event(c, FDL_DEBUG, "엔트로피 %.2f bits/byte: %s", e, path);
            if (e >= c->cfg.ent_thresh) {
                window_add(&c->win, K_ENT, path, now);
                cand_add(c, path, CAND_ENT, now);
            }
        } else if (c->cfg.verbose) {
            /* 파일을 열 수 없으면(이미 이름이 바뀌거나 삭제됨) 이벤트만 기록하고 엔트로피 점수에는 반영하지 않는다 */
            log_event(c, FDL_DEBUG, "엔트로피 건너뜀(파일 없음 또는 검사 대상 아님): %s", path);
        }
    }
    set_last(c, path);
    score_evaluate(c);
}

static void on_delete(struct ctx *c, const char *path)
{
    int64_t now = now_mono();
    c->events++;
    if (c->cfg.verbose)
        log_event(c, FDL_DEBUG, "DELETE %s", path);
    window_add(&c->win, K_DEL, path, now);
    touch_dir(c, path, now);
    cand_remove(c, path);
    set_last(c, path);
    score_evaluate(c);
}

static void on_rename(struct ctx *c, const char *old_path, const char *new_path, int isdir)
{
    int64_t now = now_mono();
    int susp;
    if (isdir) {
        watch_handle_dir_move(c, old_path, new_path);
        return;
    }
    c->events++;
    susp = rename_is_suspicious(old_path, new_path);
    if (c->cfg.verbose)
        log_event(c, FDL_DEBUG, "RENAME %s -> %s%s", old_path, new_path, susp ? " (의심)" : "");
    if (susp)
        window_add(&c->win, K_REN, new_path, now);
    touch_dir(c, new_path, now);
    cand_rename(c, old_path, new_path, susp, now);
    set_last(c, new_path);
    score_evaluate(c);
}

/* 짝이 없는 MOVED_TO: 감시 영역 밖에서 들어온 항목 */
static void on_moved_in(struct ctx *c, const char *path, int isdir)
{
    if (isdir) {
        watch_handle_dir_move(c, NULL, path);
        return;
    }
    on_create(c, path);
}

/* 짝이 없는 MOVED_FROM: 감시 영역 밖으로 나간 항목 */
static void on_moved_out(struct ctx *c, const char *path, int isdir)
{
    int64_t now = now_mono();
    if (isdir) {
        watch_handle_dir_move(c, path, NULL);
        return;
    }
    if (sup_check(c, path, now)) { /* 격리 등 filedefencer가 직접 옮긴 파일 */
        if (c->cfg.verbose)
            log_event(c, FDL_DEBUG, "자기 이동 이벤트 무시: %s", path);
        return;
    }
    on_delete(c, path);
}

/* ---------- rename 쌍 매칭 ---------- */
int rename_pair_feed(struct ctx *c, const void *evp, const char *path)
{
    const struct inotify_event *ev = evp;
    int isdir = (ev->mask & IN_ISDIR) != 0;
    int i;

    if (ev->mask & IN_MOVED_FROM) {
        int slot = -1;
        int64_t oldest = INT64_MAX;
        int oldest_i = 0;
        for (i = 0; i < MAX_PEND; i++) {
            if (!c->pend[i].used) {
                slot = i;
                break;
            }
            if (c->pend[i].sec < oldest) {
                oldest = c->pend[i].sec;
                oldest_i = i;
            }
        }
        if (slot < 0) { /* 가득 참: 가장 오래된 항목을 밖으로 나간 것으로 처리 */
            c->pend[oldest_i].used = 0;
            on_moved_out(c, c->pend[oldest_i].path, c->pend[oldest_i].isdir);
            slot = oldest_i;
        }
        c->pend[slot].used = 1;
        c->pend[slot].cookie = ev->cookie;
        c->pend[slot].isdir = isdir;
        c->pend[slot].sec = now_mono();
        snprintf(c->pend[slot].path, sizeof c->pend[slot].path, "%s", path);
        return 0;
    }
    /* IN_MOVED_TO */
    for (i = 0; i < MAX_PEND; i++) {
        if (c->pend[i].used && c->pend[i].cookie == ev->cookie) {
            char old_path[FD_PATH];
            snprintf(old_path, sizeof old_path, "%s", c->pend[i].path);
            c->pend[i].used = 0;
            on_rename(c, old_path, path, isdir);
            return 1;
        }
    }
    on_moved_in(c, path, isdir);
    return 0;
}

/* 짝이 없는 MOVED_FROM을 정리한다. force가 0이면 1초 넘게 기다린 항목만 처리한다. */
void rename_pair_flush(struct ctx *c, int force)
{
    int64_t now = now_mono();
    int i;
    for (i = 0; i < MAX_PEND; i++) {
        if (!c->pend[i].used)
            continue;
        if (force || now - c->pend[i].sec >= 1) {
            char p[FD_PATH];
            int isdir = c->pend[i].isdir;
            snprintf(p, sizeof p, "%s", c->pend[i].path);
            c->pend[i].used = 0;
            on_moved_out(c, p, isdir);
        }
    }
}

/* ---------- 큐 넘침 ---------- */
int handle_overflow(struct ctx *c)
{
    int before = c->wds.count, added;
    int64_t now = now_mono();
    log_event(c, FDL_WARN, "inotify 큐 넘침(IN_Q_OVERFLOW): 이벤트 유실 구간 발생, 이 구간의 집계는 신뢰할 수 없음");
    window_mark_gap(&c->win, now);
    {
        int i;
        for (i = 0; i < c->cfg.nrules; i++)
            watch_add_recursive(c, c->cfg.rules[i]); /* 이미 등록된 디렉토리는 같은 wd가 돌아오므로 중복되지 않는다 */
    }
    added = c->wds.count - before;
    log_event(c, FDL_INFO, "감시 구조 재점검: 누락된 디렉토리 감시 %d개 추가 (유실된 이벤트는 복구되지 않음)", added < 0 ? 0 : added);
    return 0;
}

/* ---------- 읽기·해석 ---------- */
static void handle_one(struct ctx *c, const struct inotify_event *ev)
{
    const char *dir;
    char path[FD_PATH];

    if (ev->mask & IN_Q_OVERFLOW) {
        handle_overflow(c);
        return;
    }
    if (ev->mask & IN_IGNORED) {
        watch_remove_wd(c, ev->wd);
        return;
    }
    if ((ev->mask & IN_DELETE_SELF) || ev->len == 0)
        return;
    dir = wd_table_lookup(&c->wds, ev->wd);
    if (!dir)
        return;
    if (snprintf(path, sizeof path, "%s/%s", dir, ev->name) >= (int)sizeof path) {
        log_event(c, FDL_WARN, "경로가 너무 길어 건너뜀: %s/%s", dir, ev->name);
        return;
    }

    if (ev->mask & (IN_MOVED_FROM | IN_MOVED_TO)) {
        rename_pair_feed(c, ev, path);
    } else if (ev->mask & IN_CREATE) {
        if (ev->mask & IN_ISDIR) {
            c->events++;
            if (c->cfg.verbose)
                log_event(c, FDL_DEBUG, "MKDIR %s", path);
            watch_handle_new_dir(c, ev->wd, ev->name);
        } else {
            on_create(c, path);
        }
    } else if (ev->mask & IN_CLOSE_WRITE) {
        if (!(ev->mask & IN_ISDIR))
            on_write(c, path);
    } else if (ev->mask & IN_DELETE) {
        if (!(ev->mask & IN_ISDIR))
            on_delete(c, path);
    }
}

int event_decode(struct ctx *c, const char *buf, ssize_t len)
{
    size_t off = 0, n = (size_t)len;
    int cnt = 0;
    while (off + sizeof(struct inotify_event) <= n) {
        const struct inotify_event *ev = (const struct inotify_event *)(const void *)(buf + off);
        size_t sz = sizeof *ev + ev->len;
        if (off + sz > n) {
            log_event(c, FDL_ERROR, "잘린 inotify 이벤트를 만났습니다(무시)");
            break;
        }
        handle_one(c, ev);
        cnt++;
        off += sz;
        if (g_stop)
            break;
    }
    return cnt;
}

int event_read_batch(struct ctx *c)
{
    static char buf[65536] __attribute__((aligned(__alignof__(struct inotify_event))));
    int total = 0;
    for (;;) {
        ssize_t n = read(c->ifd, buf, sizeof buf);
        if (n < 0) {
            if (errno == EINTR) {
                if (g_stop)
                    break;
                continue;
            }
            if (errno == EAGAIN)
                break;
            log_event(c, FDL_ERROR, "inotify read 실패: %s", strerror(errno));
            return -1;
        }
        if (n == 0)
            break;
        total += event_decode(c, buf, n);
        if (g_stop)
            break;
    }
    rename_pair_flush(c, 0);
    return total;
}
