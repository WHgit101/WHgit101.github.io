/* cli.c - 명령행 클라이언트 (FEAT-04, FEAT-06). ufw·iptables처럼 서비스를 제어하는 인터페이스를 제공한다.
 *   서비스 수명 주기: start / stop / restart / reload / status
 *   규칙과 정책:      add / delete / mode / policy / logging
 *   조회와 복원:      log / list / release
 */
#include "filedefencer.h"
#include <ctype.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>

void print_usage(FILE *f)
{
    fprintf(f,
            "filedefencer - Linux 실시간 파일 행위 분석 기반 악성 활동 탐지·대응 서비스\n"
            "\n"
            "사용법: filedefencer <명령> [인자]\n"
            "\n"
            "서비스 제어:\n"
            "  start                      서비스를 백그라운드로 시작 (systemd: systemctl start filedefencer)\n"
            "  stop                       서비스 중지\n"
            "  restart                    중지 후 다시 시작\n"
            "  reload                     설정 파일을 다시 읽어 적용 (SIGHUP과 동일)\n"
            "  status [verbose]           서비스 상태, 현재 등급, 보호 규칙 목록\n"
            "\n"
            "규칙과 정책 (서비스 실행 중에는 즉시 적용, 중지 중에는 설정 파일에 저장):\n"
            "  add <디렉토리>             보호 규칙 추가 (하위 디렉토리까지 재귀 감시)\n"
            "  delete <번호|디렉토리>     보호 규칙 삭제\n"
            "  mode <enforce|monitor>     enforce: 위험 시 격리, monitor: 탐지·기록만\n"
            "  policy <warn|danger|window> <값>   점수 기준(1~100), 시간 창(1~3600초)\n"
            "  logging <low|high>         low: 경고·격리만, high: 모든 파일 이벤트\n"
            "\n"
            "조회와 복원:\n"
            "  log [-n 줄수] [-f]         서비스 로그 보기 (-f: 계속 따라가기)\n"
            "  list                       격리된 파일 목록\n"
            "  release <id>               격리 해제 (원래 경로로 복원)\n"
            "\n"
            "  daemon                     포그라운드로 실행 (systemd 유닛용)\n"
            "\n"
            "설정 파일: /etc/filedefencer/filedefencer.conf\n"
            "환경변수 FILEDEFENCER_ROOT=<디렉토리> 를 주면 모든 경로가 그 아래로 옮겨져 root 없이 쓸 수 있다.\n"
            "종료 코드: 0 정상, 1 사용법 오류, 2 실행 오류, 3 이미 실행 중, 4 격리 해제 불가, 5 서비스가 실행 중이 아님\n");
}

static int err(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static int err(const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "filedefencer: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    return FD_EXIT_USAGE;
}

int svc_running(const struct config *cfg, pid_t *pid)
{
    pid_t p = 0;
    int r = lock_query(cfg->lockpath, &p);
    if (pid)
        *pid = p;
    return r;
}

/* 제어 소켓으로 요청을 보내고 응답 본문을 출력한다. 반환값은 종료 코드 */
int ctl_request(const struct config *cfg, const char *req, int *err_code)
{
    struct sockaddr_un sa;
    char buf[8192];
    size_t len = 0;
    ssize_t r;
    int fd, code = 0;
    char *body;

    if (strlen(cfg->sockpath) >= sizeof sa.sun_path)
        return err("소켓 경로가 너무 깁니다: %s", cfg->sockpath) ? FD_EXIT_RUN : 0;
    fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return FD_EXIT_RUN;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s", cfg->sockpath);
    if (connect(fd, (struct sockaddr *)&sa, sizeof sa) < 0) {
        int e = errno;
        close(fd);
        if (e == EACCES || e == EPERM) {
            err("서비스 제어 권한이 없습니다 (%s): 서비스를 시작한 사용자(보통 sudo)로 실행하세요", cfg->sockpath);
            return FD_EXIT_RUN;
        }
        err("서비스가 실행 중이 아닙니다 (start 로 시작하세요)");
        return FD_EXIT_NOSVC;
    }
    if (write_full(fd, req, strlen(req)) < 0) {
        close(fd);
        return FD_EXIT_RUN;
    }
    shutdown(fd, SHUT_WR);
    while (len < sizeof buf - 1 && (r = read(fd, buf + len, sizeof buf - 1 - len)) != 0) {
        if (r < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        len += (size_t)r;
    }
    close(fd);
    buf[len] = '\0';
    body = strchr(buf, '\n');
    if (!body)
        return err("서비스 응답이 올바르지 않습니다") ? FD_EXIT_RUN : 0;
    *body++ = '\0';
    if (!strncmp(buf, "ERR ", 4)) {
        code = atoi(buf + 4);
        fputs("filedefencer: ", stderr);
        fputs(body, stderr);
    } else {
        fputs(body, stdout);
    }
    if (err_code)
        *err_code = code;
    return code;
}

static int load_cfg(struct config *cfg)
{
    char msg[512];
    cfg_defaults(cfg);
    if (cfg_load(cfg, msg, sizeof msg) < 0) {
        fprintf(stderr, "filedefencer: %s\n", msg);
        return FD_EXIT_RUN;
    }
    return 0;
}

static int cmd_start(struct config *cfg)
{
    int pfd[2], status;
    pid_t pid, holder;
    char buf[640];
    size_t len = 0;
    struct pollfd p;
    int code;

    if (svc_running(cfg, &holder)) {
        printf("filedefencer: 이미 실행 중입니다 (pid %d)\n", (int)holder);
        return FD_EXIT_DUP;
    }
    if (pipe(pfd) < 0)
        return err("pipe 실패: %s", strerror(errno)) ? FD_EXIT_RUN : 0;
    fflush(stdout);
    fflush(stderr);
    pid = fork();
    if (pid < 0)
        return err("fork 실패: %s", strerror(errno)) ? FD_EXIT_RUN : 0;
    if (pid == 0) { /* 첫 번째 자식: 세션 리더가 된 뒤 한 번 더 fork 하여 제어 터미널과 완전히 분리한다 */
        int nul, rc;
        close(pfd[0]);
        setsid();
        pid = fork();
        if (pid < 0)
            _exit(FD_EXIT_RUN);
        if (pid > 0)
            _exit(0);
        umask(022);
        if (chdir("/") < 0) {
            /* 작업 디렉토리 이동 실패는 무시 */
        }
        nul = open("/dev/null", O_RDWR);
        if (nul >= 0) {
            dup2(nul, 0);
            dup2(nul, 1);
            dup2(nul, 2);
            if (nul > 2)
                close(nul);
        }
        rc = daemon_run(cfg, pfd[1]);
        _exit(rc);
    }
    close(pfd[1]);
    waitpid(pid, &status, 0);
    p.fd = pfd[0];
    p.events = POLLIN;
    while (len < sizeof buf - 1) {
        ssize_t r;
        if (poll(&p, 1, 10000) <= 0)
            break;
        r = read(pfd[0], buf + len, sizeof buf - 1 - len);
        if (r <= 0)
            break;
        len += (size_t)r;
    }
    close(pfd[0]);
    buf[len] = '\0';
    if (len == 0) {
        fprintf(stderr, "filedefencer: 서비스가 시작되지 않았습니다 (로그 확인: %s)\n", cfg->logpath);
        return FD_EXIT_RUN;
    }
    code = atoi(buf);
    {
        char *m = strchr(buf, '\n');
        m = m ? m + 1 : buf;
        if (code == 0)
            printf("filedefencer: %s\n", m);
        else
            fprintf(stderr, "filedefencer: %s\n", m);
    }
    return code;
}

static int cmd_stop(struct config *cfg, int quiet_if_stopped)
{
    pid_t pid;
    int i;
    if (!svc_running(cfg, &pid)) {
        if (!quiet_if_stopped)
            printf("filedefencer: 이미 중지되어 있습니다\n");
        return FD_EXIT_OK;
    }
    if (kill(pid, SIGTERM) < 0)
        return err("서비스(pid %d)에 신호를 보낼 수 없습니다: %s", (int)pid, strerror(errno)) ? FD_EXIT_RUN : 0;
    for (i = 0; i < 200; i++) { /* 최대 20초: 진행 중인 격리를 마치고 정리할 시간 */
        struct timespec ts = {0, 100 * 1000 * 1000};
        if (!svc_running(cfg, &pid)) {
            printf("filedefencer: 서비스를 중지했습니다\n");
            return FD_EXIT_OK;
        }
        nanosleep(&ts, NULL);
    }
    fprintf(stderr, "filedefencer: 서비스가 종료되지 않았습니다 (pid %d)\n", (int)pid);
    return FD_EXIT_RUN;
}

static int cmd_status(struct config *cfg, const char *opt)
{
    pid_t pid;
    int i;
    if (svc_running(cfg, &pid)) {
        char req[64];
        snprintf(req, sizeof req, "STATUS\t%s\n", opt ? opt : "");
        return ctl_request(cfg, req, NULL);
    }
    printf("filedefencer: 중지됨 (inactive)\n");
    printf("모드:      %s\n", cfg->dry_run ? "monitor" : "enforce");
    printf("정책:      창 %d초, WARN %d, DANGER %d\n", cfg->window, cfg->warn, cfg->danger);
    printf("보호 규칙: %d개 (서비스를 시작하면 적용됩니다)\n", cfg->nrules);
    for (i = 0; i < cfg->nrules; i++)
        printf("  [%d] %s\n", i + 1, cfg->rules[i]);
    printf("설정 파일: %s\n", cfg->confpath);
    return FD_EXIT_OK;
}

static void abs_arg(const char *in, char *out, size_t sz)
{
    char cwd[PATH_MAX];
    size_t cl, il = strlen(in);
    if (in[0] == '/' || isdigit((unsigned char)in[0]) || !getcwd(cwd, sizeof cwd) || (cl = strlen(cwd)) + il + 2 > sz) {
        snprintf(out, sz, "%.*s", (int)(sz - 1), in);
        return;
    }
    memcpy(out, cwd, cl);
    out[cl] = '/';
    memcpy(out + cl + 1, in, il + 1);
}

/* 서비스가 실행 중이면 소켓으로 즉시 적용, 아니면 설정 파일에만 저장한다 */
static int mutate(struct config *cfg, const char *op, const char *a1, const char *a2)
{
    char msg[512], real[FD_PATH], req[FD_PATH + 128];
    int rc = FD_EXIT_OK;
    if (svc_running(cfg, NULL)) {
        if (a2)
            snprintf(req, sizeof req, "%s\t%s\t%s\n", op, a1, a2);
        else
            snprintf(req, sizeof req, "%s\t%s\n", op, a1);
        return ctl_request(cfg, req, NULL);
    }
    msg[0] = '\0';
    if (!strcmp(op, "ADD"))
        rc = cfg_rule_add(cfg, a1, msg, sizeof msg, real);
    else if (!strcmp(op, "DEL"))
        rc = cfg_rule_del(cfg, a1, msg, sizeof msg, real);
    else if (!strcmp(op, "MODE"))
        rc = cfg_set_mode(cfg, a1, msg, sizeof msg);
    else if (!strcmp(op, "LOGGING"))
        rc = cfg_set_logging(cfg, a1, msg, sizeof msg);
    else
        rc = cfg_set_policy(cfg, a1, a2, msg, sizeof msg);
    if (rc) {
        fprintf(stderr, "filedefencer: %s\n", msg);
        return rc;
    }
    if (cfg_save(cfg, msg, sizeof msg) < 0) {
        fprintf(stderr, "filedefencer: %s\n", msg);
        return FD_EXIT_RUN;
    }
    if (!strcmp(op, "ADD"))
        printf("보호 규칙 추가: %s\n", real);
    else if (!strcmp(op, "DEL"))
        printf("보호 규칙 제거: %s\n", real);
    else if (!strcmp(op, "MODE"))
        printf("모드 변경: %s\n", cfg->dry_run ? "monitor" : "enforce");
    else if (!strcmp(op, "LOGGING"))
        printf("로깅 수준 변경: %s\n", cfg->verbose ? "high" : "low");
    else
        printf("정책 변경: 창 %d초, WARN %d, DANGER %d\n", cfg->window, cfg->warn, cfg->danger);
    printf("(서비스가 중지되어 있어 설정 파일에만 저장했습니다. start 때 적용됩니다)\n");
    return FD_EXIT_OK;
}

/* 로그 보기: 마지막 n줄을 출력하고, follow면 새 줄을 계속 따라간다 */
static volatile sig_atomic_t g_quit;
static void quit_handler(int s)
{
    (void)s;
    g_quit = 1;
}

static int cmd_log(struct config *cfg, int nlines, int follow)
{
    int fd = open(cfg->logpath, O_RDONLY | O_CLOEXEC);
    struct stat st;
    off_t start, pos;
    char *buf, *p;
    ssize_t r;
    size_t cap, len;
    int lines = 0;

    if (fd < 0) {
        if (errno == ENOENT) {
            printf("filedefencer: 아직 로그가 없습니다 (%s)\n", cfg->logpath);
            return FD_EXIT_OK;
        }
        return err("로그 파일을 열 수 없습니다: %s: %s", cfg->logpath, strerror(errno)) ? FD_EXIT_RUN : 0;
    }
    if (fstat(fd, &st) < 0) {
        close(fd);
        return FD_EXIT_RUN;
    }
    start = st.st_size > 262144 ? st.st_size - 262144 : 0;
    cap = (size_t)(st.st_size - start);
    buf = malloc(cap + 1);
    if (!buf) {
        close(fd);
        return FD_EXIT_RUN;
    }
    len = 0;
    while (len < cap && (r = pread(fd, buf + len, cap - len, start + (off_t)len)) > 0)
        len += (size_t)r;
    buf[len] = '\0';
    p = buf + len;
    if (len && p[-1] == '\n')
        p--;
    while (p > buf && lines < nlines) {
        p--;
        if (*p == '\n')
            lines++;
    }
    if (lines >= nlines && *p == '\n')
        p++;
    fputs(p, stdout);
    free(buf);
    pos = start + (off_t)len;
    if (follow) {
        struct sigaction sa;
        char tmp[4096];
        memset(&sa, 0, sizeof sa);
        sa.sa_handler = quit_handler;
        sigaction(SIGINT, &sa, NULL);
        sigaction(SIGTERM, &sa, NULL);
        fflush(stdout);
        while (!g_quit) {
            struct timespec ts = {0, 300 * 1000 * 1000};
            while ((r = pread(fd, tmp, sizeof tmp, pos)) > 0) {
                if (write_full(1, tmp, (size_t)r) < 0)
                    g_quit = 1;
                pos += r;
            }
            nanosleep(&ts, NULL);
        }
    }
    close(fd);
    return FD_EXIT_OK;
}

int cli_main(int argc, char **argv)
{
    struct config cfg;
    const char *sub;
    int rc;

    if (argc < 2) {
        print_usage(stderr);
        return FD_EXIT_USAGE;
    }
    sub = argv[1];
    if (!strcmp(sub, "-h") || !strcmp(sub, "--help") || !strcmp(sub, "help")) {
        print_usage(stdout);
        return FD_EXIT_OK;
    }
    rc = load_cfg(&cfg);
    if (rc)
        return rc;

    if (!strcmp(sub, "daemon")) {
        if (argc != 2)
            return err("daemon 에는 인자가 없습니다");
        return daemon_run(&cfg, -1);
    }
    if (!strcmp(sub, "start")) {
        if (argc != 2)
            return err("start 에는 인자가 없습니다");
        return cmd_start(&cfg);
    }
    if (!strcmp(sub, "stop")) {
        if (argc != 2)
            return err("stop 에는 인자가 없습니다");
        return cmd_stop(&cfg, 0);
    }
    if (!strcmp(sub, "restart")) {
        if (argc != 2)
            return err("restart 에는 인자가 없습니다");
        rc = cmd_stop(&cfg, 1);
        return rc ? rc : cmd_start(&cfg);
    }
    if (!strcmp(sub, "reload")) {
        if (argc != 2)
            return err("reload 에는 인자가 없습니다");
        if (!svc_running(&cfg, NULL)) {
            fprintf(stderr, "filedefencer: 서비스가 실행 중이 아닙니다 (start 로 시작하세요)\n");
            return FD_EXIT_NOSVC;
        }
        return ctl_request(&cfg, "RELOAD\n", NULL);
    }
    if (!strcmp(sub, "status")) {
        if (argc > 3 || (argc == 3 && strcmp(argv[2], "verbose") && strcmp(argv[2], "numbered")))
            return err("사용법: status [verbose]");
        return cmd_status(&cfg, argc == 3 && !strcmp(argv[2], "verbose") ? "verbose" : NULL);
    }
    if (!strcmp(sub, "add")) {
        char a[FD_PATH];
        if (argc != 3)
            return err("사용법: add <디렉토리>");
        abs_arg(argv[2], a, sizeof a);
        return mutate(&cfg, "ADD", a, NULL);
    }
    if (!strcmp(sub, "delete") || !strcmp(sub, "del")) {
        char a[FD_PATH];
        if (argc != 3)
            return err("사용법: delete <번호|디렉토리>");
        abs_arg(argv[2], a, sizeof a);
        return mutate(&cfg, "DEL", a, NULL);
    }
    if (!strcmp(sub, "mode")) {
        if (argc != 3)
            return err("사용법: mode <enforce|monitor>");
        return mutate(&cfg, "MODE", argv[2], NULL);
    }
    if (!strcmp(sub, "logging")) {
        if (argc != 3)
            return err("사용법: logging <low|high>");
        return mutate(&cfg, "LOGGING", argv[2], NULL);
    }
    if (!strcmp(sub, "policy")) {
        if (argc != 4)
            return err("사용법: policy <warn|danger|window> <값>");
        return mutate(&cfg, "POLICY", argv[2], argv[3]);
    }
    if (!strcmp(sub, "log")) {
        int n = 20, follow = 0, i;
        for (i = 2; i < argc; i++) {
            if (!strcmp(argv[i], "-f"))
                follow = 1;
            else if (!strcmp(argv[i], "-n") && i + 1 < argc) {
                char *end;
                long v = strtol(argv[++i], &end, 10);
                if (*end || v < 1 || v > 100000)
                    return err("잘못된 줄 수: %s", argv[i]);
                n = (int)v;
            } else
                return err("사용법: log [-n 줄수] [-f]");
        }
        return cmd_log(&cfg, n, follow);
    }
    if (!strcmp(sub, "list")) {
        if (argc != 2)
            return err("list 에는 인자가 없습니다");
        return cmd_list(&cfg);
    }
    if (!strcmp(sub, "release")) {
        char *end;
        long v;
        if (argc != 3)
            return err("사용법: release <id>");
        errno = 0;
        v = strtol(argv[2], &end, 10);
        if (errno || *end || v < 1 || v > 2000000000L)
            return err("잘못된 id: %s", argv[2]);
        cfg.release_id = (uint32_t)v;
        return cmd_release(&cfg);
    }
    fprintf(stderr, "filedefencer: 알 수 없는 명령: %s\n", sub);
    print_usage(stderr);
    return FD_EXIT_USAGE;
}
