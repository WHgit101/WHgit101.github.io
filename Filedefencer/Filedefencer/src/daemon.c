/* daemon.c - 서비스 본체: 초기화 순서, 준비 완료 보고 (FEAT-04, FEAT-05) */
#include "filedefencer.h"
#include <time.h>

static void report(int fd, int code, const char *text)
{
    char buf[1100];
    int n = snprintf(buf, sizeof buf, "%d\n%.1000s", code, text);
    if (fd >= 0) {
        if (write_full(fd, buf, (size_t)n) < 0) {
            /* 부모가 먼저 종료한 경우: 무시 */
        }
        close(fd);
    } else if (code != 0) {
        fprintf(stderr, "filedefencer: %s\n", text);
    }
}

/* report_fd: start 명령이 만든 파이프(준비 결과를 부모에게 알림), 포그라운드 실행이면 -1 */
int daemon_run(struct config *cfg, int report_fd)
{
    static struct ctx c;
    char msg[1024];
    pid_t holder = 0;
    int rc, i, total = 0;

    memset(&c, 0, sizeof c);
    c.cfg = *cfg;
    c.ifd = c.logfd = c.mfd = c.lockfd = c.ctlfd = -1;
    c.started = time(NULL);

    rc = cfg_ensure_dirs(&c.cfg, msg, sizeof msg);
    if (rc) {
        report(report_fd, rc, msg);
        return rc;
    }
    c.lockfd = lock_acquire_instance(c.cfg.lockpath, &holder);
    if (c.lockfd < 0) {
        if (holder > 0)
            snprintf(msg, sizeof msg, "이미 실행 중입니다 (pid %d)", (int)holder);
        else
            snprintf(msg, sizeof msg, "pid 파일을 사용할 수 없습니다: %.300s: %s", c.cfg.lockpath, strerror(errno));
        report(report_fd, holder > 0 ? FD_EXIT_DUP : FD_EXIT_RUN, msg);
        return holder > 0 ? FD_EXIT_DUP : FD_EXIT_RUN;
    }
    log_open(&c, c.cfg.logpath);

    c.mfd = manifest_open(c.cfg.qdir);
    if (c.mfd < 0) {
        snprintf(msg, sizeof msg, "manifest를 열 수 없습니다: %s", strerror(errno));
        report(report_fd, FD_EXIT_RUN, msg);
        cleanup_all(&c);
        return FD_EXIT_RUN;
    }
    if (manifest_recover(c.mfd, c.cfg.qdir, &c) < 0) {
        snprintf(msg, sizeof msg, "manifest 점검 실패: %s", strerror(errno));
        report(report_fd, FD_EXIT_RUN, msg);
        cleanup_all(&c);
        return FD_EXIT_RUN;
    }
    if (signals_install(&c) < 0 || inotify_setup(&c) < 0 || window_init(&c.win, c.cfg.window) < 0 || ctl_setup(&c) < 0) {
        snprintf(msg, sizeof msg, "서비스 초기화에 실패했습니다: %s", strerror(errno));
        report(report_fd, FD_EXIT_RUN, msg);
        cleanup_all(&c);
        return FD_EXIT_RUN;
    }
    for (i = 0; i < c.cfg.nrules; i++) {
        int d = watch_add_recursive(&c, c.cfg.rules[i]);
        total += d;
        if (d == 0)
            log_event(&c, FDL_WARN, "보호 규칙을 적용하지 못했습니다: %s (디렉토리가 없거나 열 수 없음)", c.cfg.rules[i]);
    }
    log_event(&c, FDL_INFO, "서비스 시작: pid %d, 규칙 %d개 (감시 디렉토리 %d개), 모드 %s, 창 %d초, WARN %d, DANGER %d", (int)getpid(),
              c.cfg.nrules, total, c.cfg.dry_run ? "monitor" : "enforce", c.cfg.window, c.cfg.warn, c.cfg.danger);
    if (c.watch_fail > 0)
        log_event(&c, FDL_WARN, "감시하지 못한 디렉토리 %d개 (fs.inotify.max_user_watches 확인). 등록된 디렉토리만 감시합니다", c.watch_fail);

    snprintf(msg, sizeof msg, "서비스를 시작했습니다 (pid %d, 보호 규칙 %d개)", (int)getpid(), c.cfg.nrules);
    report(report_fd, 0, msg);

    rc = monitor_run(&c);
    if (g_stop)
        log_event(&c, FDL_INFO, "%s 수신, 종료 절차 시작", g_signo == SIGTERM ? "SIGTERM" : "SIGINT");
    cleanup_all(&c);
    return rc < 0 ? FD_EXIT_RUN : FD_EXIT_OK;
}
