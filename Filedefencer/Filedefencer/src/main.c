/* main.c - 서비스의 메인 이벤트 루프, 종료 정리, 진입점 (FEAT-05, FEAT-15) */
#include "filedefencer.h"
#include <poll.h>

/* 메인 루프: poll(inotify_fd, 제어 소켓, 1초). 이벤트가 오면 처리하고 1초마다 창을 갱신한다 */
int monitor_run(struct ctx *c)
{
    struct pollfd pfd[2];
    int64_t last_tick = now_mono();

    pfd[0].fd = c->ifd;
    pfd[0].events = POLLIN;
    pfd[1].fd = c->ctlfd;
    pfd[1].events = POLLIN;
    while (!g_stop) {
        int r = poll(pfd, 2, 1000);
        int64_t now;
        if (g_stop)
            break;
        if (r < 0) {
            if (errno == EINTR) {
                if (g_reload)
                    goto reload; /* SIGHUP */
                continue; /* 시그널: 루프 맨 앞에서 종료 플래그를 다시 확인 */
            }
            log_event(c, FDL_ERROR, "poll 실패: %s", strerror(errno));
            return -1;
        }
        if (r > 0 && (pfd[0].revents & (POLLIN | POLLERR | POLLHUP))) {
            if (event_read_batch(c) < 0)
                return -1;
        }
        if (r > 0 && (pfd[1].revents & POLLIN))
            ctl_handle(c);
    reload:
        if (g_reload) {
            char m[512];
            g_reload = 0;
            log_event(c, FDL_INFO, "SIGHUP 수신: 설정 파일을 다시 읽습니다");
            if (daemon_reload(c, m, sizeof m) != 0)
                log_event(c, FDL_WARN, "%s", m);
        }
        now = now_mono();
        if (now != last_tick) { /* 1초 주기 작업 */
            last_tick = now;
            window_expire(&c->win, now);
            cand_expire(c, now);
            rename_pair_flush(c, 0);
            alert_reap_children(c);
            score_evaluate(c);
        }
    }
    return 0;
}

void cleanup_all(struct ctx *c)
{
    alert_terminate_all(c);
    if (c->cfg.hook[0])
        log_event(c, FDL_INFO, "요약: 이벤트 %ld건, 최고 점수 %d(%s), 격리 %d건, 훅 실행 %d회", c->events, c->max_score,
                  level_name(level_from_score(c->max_score, &c->cfg)), c->quarantined, c->hook_runs);
    else
        log_event(c, FDL_INFO, "요약: 이벤트 %ld건, 최고 점수 %d(%s), 격리 %d건", c->events, c->max_score,
                  level_name(level_from_score(c->max_score, &c->cfg)), c->quarantined);
    ctl_close(c);
    if (c->ifd >= 0)
        close(c->ifd);
    c->ifd = -1;
    wd_table_free(&c->wds);
    window_free(&c->win);
    if (c->mfd >= 0)
        close(c->mfd);
    c->mfd = -1;
    log_close(c);
    if (c->lockfd >= 0)
        close(c->lockfd); /* 잠금 해제 */
    c->lockfd = -1;
}

int main(int argc, char **argv)
{
    return cli_main(argc, argv);
}
