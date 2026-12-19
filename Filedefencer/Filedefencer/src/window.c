/* window.c - 시간 창 이벤트 집계 (FEAT-06). 시간은 CLOCK_MONOTONIC 초 단위 */
#include "filedefencer.h"

int window_init(struct window *w, int seconds)
{
    memset(w, 0, sizeof *w);
    w->b = calloc((size_t)seconds, sizeof *w->b);
    if (!w->b)
        return -1;
    w->n = seconds;
    sm_init(&w->mods);
    sm_init(&w->ents);
    sm_init(&w->dirs);
    return 0;
}

static struct bucket *bucket_for(struct window *w, int64_t now)
{
    struct bucket *b = &w->b[(size_t)(now % w->n)];
    if (b->sec != now) {
        memset(b, 0, sizeof *b);
        b->sec = now;
    }
    return b;
}

/* 이벤트를 현재 버킷에 더한다. 새로 센 경우 1, 이미 센 파일이면 0을 반환한다. */
int window_add(struct window *w, enum fd_kind kind, const char *path, int64_t now)
{
    struct bucket *b = bucket_for(w, now);
    char dir[FD_PATH];

    /* 쓰기·엔트로피는 같은 경로를 창 안에서 한 번만 센다 */
    switch (kind) {
    case K_MOD:
        if (!sm_touch(&w->mods, path, now, w->n))
            return 0;
        b->mod++;
        return 1;
    case K_ENT:
        if (!sm_touch(&w->ents, path, now, w->n))
            return 0;
        b->ent++;
        return 1;
    case K_REN:
        b->ren++;
        return 1;
    case K_DEL:
        b->del++;
        return 1;
    case K_NOTE:
        b->note = 1;
        return 1;
    case K_DIR:
        path_dirname(path, dir, sizeof dir);
        sm_set(&w->dirs, dir, now);
        return 1;
    }
    return 0;
}

/* 창 밖으로 밀려난 항목을 정리한다 (1초 주기) */
void window_expire(struct window *w, int64_t now)
{
    int64_t cutoff = now - w->n;
    sm_prune(&w->mods, cutoff);
    sm_prune(&w->ents, cutoff);
    sm_prune(&w->dirs, cutoff);
}

/* 큐 넘침이 발생한 시점부터 창 길이 동안 '유실 구간'으로 표시한다 */
void window_mark_gap(struct window *w, int64_t now)
{
    w->gap_until = now + w->n;
}

void window_snapshot(const struct window *w, struct counters *out, int64_t now)
{
    int i;
    memset(out, 0, sizeof *out);
    for (i = 0; i < w->n; i++) {
        const struct bucket *b = &w->b[i];
        if (b->sec > now - w->n && b->sec <= now) {
            out->mod += b->mod;
            out->ren += b->ren;
            out->ent += b->ent;
            out->del += b->del;
            if (b->note)
                out->note = 1;
        }
    }
    out->dirs = sm_live(&w->dirs, now - w->n);
    out->gap = w->gap_until > now;
}

void window_free(struct window *w)
{
    free(w->b);
    w->b = NULL;
    sm_free(&w->mods);
    sm_free(&w->ents);
    sm_free(&w->dirs);
}
