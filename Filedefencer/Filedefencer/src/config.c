/* config.c - 설정 파일 읽기/쓰기와 보호 규칙·정책 검증 (FEAT-01, FEAT-02, FEAT-03)
 *
 * 설정 파일(기본 /etc/filedefencer/filedefencer.conf)은 방화벽의 규칙 파일처럼 서비스가 재시작되어도
 * 규칙과 정책을 유지한다. 형식은 "키=값" 한 줄씩이며 rule=, exclude_ext= 는 여러 번 쓸 수 있다.
 * FILEDEFENCER_ROOT 환경변수를 주면 모든 경로가 그 아래로 옮겨져 root 권한 없이도 쓸 수 있다.
 */
#include "filedefencer.h"
#include <sys/sysmacros.h>
#include <ctype.h>
#include <fcntl.h>
#include <sys/stat.h>

#define DEF_WINDOW 10
#define DEF_WARN 30
#define DEF_DANGER 60

static void msgf(char *msg, size_t n, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void msgf(char *msg, size_t n, const char *fmt, ...)
{
    va_list ap;
    if (!msg || !n)
        return;
    va_start(ap, fmt);
    vsnprintf(msg, n, fmt, ap);
    va_end(ap);
}

static int parse_int(const char *s, long lo, long hi, long *out)
{
    char *end;
    long v;
    if (!s || !*s)
        return -1;
    errno = 0;
    v = strtol(s, &end, 10);
    if (errno || *end != '\0' || v < lo || v > hi)
        return -1;
    *out = v;
    return 0;
}

void cfg_defaults(struct config *cfg)
{
    const char *root = getenv("FILEDEFENCER_ROOT");
    memset(cfg, 0, sizeof *cfg);
    if (root && *root) {
        size_t l = strlen(root);
        snprintf(cfg->root, sizeof cfg->root, "%s", root);
        while (l > 1 && cfg->root[l - 1] == '/')
            cfg->root[--l] = '\0';
        if (!strcmp(cfg->root, "/"))
            cfg->root[0] = '\0';
    }
    snprintf(cfg->confpath, sizeof cfg->confpath, "%s/etc/filedefencer/filedefencer.conf", cfg->root);
    snprintf(cfg->sockpath, sizeof cfg->sockpath, "%s/run/filedefencer/filedefencer.sock", cfg->root);
    snprintf(cfg->lockpath, sizeof cfg->lockpath, "%s/run/filedefencer/filedefencer.pid", cfg->root);
    snprintf(cfg->logpath, sizeof cfg->logpath, "%s/var/log/filedefencer.log", cfg->root);
    snprintf(cfg->qdir, sizeof cfg->qdir, "%s/var/lib/filedefencer/quarantine", cfg->root);
    cfg->window = DEF_WINDOW;
    cfg->warn = DEF_WARN;
    cfg->danger = DEF_DANGER;
    cfg->ent_thresh = 7.2;
}

static void trim(char *s)
{
    size_t l = strlen(s);
    char *p = s;
    while (l && isspace((unsigned char)s[l - 1]))
        s[--l] = '\0';
    while (*p && isspace((unsigned char)*p))
        p++;
    if (p != s)
        memmove(s, p, strlen(p) + 1);
}

static int add_ext(struct config *cfg, const char *e)
{
    char *d;
    if (*e == '.')
        e++;
    if (!*e || strlen(e) >= sizeof cfg->extra_ext[0] || cfg->n_extra_ext >= 16)
        return -1;
    d = cfg->extra_ext[cfg->n_extra_ext++];
    for (; *e; e++)
        *d++ = (char)tolower((unsigned char)*e);
    *d = '\0';
    return 0;
}

/* 설정 파일을 읽어 cfg에 반영한다. 파일이 없으면 기본값 그대로 성공. 형식 오류는 -1(msg에 줄 번호) */
int cfg_load(struct config *cfg, char *msg, size_t n)
{
    FILE *f = fopen(cfg->confpath, "r");
    char line[FD_PATH + 64];
    int ln = 0;
    long v;

    if (!f) {
        if (errno == ENOENT)
            return 0;
        msgf(msg, n, "설정 파일을 읽을 수 없습니다: %s: %s", cfg->confpath, strerror(errno));
        return -1;
    }
    cfg->nrules = 0;
    cfg->n_extra_ext = 0;
    while (fgets(line, sizeof line, f)) {
        char *eq, *key, *val;
        ln++;
        trim(line);
        if (!*line || *line == '#')
            continue;
        eq = strchr(line, '=');
        if (!eq) {
            msgf(msg, n, "설정 파일 %d번째 줄 형식 오류: %s", ln, line);
            fclose(f);
            return -1;
        }
        *eq = '\0';
        key = line;
        val = eq + 1;
        trim(key);
        trim(val);
        if (!strcmp(key, "quarantine")) {
            snprintf(cfg->qdir, sizeof cfg->qdir, "%s", val);
        } else if (!strcmp(key, "log")) {
            snprintf(cfg->logpath, sizeof cfg->logpath, "%s", val);
        } else if (!strcmp(key, "window") || !strcmp(key, "warn") || !strcmp(key, "danger")) {
            long hi = key[0] == 'w' && key[1] == 'i' ? 3600 : 100;
            if (parse_int(val, 1, hi, &v) < 0) {
                msgf(msg, n, "설정 파일 %d번째 줄: %s 값이 올바르지 않습니다: %s", ln, key, val);
                fclose(f);
                return -1;
            }
            if (!strcmp(key, "window"))
                cfg->window = (int)v;
            else if (!strcmp(key, "warn"))
                cfg->warn = (int)v;
            else
                cfg->danger = (int)v;
        } else if (!strcmp(key, "mode")) {
            if (!strcmp(val, "enforce"))
                cfg->dry_run = 0;
            else if (!strcmp(val, "monitor"))
                cfg->dry_run = 1;
            else {
                msgf(msg, n, "설정 파일 %d번째 줄: mode는 enforce 또는 monitor 입니다: %s", ln, val);
                fclose(f);
                return -1;
            }
        } else if (!strcmp(key, "logging")) {
            if (!strcmp(val, "low"))
                cfg->verbose = 0;
            else if (!strcmp(val, "high"))
                cfg->verbose = 1;
            else {
                msgf(msg, n, "설정 파일 %d번째 줄: logging은 low 또는 high 입니다: %s", ln, val);
                fclose(f);
                return -1;
            }
        } else if (!strcmp(key, "hook")) {
            snprintf(cfg->hook, sizeof cfg->hook, "%s", val);
        } else if (!strcmp(key, "exclude_ext")) {
            if (add_ext(cfg, val) < 0) {
                msgf(msg, n, "설정 파일 %d번째 줄: exclude_ext 값이 올바르지 않습니다: %s", ln, val);
                fclose(f);
                return -1;
            }
        } else if (!strcmp(key, "rule")) {
            if (cfg->nrules >= FD_MAX_RULES || strlen(val) >= FD_PATH || val[0] != '/') {
                msgf(msg, n, "설정 파일 %d번째 줄: rule은 절대 경로여야 하고 %d개 이하입니다: %s", ln, FD_MAX_RULES, val);
                fclose(f);
                return -1;
            }
            snprintf(cfg->rules[cfg->nrules++], FD_PATH, "%s", val);
        } else {
            msgf(msg, n, "설정 파일 %d번째 줄: 알 수 없는 키: %s", ln, key);
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    if (cfg->warn >= cfg->danger) {
        msgf(msg, n, "설정 파일: warn(%d)은 danger(%d)보다 작아야 합니다", cfg->warn, cfg->danger);
        return -1;
    }
    return 0;
}

/* 임시 파일에 쓰고 rename 하여 한 번에 교체한다 (쓰다 중단되어도 기존 파일이 깨지지 않는다) */
int cfg_save(const struct config *cfg, char *msg, size_t n)
{
    char tmp[PATH_MAX + 16], dir[PATH_MAX];
    FILE *f;
    int fd, i;

    path_dirname(cfg->confpath, dir, sizeof dir);
    if (mkdir_p(dir, 0755) < 0) {
        msgf(msg, n, "설정 디렉토리를 만들 수 없습니다: %s: %s", dir, strerror(errno));
        return -1;
    }
    snprintf(tmp, sizeof tmp, "%s.tmp", cfg->confpath);
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0 || !(f = fdopen(fd, "w"))) {
        msgf(msg, n, "설정 파일을 저장할 수 없습니다: %s: %s", tmp, strerror(errno));
        if (fd >= 0)
            close(fd);
        return -1;
    }
    fprintf(f, "# filedefencer 설정 파일 (filedefencer 명령이 자동으로 갱신합니다)\n");
    fprintf(f, "quarantine=%s\n", cfg->qdir);
    fprintf(f, "log=%s\n", cfg->logpath);
    fprintf(f, "window=%d\nwarn=%d\ndanger=%d\n", cfg->window, cfg->warn, cfg->danger);
    fprintf(f, "mode=%s\nlogging=%s\n", cfg->dry_run ? "monitor" : "enforce", cfg->verbose ? "high" : "low");
    if (cfg->hook[0])
        fprintf(f, "hook=%s\n", cfg->hook);
    for (i = 0; i < cfg->n_extra_ext; i++)
        fprintf(f, "exclude_ext=%s\n", cfg->extra_ext[i]);
    for (i = 0; i < cfg->nrules; i++)
        fprintf(f, "rule=%s\n", cfg->rules[i]);
    if (fflush(f) != 0 || fsync(fd) != 0 || fclose(f) != 0 || rename(tmp, cfg->confpath) < 0) {
        msgf(msg, n, "설정 파일을 저장할 수 없습니다: %s: %s", cfg->confpath, strerror(errno));
        unlink(tmp);
        return -1;
    }
    return 0;
}

/* 서비스가 쓰는 디렉토리(실행 파일 위치, 로그, 격리 디렉토리)를 만든다 */
int cfg_ensure_dirs(const struct config *cfg, char *msg, size_t n)
{
    char dir[PATH_MAX];
    path_dirname(cfg->sockpath, dir, sizeof dir);
    if (mkdir_p(dir, 0755) < 0) {
        msgf(msg, n, "실행 디렉토리를 만들 수 없습니다: %s: %s", dir, strerror(errno));
        return FD_EXIT_RUN;
    }
    path_dirname(cfg->logpath, dir, sizeof dir);
    if (mkdir_p(dir, 0755) < 0) {
        msgf(msg, n, "로그 디렉토리를 만들 수 없습니다: %s: %s", dir, strerror(errno));
        return FD_EXIT_RUN;
    }
    if (mkdir_p(cfg->qdir, 0700) < 0) {
        msgf(msg, n, "격리 디렉토리를 만들 수 없습니다: %s: %s", cfg->qdir, strerror(errno));
        return FD_EXIT_RUN;
    }
    return FD_EXIT_OK;
}

int rule_contains(const struct config *cfg, const char *path)
{
    int i;
    for (i = 0; i < cfg->nrules; i++)
        if (path_is_within(path, cfg->rules[i]))
            return 1;
    return 0;
}

/* 보호 규칙 추가: 검증 후 cfg->rules에 넣는다. 반환값은 종료 코드(0 성공, 1 사용법, 2 실행 오류) */
int cfg_rule_add(struct config *cfg, const char *dir, char *msg, size_t n, char *real_out)
{
    struct stat st, qs;
    char real[PATH_MAX], qreal[PATH_MAX];
    int i;

    if (!dir || !*dir) {
        msgf(msg, n, "보호할 디렉토리를 지정하세요");
        return FD_EXIT_USAGE;
    }
    if (stat(dir, &st) < 0) {
        msgf(msg, n, "보호 대상을 열 수 없습니다: %s: %s", dir, strerror(errno));
        return FD_EXIT_RUN;
    }
    if (!S_ISDIR(st.st_mode)) {
        msgf(msg, n, "보호 대상이 디렉토리가 아닙니다: %s", dir);
        return FD_EXIT_RUN;
    }
    if (access(dir, R_OK | X_OK) < 0) {
        msgf(msg, n, "보호 대상을 열 수 없습니다: %s: %s", dir, strerror(errno));
        return FD_EXIT_RUN;
    }
    if (!realpath(dir, real) || strlen(real) >= FD_PATH) {
        msgf(msg, n, "보호 대상 경로를 확인할 수 없습니다: %s", dir);
        return FD_EXIT_RUN;
    }
    if (mkdir_p(cfg->qdir, 0700) < 0 || stat(cfg->qdir, &qs) < 0 || !realpath(cfg->qdir, qreal)) {
        msgf(msg, n, "격리 디렉토리를 사용할 수 없습니다: %s: %s", cfg->qdir, strerror(errno));
        return FD_EXIT_RUN;
    }
    if (path_is_within(qreal, real) || path_is_within(real, qreal)) {
        msgf(msg, n, "격리 디렉토리(%s)와 보호 대상(%s)은 서로 겹치면 안 됩니다", qreal, real);
        return FD_EXIT_USAGE;
    }
    if (qs.st_dev != st.st_dev) {
        msgf(msg, n, "격리 디렉토리는 보호 대상과 같은 파일시스템에 있어야 합니다: %s\n"
                     "  보호 대상: %s (장치 %u:%u)\n"
                     "  격리 위치: %s (장치 %u:%u)\n"
                     "  해결: 같은 파일시스템 위의 디렉토리를 보호하거나(예: /var/tmp/sd),\n"
                     "        설정 파일의 quarantine= 를 보호 대상과 같은 파일시스템의 경로로 바꾼 뒤\n"
                     "        서비스를 재시작하세요 (df <경로> 로 파일시스템 확인)",
             dir, real, major(st.st_dev), minor(st.st_dev), qreal, major(qs.st_dev), minor(qs.st_dev));
        return FD_EXIT_RUN;
    }
    for (i = 0; i < cfg->nrules; i++) {
        if (!strcmp(cfg->rules[i], real)) {
            msgf(msg, n, "이미 등록된 규칙입니다: %s", real);
            return FD_EXIT_USAGE;
        }
        if (path_is_within(real, cfg->rules[i]) || path_is_within(cfg->rules[i], real)) {
            msgf(msg, n, "이미 보호 중인 경로와 겹칩니다: %s", cfg->rules[i]);
            return FD_EXIT_USAGE;
        }
    }
    if (cfg->nrules >= FD_MAX_RULES) {
        msgf(msg, n, "규칙은 최대 %d개까지 등록할 수 있습니다", FD_MAX_RULES);
        return FD_EXIT_RUN;
    }
    snprintf(cfg->rules[cfg->nrules++], FD_PATH, "%s", real);
    if (real_out)
        snprintf(real_out, FD_PATH, "%s", real);
    return FD_EXIT_OK;
}

/* 보호 규칙 삭제: arg는 규칙 번호(1부터) 또는 경로 */
int cfg_rule_del(struct config *cfg, const char *arg, char *msg, size_t n, char *removed_out)
{
    char *end;
    long idx = -1;
    int i;
    errno = 0;
    idx = strtol(arg, &end, 10);
    if (errno || *end != '\0' || end == arg) {
        char real[PATH_MAX];
        const char *key = arg;
        idx = -1;
        if (realpath(arg, real))
            key = real; /* 이미 지워진 디렉토리는 realpath가 실패하므로 입력 그대로 비교한다 */
        for (i = 0; i < cfg->nrules; i++)
            if (!strcmp(cfg->rules[i], key) || !strcmp(cfg->rules[i], arg)) {
                idx = i + 1;
                break;
            }
        if (idx < 0) {
            msgf(msg, n, "등록되지 않은 규칙입니다: %s", arg);
            return FD_EXIT_USAGE;
        }
    }
    if (idx < 1 || idx > cfg->nrules) {
        msgf(msg, n, "없는 규칙 번호입니다: %ld (1~%d)", idx, cfg->nrules);
        return FD_EXIT_USAGE;
    }
    if (removed_out)
        snprintf(removed_out, FD_PATH, "%s", cfg->rules[idx - 1]);
    for (i = (int)idx; i < cfg->nrules; i++)
        memcpy(cfg->rules[i - 1], cfg->rules[i], FD_PATH);
    cfg->nrules--;
    return FD_EXIT_OK;
}

int cfg_set_mode(struct config *cfg, const char *v, char *msg, size_t n)
{
    if (!strcmp(v, "enforce"))
        cfg->dry_run = 0;
    else if (!strcmp(v, "monitor"))
        cfg->dry_run = 1;
    else {
        msgf(msg, n, "mode는 enforce(격리 수행) 또는 monitor(탐지만) 입니다: %s", v);
        return FD_EXIT_USAGE;
    }
    return FD_EXIT_OK;
}

int cfg_set_logging(struct config *cfg, const char *v, char *msg, size_t n)
{
    if (!strcmp(v, "low"))
        cfg->verbose = 0;
    else if (!strcmp(v, "high"))
        cfg->verbose = 1;
    else {
        msgf(msg, n, "logging은 low(경고·격리만) 또는 high(모든 이벤트) 입니다: %s", v);
        return FD_EXIT_USAGE;
    }
    return FD_EXIT_OK;
}

int cfg_set_policy(struct config *cfg, const char *key, const char *val, char *msg, size_t n)
{
    long v;
    int nw = cfg->warn, nd = cfg->danger, nwin = cfg->window;
    if (!strcmp(key, "warn")) {
        if (parse_int(val, 1, 100, &v) < 0)
            goto bad;
        nw = (int)v;
    } else if (!strcmp(key, "danger")) {
        if (parse_int(val, 1, 100, &v) < 0)
            goto bad;
        nd = (int)v;
    } else if (!strcmp(key, "window")) {
        if (parse_int(val, 1, 3600, &v) < 0)
            goto bad;
        nwin = (int)v;
    } else {
        msgf(msg, n, "알 수 없는 정책 항목: %s (warn, danger, window)", key);
        return FD_EXIT_USAGE;
    }
    if (nw >= nd) {
        msgf(msg, n, "warn 기준(%d)은 danger 기준(%d)보다 작아야 합니다", nw, nd);
        return FD_EXIT_USAGE;
    }
    cfg->warn = nw;
    cfg->danger = nd;
    cfg->window = nwin;
    return FD_EXIT_OK;
bad:
    msgf(msg, n, "잘못된 값입니다: %s %s (%s)", key, val, !strcmp(key, "window") ? "1~3600 사이의 정수" : "1~100 사이의 정수");
    return FD_EXIT_USAGE;
}
