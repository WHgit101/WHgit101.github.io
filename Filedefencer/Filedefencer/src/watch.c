/* watch.c - inotify 초기화, 재귀·동적 감시 등록, wd 테이블 (FEAT-02, FEAT-03) */
#include "filedefencer.h"
#include <dirent.h>
#include <sys/inotify.h>
#include <sys/stat.h>

#define WATCH_MASK (IN_CREATE | IN_CLOSE_WRITE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_DELETE_SELF | IN_ONLYDIR)

int inotify_setup(struct ctx *c)
{
    c->ifd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (c->ifd < 0) {
        fprintf(stderr, "filedefencer: inotify를 초기화할 수 없습니다: %s\n", strerror(errno));
        return -1;
    }
    return 0;
}

/* ---------- wd 테이블 ---------- */
int wd_table_insert(struct wd_table *t, int wd, const char *path)
{
    unsigned h = (unsigned)wd % WD_BUCKETS;
    struct wd_ent *e;
    char *dup;
    for (e = t->tab[h]; e; e = e->next) {
        if (e->wd == wd) { /* 같은 inode를 다시 등록하면 같은 wd가 돌아온다 */
            dup = strdup(path);
            if (!dup)
                return -1;
            free(e->path);
            e->path = dup;
            return 0;
        }
    }
    e = malloc(sizeof *e);
    if (!e)
        return -1;
    e->path = strdup(path);
    if (!e->path) {
        free(e);
        return -1;
    }
    e->wd = wd;
    e->next = t->tab[h];
    t->tab[h] = e;
    t->count++;
    return 0;
}

const char *wd_table_lookup(struct wd_table *t, int wd)
{
    struct wd_ent *e;
    for (e = t->tab[(unsigned)wd % WD_BUCKETS]; e; e = e->next)
        if (e->wd == wd)
            return e->path;
    return NULL;
}

void wd_table_remove(struct wd_table *t, int wd)
{
    struct wd_ent **pp = &t->tab[(unsigned)wd % WD_BUCKETS];
    while (*pp) {
        if ((*pp)->wd == wd) {
            struct wd_ent *e = *pp;
            *pp = e->next;
            free(e->path);
            free(e);
            t->count--;
            return;
        }
        pp = &(*pp)->next;
    }
}

void wd_table_free(struct wd_table *t)
{
    int i;
    for (i = 0; i < WD_BUCKETS; i++) {
        struct wd_ent *e = t->tab[i];
        while (e) {
            struct wd_ent *n = e->next;
            free(e->path);
            free(e);
            e = n;
        }
        t->tab[i] = NULL;
    }
    t->count = 0;
}

/* ---------- 재귀 등록 ---------- */
int watch_add_recursive(struct ctx *c, const char *dir)
{
    DIR *d;
    struct dirent *de;
    int n = 0;
    int wd = inotify_add_watch(c->ifd, dir, WATCH_MASK);

    if (wd < 0) {
        if (errno == ENOENT || errno == ENOTDIR)
            return 0; /* 그 사이 사라짐 */
        c->watch_fail++;
        if (errno != ENOSPC)
            log_event(c, FDL_WARN, "감시 등록 실패: %s: %s", dir, strerror(errno));
        /* 하위 디렉토리는 계속 시도하여 미등록 개수를 센다 */
    } else {
        if (wd_table_insert(&c->wds, wd, dir) < 0) {
            log_event(c, FDL_ERROR, "메모리 부족: wd 테이블");
            return n;
        }
        n++;
    }

    d = opendir(dir);
    if (!d)
        return n;
    while ((de = readdir(d)) != NULL) {
        char child[FD_PATH];
        struct stat st;
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
            continue;
        if (snprintf(child, sizeof child, "%s/%s", dir, de->d_name) >= (int)sizeof child)
            continue;
        if (lstat(child, &st) < 0 || !S_ISDIR(st.st_mode)) /* 심볼릭 링크 디렉토리는 따라가지 않는다 */
            continue;
        n += watch_add_recursive(c, child);
    }
    closedir(d);
    return n;
}

/* ---------- 동적 관리 ---------- */
int watch_handle_new_dir(struct ctx *c, int parent_wd, const char *name)
{
    const char *parent = wd_table_lookup(&c->wds, parent_wd);
    char path[FD_PATH];
    struct stat st;
    if (!parent)
        return -1;
    if (snprintf(path, sizeof path, "%s/%s", parent, name) >= (int)sizeof path)
        return -1;
    if (lstat(path, &st) < 0 || !S_ISDIR(st.st_mode))
        return 0;
    return watch_add_recursive(c, path);
}

/* old_path 아래의 감시를 모두 제거하고, new_path가 감시 영역 안이면 다시 등록한다.
 * old_path == NULL: 밖에서 들어온 디렉토리(등록만), new_path == NULL: 밖으로 나간 디렉토리(제거만) */
int watch_handle_dir_move(struct ctx *c, const char *old_path, const char *new_path)
{
    int i, removed = 0, added = 0;
    if (old_path) {
        for (i = 0; i < WD_BUCKETS; i++) {
            struct wd_ent *e = c->wds.tab[i];
            while (e) {
                struct wd_ent *next = e->next;
                if (path_is_within(e->path, old_path)) {
                    int wd = e->wd;
                    inotify_rm_watch(c->ifd, wd); /* 이미 사라졌으면 EINVAL, 무시 */
                    wd_table_remove(&c->wds, wd);
                    removed++;
                    /* 삭제로 체인이 바뀌었으므로 이 버킷을 처음부터 다시 */
                    next = c->wds.tab[i];
                    /* 안전하게 처음부터 다시 훑는다 */
                }
                e = next;
            }
        }
    }
    if (new_path && rule_contains(&c->cfg, new_path))
        added = watch_add_recursive(c, new_path);
    if (c->cfg.verbose)
        log_event(c, FDL_DEBUG, "디렉토리 이동: %s -> %s (제거 %d, 재등록 %d)", old_path ? old_path : "(밖)",
                  new_path ? new_path : "(밖)", removed, added);
    return added;
}

void watch_remove_wd(struct ctx *c, int wd)
{
    wd_table_remove(&c->wds, wd);
}
