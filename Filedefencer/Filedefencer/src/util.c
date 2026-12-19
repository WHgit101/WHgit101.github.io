/* util.c - 안전한 I/O 래퍼, 시간, 경로, 문자열 맵 (FEAT-17 외) */
#include "filedefencer.h"
#include <sys/stat.h>
#include <time.h>

ssize_t read_full(int fd, void *buf, size_t n)
{
    size_t done = 0;
    while (done < n) {
        ssize_t r = read(fd, (char *)buf + done, n - done);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (r == 0)
            break; /* EOF */
        done += (size_t)r;
    }
    return (ssize_t)done;
}

ssize_t write_full(int fd, const void *buf, size_t n)
{
    size_t done = 0;
    while (done < n) {
        ssize_t r = write(fd, (const char *)buf + done, n - done);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (r == 0) {
            errno = EIO;
            return -1;
        }
        done += (size_t)r;
    }
    return (ssize_t)done;
}

ssize_t pwrite_full(int fd, const void *buf, size_t n, off_t off)
{
    size_t done = 0;
    while (done < n) {
        ssize_t r = pwrite(fd, (const char *)buf + done, n - done, off + (off_t)done);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (r == 0) {
            errno = EIO;
            return -1;
        }
        done += (size_t)r;
    }
    return (ssize_t)done;
}

/* 단조 시계(초). 시스템 시간이 바뀌어도 경과 시간이 안정적이다. */
int64_t now_mono(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec;
}

/* path가 root와 같거나 root 아래에 있으면 1 */
int path_is_within(const char *path, const char *root)
{
    size_t rl = strlen(root);
    while (rl > 1 && root[rl - 1] == '/')
        rl--;
    if (strncmp(path, root, rl) != 0)
        return 0;
    return path[rl] == '\0' || path[rl] == '/' || rl == 1;
}

void path_dirname(const char *path, char *out, size_t outsz)
{
    const char *slash = strrchr(path, '/');
    size_t n;
    if (!slash) {
        snprintf(out, outsz, ".");
        return;
    }
    n = (size_t)(slash - path);
    if (n == 0)
        n = 1;
    if (n >= outsz)
        n = outsz - 1;
    memcpy(out, path, n);
    out[n] = '\0';
}

const char *path_basename(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

/* ---------- 문자열 맵 ---------- */
static unsigned sm_hash(const char *s)
{
    unsigned h = 5381;
    while (*s)
        h = h * 33u + (unsigned char)*s++;
    return h % SM_BUCKETS;
}

void sm_init(struct strmap *m) { memset(m, 0, sizeof *m); }

static struct sm_ent *sm_find(struct strmap *m, const char *key)
{
    struct sm_ent *e;
    for (e = m->tab[sm_hash(key)]; e; e = e->next)
        if (strcmp(e->key, key) == 0)
            return e;
    return NULL;
}

void sm_set(struct strmap *m, const char *key, int64_t now)
{
    struct sm_ent *e = sm_find(m, key);
    unsigned h;
    if (e) {
        e->sec = now;
        return;
    }
    if (m->count >= 50000)
        return; /* 메모리 상한 */
    e = malloc(sizeof *e);
    if (!e)
        return;
    e->key = strdup(key);
    if (!e->key) {
        free(e);
        return;
    }
    e->sec = now;
    h = sm_hash(key);
    e->next = m->tab[h];
    m->tab[h] = e;
    m->count++;
}

/* 창 안에서 처음 세는 키면 1. 이미 창 안에서 센 키면 0 (시각은 갱신하지 않음) */
int sm_touch(struct strmap *m, const char *key, int64_t now, int window)
{
    struct sm_ent *e = sm_find(m, key);
    if (e && e->sec > now - window)
        return 0;
    if (e) {
        e->sec = now;
        return 1;
    }
    sm_set(m, key, now);
    return 1;
}

void sm_prune(struct strmap *m, int64_t cutoff)
{
    int i;
    for (i = 0; i < SM_BUCKETS; i++) {
        struct sm_ent **pp = &m->tab[i];
        while (*pp) {
            struct sm_ent *e = *pp;
            if (e->sec <= cutoff) {
                *pp = e->next;
                free(e->key);
                free(e);
                m->count--;
            } else {
                pp = &e->next;
            }
        }
    }
}

int sm_live(const struct strmap *m, int64_t cutoff)
{
    int i, n = 0;
    for (i = 0; i < SM_BUCKETS; i++) {
        const struct sm_ent *e;
        for (e = m->tab[i]; e; e = e->next)
            if (e->sec > cutoff)
                n++;
    }
    return n;
}

void sm_free(struct strmap *m)
{
    sm_prune(m, INT64_MAX);
}

/* mkdir -p: 중간 디렉토리를 모두 만든다. 이미 있으면 성공 */
int mkdir_p(const char *path, mode_t mode)
{
    char tmp[PATH_MAX];
    size_t i, len = strlen(path);
    if (len == 0 || len >= sizeof tmp) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(tmp, path, len + 1);
    for (i = 1; i < len; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (mkdir(tmp, mode) < 0 && errno != EEXIST)
                return -1;
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, mode) < 0 && errno != EEXIST)
        return -1;
    return 0;
}
