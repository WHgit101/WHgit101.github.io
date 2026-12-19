/* score.c - 위험도 점수와 등급 판정 (FEAT-07) */
#include "filedefencer.h"

const char *level_name(enum fd_level lv)
{
    switch (lv) {
    case LV_WARN:
        return "WARN";
    case LV_DANGER:
        return "DANGER";
    default:
        return "NORMAL";
    }
}

/* min(25,2M) + min(25,3R) + min(30,3H) + min(10,D) + note(10) + dirs>=3(5), 최대 100 */
int score_compute(const struct counters *c)
{
    int s = FD_MIN(25, 2 * c->mod) + FD_MIN(25, 3 * c->ren) + FD_MIN(30, 3 * c->ent) + FD_MIN(10, c->del) +
            (c->note ? 10 : 0) + (c->dirs >= 3 ? 5 : 0);
    return s > 100 ? 100 : s;
}

enum fd_level level_from_score(int score, const struct config *cfg)
{
    if (score >= cfg->danger)
        return LV_DANGER;
    if (score >= cfg->warn)
        return LV_WARN;
    return LV_NORMAL;
}

static void log_score_line(struct ctx *c, enum fd_log_level lvl, int score)
{
    log_event(c, lvl, "score=%d mod=%d ren=%d ent=%d del=%d note=%d dirs=%d%s | 마지막: %s", score, c->cnt.mod,
              c->cnt.ren, c->cnt.ent, c->cnt.del, c->cnt.note, c->cnt.dirs, c->cnt.gap ? " (유실 구간)" : "",
              c->last_path[0] ? c->last_path : "-");
}

/* 등급이 바뀔 때만 경고·훅을 일으킨다. 바뀌었으면 1 */
int level_transition(struct ctx *c, enum fd_level new_level, int score)
{
    enum fd_level old = c->level;
    if (new_level == old)
        return 0;
    c->level = new_level;
    if (new_level == LV_DANGER) {
        log_score_line(c, FDL_DANGER, score);
        if (c->cfg.hook[0])
            alert_run_hook(c, new_level, score);
    } else if (new_level == LV_WARN && old == LV_NORMAL) {
        log_score_line(c, FDL_WARN, score);
    } else if (new_level == LV_WARN) {
        log_event(c, FDL_INFO, "WARN 복귀: score=%d", score);
    } else {
        log_event(c, FDL_INFO, "NORMAL 복귀: score=%d", score);
    }
    return 1;
}

/* 창을 집계하여 점수를 계산하고 등급을 갱신한다. DANGER 상태면 후보를 격리한다. */
void score_evaluate(struct ctx *c)
{
    int64_t now = now_mono();
    int s;
    window_snapshot(&c->win, &c->cnt, now);
    s = score_compute(&c->cnt);
    c->score = s;
    if (s > c->max_score)
        c->max_score = s;
    level_transition(c, level_from_score(s, &c->cfg), s);
    if (c->level == LV_DANGER)
        quarantine_process(c);
}
