/* alert.c - 외부 알림 훅 실행과 자식 회수 (FEAT-11, 선택 기능) */
#include "filedefencer.h"
#include <sys/wait.h>
#include <time.h>

extern char **environ;

static void remove_hook(struct ctx *c, int i)
{
    c->hooks[i] = c->hooks[--c->nhooks];
}

int alert_run_hook(struct ctx *c, enum fd_level lvl, int score)
{
    pid_t pid;
    if (c->nhooks >= MAX_HOOKS) {
        log_event(c, FDL_WARN, "훅 동시 실행 한도(%d) 초과: 이번 호출은 건너뜁니다", MAX_HOOKS);
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        log_event(c, FDL_ERROR, "훅 fork 실패: %s", strerror(errno));
        return -1;
    }
    if (pid == 0) {
        char lv[64], sc[64], dir[PATH_MAX + 32];
        char *argv[2];
        char **envp;
        size_t n = 0, i;
        while (environ && environ[n])
            n++;
        envp = malloc((n + 4) * sizeof *envp);
        if (!envp)
            _exit(127);
        for (i = 0; i < n; i++)
            envp[i] = environ[i];
        snprintf(lv, sizeof lv, "FILEDEFENCER_LEVEL=%s", level_name(lvl));
        snprintf(sc, sizeof sc, "FILEDEFENCER_SCORE=%d", score);
        {
            char d[FD_PATH];
            path_dirname(c->last_path, d, sizeof d);
            snprintf(dir, sizeof dir, "FILEDEFENCER_DIR=%s", d);
        }
        envp[n++] = lv;
        envp[n++] = sc;
        envp[n++] = dir;
        envp[n] = NULL;
        argv[0] = c->cfg.hook;
        argv[1] = NULL;
        execve(c->cfg.hook, argv, envp);
        _exit(127);
    }
    c->hooks[c->nhooks++] = pid;
    c->hook_runs++;
    log_event(c, FDL_ALERT, "훅 실행: %s (pid=%d, level=%s, score=%d)", c->cfg.hook, (int)pid, level_name(lvl), score);
    return (int)pid;
}

/* 종료한 훅 자식을 waitpid(WNOHANG)로 회수한다 (메인 루프가 1초마다 호출) */
void alert_reap_children(struct ctx *c)
{
    int i = 0;
    while (i < c->nhooks) {
        int st = 0;
        pid_t r = waitpid(c->hooks[i], &st, WNOHANG);
        if (r == c->hooks[i]) {
            log_event(c, FDL_ALERT, "훅 종료: pid=%d status=%d", (int)r, WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
            remove_hook(c, i);
        } else if (r < 0 && errno != EINTR) {
            remove_hook(c, i);
        } else {
            i++;
        }
    }
}

/* 종료 시 남은 훅에 SIGTERM을 보내고 모두 회수한다 */
void alert_terminate_all(struct ctx *c)
{
    int i, n = c->nhooks, tries;
    if (n == 0)
        return;
    for (i = 0; i < c->nhooks; i++)
        kill(c->hooks[i], SIGTERM); /* 이미 끝났으면 ESRCH, 무시 */
    for (tries = 0; tries < 40 && c->nhooks > 0; tries++) {
        i = 0;
        while (i < c->nhooks) {
            int st;
            pid_t r = waitpid(c->hooks[i], &st, WNOHANG);
            if (r == c->hooks[i] || (r < 0 && errno != EINTR))
                remove_hook(c, i);
            else
                i++;
        }
        if (c->nhooks > 0) {
            struct timespec ts = {0, 50 * 1000 * 1000};
            nanosleep(&ts, NULL);
        }
    }
    for (i = 0; i < c->nhooks; i++) { /* SIGTERM을 무시한 자식은 강제 종료 */
        int st;
        kill(c->hooks[i], SIGKILL);
        waitpid(c->hooks[i], &st, 0);
    }
    c->nhooks = 0;
    log_event(c, FDL_INFO, "훅 자식 %d개에 SIGTERM 전달, 회수 완료", n);
}
