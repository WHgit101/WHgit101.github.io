/* filedefencer.h - Linux 실시간 파일 행위 분석 기반 악성 활동 탐지 및 대응 서비스 */
#ifndef FILEDEFENCER_H
#define FILEDEFENCER_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define FD_PATH 1024 /* 내부에서 다루는 경로 길이 상한 (manifest 레코드와 동일) */
#define FD_MIN(a, b) ((a) < (b) ? (a) : (b))

/* 종료 코드 */
#define FD_EXIT_OK 0
#define FD_EXIT_USAGE 1
#define FD_EXIT_RUN 2
#define FD_EXIT_DUP 3
#define FD_EXIT_RELEASE 4
#define FD_EXIT_NOSVC 5 /* 서비스가 실행 중이 아님 */
#define FD_MAX_RULES 32

enum fd_cmd {
    CMD_NONE = 0, CMD_DAEMON, CMD_START, CMD_STOP, CMD_RESTART, CMD_RELOAD, CMD_STATUS, CMD_ADD, CMD_DELETE,
    CMD_MODE, CMD_POLICY, CMD_LOGGING, CMD_LOG, CMD_LIST, CMD_RELEASE
};
enum fd_level { LV_NORMAL = 0, LV_WARN = 1, LV_DANGER = 2 };
enum fd_log_level { FDL_DEBUG, FDL_INFO, FDL_WARN, FDL_DANGER, FDL_QUAR, FDL_ALERT, FDL_ERROR };
enum fd_kind { K_MOD, K_REN, K_ENT, K_DEL, K_NOTE, K_DIR };
enum { CAND_ENT = 1, CAND_RENAME = 2, CAND_NOTE = 3 };

/* manifest 상태 */
enum { ST_PENDING = 0, ST_QUARANTINED = 1, ST_RELEASED = 2, ST_ABORTED = 3, ST_CONFLICT = 4 };
#define FT_REG 1
#define FT_LNK 2
#define QREC_MAGIC 0x46445144u /* 'FDQD' */

struct qrecord {
    uint32_t magic;
    uint32_t id;
    uint32_t state;
    uint32_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t ftype;
    uint32_t reserved; /* 32/64비트에서 레이아웃을 같게 하기 위한 패딩 */
    uint64_t size;
    uint64_t quarantined_at;
    char orig_path[FD_PATH];
    char qname[128];
};
#define QREC_SIZE ((off_t)sizeof(struct qrecord))

struct config {
    enum fd_cmd cmd;
    /* 경로: FILEDEFENCER_ROOT(기본 "")를 앞에 붙인 서비스 파일 위치 */
    char root[512];
    char confpath[PATH_MAX], sockpath[PATH_MAX], lockpath[PATH_MAX], logpath[PATH_MAX], qdir[PATH_MAX];
    /* 정책 (설정 파일에 저장되는 값) */
    int window, warn, danger;
    int dry_run; /* mode=monitor: 탐지만 하고 격리하지 않음 */
    int verbose; /* logging=high: 이벤트 단위 로그 */
    double ent_thresh;
    char hook[PATH_MAX];
    char extra_ext[16][16];
    int n_extra_ext;
    char rules[FD_MAX_RULES][FD_PATH]; /* 보호 규칙: 감시할 디렉토리 */
    int nrules;
    uint32_t release_id;
};

/* ---------- 문자열 맵 (창 집계의 중복 제거용) ---------- */
struct sm_ent { char *key; int64_t sec; struct sm_ent *next; };
#define SM_BUCKETS 1024
struct strmap { struct sm_ent *tab[SM_BUCKETS]; int count; };

/* ---------- 시간 창 ---------- */
struct bucket { int64_t sec; int mod, ren, ent, del, note; };
struct counters { int mod, ren, ent, del, note, dirs, gap; };
struct window {
    int n;
    struct bucket *b;
    struct strmap mods, ents, dirs;
    int64_t gap_until;
};

/* ---------- wd 테이블 ---------- */
struct wd_ent { int wd; char *path; struct wd_ent *next; };
#define WD_BUCKETS 1024
struct wd_table { struct wd_ent *tab[WD_BUCKETS]; int count; };

/* ---------- 보류 중인 MOVED_FROM, 격리 후보, 자기 이벤트 억제 ---------- */
#define MAX_PEND 256
struct pend { int used; uint32_t cookie; int isdir; int64_t sec; char path[FD_PATH]; };
#define MAX_CAND 1024
struct cand { int used, done, reason; int64_t sec; char path[FD_PATH]; };
#define MAX_SUP 256
struct sup { int used; int64_t until; char path[FD_PATH]; };
#define MAX_HOOKS 4

struct ctx {
    struct config cfg;
    int ifd, logfd, mfd, lockfd, ctlfd;
    time_t started;
    struct wd_table wds;
    struct window win;
    enum fd_level level;
    int score;
    struct counters cnt;
    char last_path[FD_PATH];
    long events;
    int max_score;
    int quarantined;
    int hook_runs;
    int watch_fail;
    int nhooks;
    pid_t hooks[MAX_HOOKS];
    struct pend pend[MAX_PEND];
    struct cand cands[MAX_CAND];
    struct sup sups[MAX_SUP];
};

extern volatile sig_atomic_t g_stop;
extern volatile sig_atomic_t g_signo;
extern volatile sig_atomic_t g_reload;

/* util.c */
int mkdir_p(const char *path, mode_t mode);
ssize_t read_full(int fd, void *buf, size_t n);
ssize_t write_full(int fd, const void *buf, size_t n);
ssize_t pwrite_full(int fd, const void *buf, size_t n, off_t off);
int64_t now_mono(void);
int path_is_within(const char *path, const char *root);
void path_dirname(const char *path, char *out, size_t outsz);
const char *path_basename(const char *path);
void sm_init(struct strmap *m);
int sm_touch(struct strmap *m, const char *key, int64_t now, int window);
void sm_set(struct strmap *m, const char *key, int64_t now);
void sm_prune(struct strmap *m, int64_t cutoff);
int sm_live(const struct strmap *m, int64_t cutoff);
void sm_free(struct strmap *m);

/* config.c: 설정 파일(/etc/filedefencer/filedefencer.conf)과 규칙 검증 */
void cfg_defaults(struct config *cfg);
int cfg_load(struct config *cfg, char *msg, size_t n);
int cfg_save(const struct config *cfg, char *msg, size_t n);
int cfg_ensure_dirs(const struct config *cfg, char *msg, size_t n);
int cfg_rule_add(struct config *cfg, const char *dir, char *msg, size_t n, char *real_out);
int cfg_rule_del(struct config *cfg, const char *arg, char *msg, size_t n, char *removed_out);
int cfg_set_mode(struct config *cfg, const char *v, char *msg, size_t n);
int cfg_set_policy(struct config *cfg, const char *key, const char *val, char *msg, size_t n);
int cfg_set_logging(struct config *cfg, const char *v, char *msg, size_t n);
int rule_contains(const struct config *cfg, const char *path); /* path가 어느 규칙 아래에 있는지 */

/* ctl.c: 데몬 쪽 제어 소켓 */
int ctl_setup(struct ctx *c);
void ctl_handle(struct ctx *c);
void ctl_close(struct ctx *c);
int daemon_reload(struct ctx *c, char *msg, size_t n);
int daemon_count_dirs(struct ctx *c, const char *root);

/* cli.c: 명령행 클라이언트 */
void print_usage(FILE *f);
int cli_main(int argc, char **argv);
int ctl_request(const struct config *cfg, const char *req, int *err_code);
int svc_running(const struct config *cfg, pid_t *pid);

/* daemon.c */
int daemon_run(struct config *cfg, int report_fd);

/* watch.c */
int inotify_setup(struct ctx *c);
int watch_add_recursive(struct ctx *c, const char *dir);
int wd_table_insert(struct wd_table *t, int wd, const char *path);
const char *wd_table_lookup(struct wd_table *t, int wd);
void wd_table_remove(struct wd_table *t, int wd);
void wd_table_free(struct wd_table *t);
int watch_handle_new_dir(struct ctx *c, int parent_wd, const char *name);
int watch_handle_dir_move(struct ctx *c, const char *old_path, const char *new_path);
void watch_remove_wd(struct ctx *c, int wd);

/* events.c */
int event_read_batch(struct ctx *c);
int event_decode(struct ctx *c, const char *buf, ssize_t len);
int rename_pair_feed(struct ctx *c, const void *ev, const char *path);
void rename_pair_flush(struct ctx *c, int force);
int handle_overflow(struct ctx *c);

/* window.c */
int window_init(struct window *w, int seconds);
int window_add(struct window *w, enum fd_kind kind, const char *path, int64_t now);
void window_expire(struct window *w, int64_t now);
void window_mark_gap(struct window *w, int64_t now);
void window_snapshot(const struct window *w, struct counters *out, int64_t now);
void window_free(struct window *w);

/* score.c */
int score_compute(const struct counters *c);
enum fd_level level_from_score(int score, const struct config *cfg);
int level_transition(struct ctx *c, enum fd_level new_level, int score);
void score_evaluate(struct ctx *c);
const char *level_name(enum fd_level lv);

/* entropy.c */
int entropy_sample_file(const char *path, double *out);
double shannon_entropy(const unsigned char *buf, size_t len);
int is_entropy_exempt(const char *path, const struct config *cfg);

/* pattern.c */
int rename_is_suspicious(const char *old_path, const char *new_path);
int name_is_ransom_note(const char *path);

/* logger.c */
int log_open(struct ctx *c, const char *path);
void log_event(struct ctx *c, enum fd_log_level lvl, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
void log_close(struct ctx *c);

/* alert.c */
int alert_run_hook(struct ctx *c, enum fd_level lvl, int score);
void alert_reap_children(struct ctx *c);
void alert_terminate_all(struct ctx *c);

/* quarantine.c */
void cand_add(struct ctx *c, const char *path, int reason, int64_t now);
void cand_rename(struct ctx *c, const char *old_path, const char *new_path, int suspicious, int64_t now);
void cand_remove(struct ctx *c, const char *path);
void cand_expire(struct ctx *c, int64_t now);
void sup_add(struct ctx *c, const char *path, int64_t now);
int sup_check(struct ctx *c, const char *path, int64_t now);
int quarantine_select_candidates(struct ctx *c, int *out_idx, int max);
void quarantine_process(struct ctx *c);
int quarantine_file(struct ctx *c, const char *path, const char *reason);
int quarantine_name_make(uint32_t id, const char *path, char *out, size_t outsz);

/* release.c */
int cmd_list(const struct config *cfg);
int cmd_release(const struct config *cfg);

/* lock.c */
int lock_acquire_instance(const char *lockpath, pid_t *holder);
int lock_query(const char *lockpath, pid_t *holder);
int record_lock(int fd, uint32_t id, short type);

/* manifest.c */
int manifest_open(const char *qdir);
int manifest_append_pending(int fd, struct qrecord *r, uint32_t *id);
int manifest_set_state(int fd, uint32_t id, uint32_t state);
int manifest_read(int fd, uint32_t id, struct qrecord *out);
int manifest_recover(int fd, const char *qdir, struct ctx *c);
const char *state_name(uint32_t st);

/* signals.c */
int signals_install(struct ctx *c);
void signal_handler(int signo);

/* main.c */
int monitor_run(struct ctx *c);
void cleanup_all(struct ctx *c);

#endif
