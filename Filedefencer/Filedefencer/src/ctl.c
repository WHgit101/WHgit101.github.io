/* ctl.c - 데몬의 제어 소켓 (FEAT-04). ufw·iptables처럼 명령행 도구가 실행 중인 서비스를 제어한다.
 *
 * 프로토콜: 요청은 "명령\t인자1\t인자2\n" 한 줄, 응답은 첫 줄 "OK" 또는 "ERR <종료코드>" 다음에 본문, 그리고 연결 종료.
 * 소켓 파일 권한은 0600 이므로 서비스를 실행한 사용자(보통 root)만 제어할 수 있다.
 */
#include "filedefencer.h"
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>

int ctl_setup(struct ctx *c)
{
    struct sockaddr_un sa;
    int fd;

    if (strlen(c->cfg.sockpath) >= sizeof sa.sun_path) {
        fprintf(stderr, "filedefencer: 소켓 경로가 너무 깁니다 (%d자 이하): %s\n", (int)sizeof sa.sun_path - 1, c->cfg.sockpath);
        return -1;
    }
    fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return -1;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s", c->cfg.sockpath);
    unlink(c->cfg.sockpath); /* 단일 실행 잠금을 쥐고 있으므로 남은 소켓 파일은 낡은 것이다 */
    if (bind(fd, (struct sockaddr *)&sa, sizeof sa) < 0 || chmod(c->cfg.sockpath, 0600) < 0 || listen(fd, 8) < 0) {
        int e = errno;
        close(fd);
        errno = e;
        return -1;
    }
    c->ctlfd = fd;
    return 0;
}

void ctl_close(struct ctx *c)
{
    if (c->ctlfd >= 0) {
        close(c->ctlfd);
        unlink(c->cfg.sockpath);
    }
    c->ctlfd = -1;
}

int daemon_count_dirs(struct ctx *c, const char *root)
{
    int i, n = 0;
    for (i = 0; i < WD_BUCKETS; i++) {
        struct wd_ent *e;
        for (e = c->wds.tab[i]; e; e = e->next)
            if (path_is_within(e->path, root))
                n++;
    }
    return n;
}

static void app(char *buf, size_t sz, size_t *len, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void app(char *buf, size_t sz, size_t *len, const char *fmt, ...)
{
    va_list ap;
    int r;
    if (*len >= sz)
        return;
    va_start(ap, fmt);
    r = vsnprintf(buf + *len, sz - *len, fmt, ap);
    va_end(ap);
    if (r > 0)
        *len += (size_t)r < sz - *len ? (size_t)r : sz - *len - 1;
}

static void reply(int fd, int code, const char *body)
{
    char head[32];
    int n = code == 0 ? snprintf(head, sizeof head, "OK\n") : snprintf(head, sizeof head, "ERR %d\n", code);
    if (write_full(fd, head, (size_t)n) < 0 || write_full(fd, body, strlen(body)) < 0) {
        /* 클라이언트가 먼저 끊은 경우: 무시 */
    }
}

static void build_status(struct ctx *c, char *out, size_t sz, int verbose)
{
    size_t len = 0;
    long up = (long)(time(NULL) - c->started);
    int i;
    char upstr[48];

    if (up >= 3600)
        snprintf(upstr, sizeof upstr, "%ld시간 %ld분", up / 3600, (up % 3600) / 60);
    else if (up >= 60)
        snprintf(upstr, sizeof upstr, "%ld분 %ld초", up / 60, up % 60);
    else
        snprintf(upstr, sizeof upstr, "%ld초", up);
    app(out, sz, &len, "filedefencer: 실행 중 (pid %d, 가동 %s)\n", (int)getpid(), upstr);
    app(out, sz, &len, "모드:      %s\n", c->cfg.dry_run ? "monitor (탐지만, 격리하지 않음)" : "enforce (위험 시 격리)");
    app(out, sz, &len, "현재 등급: %s (점수 %d)\n", level_name(c->level), c->score);
    app(out, sz, &len, "정책:      창 %d초, WARN %d, DANGER %d\n", c->cfg.window, c->cfg.warn, c->cfg.danger);
    app(out, sz, &len, "격리:      %d건 (이번 실행 중), 격리 디렉토리 %s\n", c->quarantined, c->cfg.qdir);
    app(out, sz, &len, "처리:      이벤트 %ld건, 최고 점수 %d\n", c->events, c->max_score);
    if (verbose) {
        app(out, sz, &len, "로깅:      %s, 로그 파일 %s\n", c->cfg.verbose ? "high" : "low", c->cfg.logpath);
        app(out, sz, &len, "알림 훅:   %s\n", c->cfg.hook[0] ? c->cfg.hook : "(없음)");
        app(out, sz, &len, "제어 소켓: %s\n", c->cfg.sockpath);
    }
    app(out, sz, &len, "보호 규칙: %d개\n", c->cfg.nrules);
    for (i = 0; i < c->cfg.nrules; i++) {
        int d = daemon_count_dirs(c, c->cfg.rules[i]);
        app(out, sz, &len, "  [%d] %s  (감시 디렉토리 %d개%s)\n", i + 1, c->cfg.rules[i], d, d ? "" : ", 비활성");
    }
}

/* 설정 파일을 다시 읽어 규칙·정책 변경을 반영한다 (SIGHUP, reload 명령) */
int daemon_reload(struct ctx *c, char *msg, size_t n)
{
    struct config nc;
    char err[256];
    int i, j, added = 0, removed = 0;

    cfg_defaults(&nc);
    if (cfg_load(&nc, err, sizeof err) < 0) {
        snprintf(msg, n, "설정 파일 오류로 다시 읽지 않았습니다: %s\n", err);
        return FD_EXIT_USAGE;
    }
    if (strcmp(nc.qdir, c->cfg.qdir) || strcmp(nc.logpath, c->cfg.logpath))
        log_event(c, FDL_WARN, "격리 디렉토리·로그 경로 변경은 서비스를 재시작해야 적용됩니다 (기존 설정 유지)");
    for (i = 0; i < c->cfg.nrules; i++) {
        int found = 0;
        for (j = 0; j < nc.nrules; j++)
            if (!strcmp(c->cfg.rules[i], nc.rules[j]))
                found = 1;
        if (!found) {
            watch_handle_dir_move(c, c->cfg.rules[i], NULL);
            log_event(c, FDL_INFO, "보호 규칙 제거: %s", c->cfg.rules[i]);
            removed++;
        }
    }
    for (j = 0; j < nc.nrules; j++) {
        int found = 0;
        for (i = 0; i < c->cfg.nrules; i++)
            if (!strcmp(c->cfg.rules[i], nc.rules[j]))
                found = 1;
        if (!found) {
            int d = watch_add_recursive(c, nc.rules[j]);
            if (d > 0)
                log_event(c, FDL_INFO, "보호 규칙 추가: %s (디렉토리 %d개)", nc.rules[j], d);
            else
                log_event(c, FDL_WARN, "보호 규칙을 적용하지 못했습니다: %s (디렉토리가 없거나 열 수 없음)", nc.rules[j]);
            added++;
        }
    }
    if (nc.window != c->cfg.window) {
        window_free(&c->win);
        if (window_init(&c->win, nc.window) < 0)
            return FD_EXIT_RUN;
    }
    memcpy(c->cfg.rules, nc.rules, sizeof c->cfg.rules);
    c->cfg.nrules = nc.nrules;
    c->cfg.window = nc.window;
    c->cfg.warn = nc.warn;
    c->cfg.danger = nc.danger;
    c->cfg.dry_run = nc.dry_run;
    c->cfg.verbose = nc.verbose;
    memcpy(c->cfg.hook, nc.hook, sizeof c->cfg.hook);
    memcpy(c->cfg.extra_ext, nc.extra_ext, sizeof c->cfg.extra_ext);
    c->cfg.n_extra_ext = nc.n_extra_ext;
    log_event(c, FDL_INFO, "설정 다시 읽기 완료: 규칙 %d개 (추가 %d, 제거 %d), 모드 %s, 창 %d초, WARN %d, DANGER %d", c->cfg.nrules,
              added, removed, c->cfg.dry_run ? "monitor" : "enforce", c->cfg.window, c->cfg.warn, c->cfg.danger);
    snprintf(msg, n, "설정 다시 읽기 완료: 규칙 %d개 (추가 %d, 제거 %d)\n", c->cfg.nrules, added, removed);
    return FD_EXIT_OK;
}

static void persist(struct ctx *c, char *out, size_t sz, size_t *len)
{
    char err[256];
    if (cfg_save(&c->cfg, err, sizeof err) < 0) {
        log_event(c, FDL_WARN, "%s", err);
        app(out, sz, len, "경고: 설정 파일에 저장하지 못했습니다 (%s). 서비스를 다시 시작하면 이 변경은 사라집니다\n", err);
    }
}

void ctl_handle(struct ctx *c)
{
    char req[FD_PATH + 128], out[8192], msg[512];
    char *tok[4] = {0};
    struct timeval tv = {2, 0};
    size_t len = 0;
    ssize_t r;
    int fd, nt = 0, rc = FD_EXIT_OK;
    char *p, *save = NULL;

    fd = accept4(c->ctlfd, NULL, NULL, SOCK_CLOEXEC);
    if (fd < 0)
        return;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    r = recv(fd, req, sizeof req - 1, 0);
    if (r <= 0) {
        close(fd);
        return;
    }
    req[r] = '\0';
    p = strchr(req, '\n');
    if (p)
        *p = '\0';
    for (p = strtok_r(req, "\t", &save); p && nt < 4; p = strtok_r(NULL, "\t", &save))
        tok[nt++] = p;
    out[0] = '\0';
    msg[0] = '\0';

    if (nt == 0) {
        rc = FD_EXIT_USAGE;
        app(out, sizeof out, &len, "빈 요청입니다\n");
    } else if (!strcmp(tok[0], "PING")) {
        app(out, sizeof out, &len, "pong\n");
    } else if (!strcmp(tok[0], "STATUS")) {
        build_status(c, out, sizeof out, nt > 1 && !strcmp(tok[1], "verbose"));
        len = strlen(out);
    } else if (!strcmp(tok[0], "ADD") && nt >= 2) {
        char real[FD_PATH];
        rc = cfg_rule_add(&c->cfg, tok[1], msg, sizeof msg, real);
        if (rc == 0) {
            int d = watch_add_recursive(c, real);
            log_event(c, FDL_INFO, "보호 규칙 추가: %s (디렉토리 %d개)", real, d);
            app(out, sizeof out, &len, "보호 규칙 추가: %s (감시 디렉토리 %d개)\n", real, d);
            if (d == 0)
                app(out, sizeof out, &len, "경고: 감시를 등록하지 못했습니다 (fs.inotify.max_user_watches 확인)\n");
            persist(c, out, sizeof out, &len);
        } else
            app(out, sizeof out, &len, "%s\n", msg);
    } else if (!strcmp(tok[0], "DEL") && nt >= 2) {
        char removed[FD_PATH];
        rc = cfg_rule_del(&c->cfg, tok[1], msg, sizeof msg, removed);
        if (rc == 0) {
            watch_handle_dir_move(c, removed, NULL);
            log_event(c, FDL_INFO, "보호 규칙 제거: %s", removed);
            app(out, sizeof out, &len, "보호 규칙 제거: %s\n", removed);
            persist(c, out, sizeof out, &len);
        } else
            app(out, sizeof out, &len, "%s\n", msg);
    } else if (!strcmp(tok[0], "MODE") && nt >= 2) {
        rc = cfg_set_mode(&c->cfg, tok[1], msg, sizeof msg);
        if (rc == 0) {
            log_event(c, FDL_INFO, "모드 변경: %s", c->cfg.dry_run ? "monitor (탐지만)" : "enforce (격리 수행)");
            app(out, sizeof out, &len, "모드 변경: %s\n", c->cfg.dry_run ? "monitor (탐지만, 격리하지 않음)" : "enforce (위험 시 격리)");
            persist(c, out, sizeof out, &len);
        } else
            app(out, sizeof out, &len, "%s\n", msg);
    } else if (!strcmp(tok[0], "LOGGING") && nt >= 2) {
        rc = cfg_set_logging(&c->cfg, tok[1], msg, sizeof msg);
        if (rc == 0) {
            log_event(c, FDL_INFO, "로깅 수준 변경: %s", c->cfg.verbose ? "high" : "low");
            app(out, sizeof out, &len, "로깅 수준 변경: %s\n", c->cfg.verbose ? "high (모든 이벤트)" : "low (경고·격리만)");
            persist(c, out, sizeof out, &len);
        } else
            app(out, sizeof out, &len, "%s\n", msg);
    } else if (!strcmp(tok[0], "POLICY") && nt >= 3) {
        int old_window = c->cfg.window;
        rc = cfg_set_policy(&c->cfg, tok[1], tok[2], msg, sizeof msg);
        if (rc == 0) {
            if (c->cfg.window != old_window) {
                window_free(&c->win);
                if (window_init(&c->win, c->cfg.window) < 0) {
                    rc = FD_EXIT_RUN;
                    app(out, sizeof out, &len, "창 초기화에 실패했습니다\n");
                }
            }
            if (rc == 0) {
                log_event(c, FDL_INFO, "정책 변경: 창 %d초, WARN %d, DANGER %d", c->cfg.window, c->cfg.warn, c->cfg.danger);
                app(out, sizeof out, &len, "정책 변경: 창 %d초, WARN %d, DANGER %d\n", c->cfg.window, c->cfg.warn, c->cfg.danger);
                persist(c, out, sizeof out, &len);
            }
        } else
            app(out, sizeof out, &len, "%s\n", msg);
    } else if (!strcmp(tok[0], "RELOAD")) {
        rc = daemon_reload(c, msg, sizeof msg);
        app(out, sizeof out, &len, "%s", msg);
    } else {
        rc = FD_EXIT_USAGE;
        app(out, sizeof out, &len, "알 수 없는 요청이거나 인자가 부족합니다\n");
    }
    reply(fd, rc, out);
    close(fd);
}
