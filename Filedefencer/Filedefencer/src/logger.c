/* logger.c - 콘솔(stderr)과 로그 파일에 같은 형식으로 기록 (FEAT-10) */
#include "filedefencer.h"
#include <fcntl.h>
#include <time.h>

int log_open(struct ctx *c, const char *path)
{
    c->logfd = -1;
    if (!path || !*path)
        return 0;
    c->logfd = open(path, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
    if (c->logfd < 0) {
        fprintf(stderr, "filedefencer: 로그 파일을 열 수 없어 콘솔에만 기록합니다: %s: %s\n", path, strerror(errno));
        return -1;
    }
    return 0;
}

static const char *lvl_str(enum fd_log_level l)
{
    switch (l) {
    case FDL_DEBUG:
        return "DEBUG";
    case FDL_INFO:
        return "INFO";
    case FDL_WARN:
        return "WARN";
    case FDL_DANGER:
        return "DANGER";
    case FDL_QUAR:
        return "QUAR";
    case FDL_ALERT:
        return "ALERT";
    default:
        return "ERROR";
    }
}

void log_event(struct ctx *c, enum fd_log_level lvl, const char *fmt, ...)
{
    char line[4096];
    char msg[3800];
    struct tm tm;
    time_t t = time(NULL);
    va_list ap;
    int n;

    if (lvl == FDL_DEBUG && !c->cfg.verbose)
        return;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    localtime_r(&t, &tm);
    n = snprintf(line, sizeof line, "[%04d-%02d-%02d %02d:%02d:%02d] %-6s %s\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                 tm.tm_hour, tm.tm_min, tm.tm_sec, lvl_str(lvl), msg);
    if (n < 0)
        return;
    if ((size_t)n >= sizeof line) {
        n = (int)sizeof line - 1;
        line[n - 1] = '\n';
    }
    if (write_full(2, line, (size_t)n) < 0 && errno != EPIPE) {
        /* 콘솔 기록 실패는 무시 */
    }
    if (c->logfd >= 0 && write_full(c->logfd, line, (size_t)n) < 0) {
        fprintf(stderr, "filedefencer: 로그 파일 쓰기 실패: %s (이후 파일 기록 중단)\n", strerror(errno));
        close(c->logfd);
        c->logfd = -1;
    }
}

void log_close(struct ctx *c)
{
    if (c->logfd >= 0) {
        fsync(c->logfd);
        close(c->logfd);
        c->logfd = -1;
    }
}
