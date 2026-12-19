/* entropy.c - 파일 엔트로피 검사 (FEAT-08, 보조 지표) */
#include "filedefencer.h"
#include <ctype.h>
#include <fcntl.h>
#include <math.h>
#include <strings.h>
#include <sys/stat.h>

#define SAMPLE 4096
#define MIN_SIZE 256

/* 압축·미디어 확장자: 원래 엔트로피가 높으므로 검사하지 않는다 */
static const char *const exempt_ext[] = {"zip", "gz",  "bz2", "xz",  "7z",  "rar", "zst", "tgz", "jpg", "jpeg", "png",
                                         "gif", "webp", "heic", "mp3", "mp4", "mkv", "avi", "mov", "ogg", "flac", NULL};

double shannon_entropy(const unsigned char *buf, size_t len)
{
    size_t cnt[256];
    size_t i;
    double h = 0.0;
    if (len == 0)
        return 0.0;
    memset(cnt, 0, sizeof cnt);
    for (i = 0; i < len; i++)
        cnt[buf[i]]++;
    for (i = 0; i < 256; i++) {
        if (cnt[i]) {
            double p = (double)cnt[i] / (double)len;
            h -= p * log2(p);
        }
    }
    return h;
}

int is_entropy_exempt(const char *path, const struct config *cfg)
{
    const char *base = path_basename(path);
    const char *dot = strrchr(base, '.');
    int i;
    if (!dot || dot == base)
        return 0;
    dot++;
    for (i = 0; exempt_ext[i]; i++)
        if (strcasecmp(dot, exempt_ext[i]) == 0)
            return 1;
    for (i = 0; i < cfg->n_extra_ext; i++)
        if (strcasecmp(dot, cfg->extra_ext[i]) == 0)
            return 1;
    return 0;
}

/* 0: 성공(out에 값), 1: 검사하지 않음(열 수 없음, 일반 파일 아님, 너무 작음), -1: 오류 */
int entropy_sample_file(const char *path, double *out)
{
    unsigned char buf[SAMPLE];
    struct stat st;
    ssize_t n;
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        if (errno == ENOENT || errno == ELOOP || errno == ENXIO || errno == EACCES || errno == ENOTDIR)
            return 1;
        return -1;
    }
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_size < MIN_SIZE) {
        close(fd);
        return 1;
    }
    n = read_full(fd, buf, sizeof buf);
    close(fd);
    if (n < MIN_SIZE)
        return 1;
    *out = shannon_entropy(buf, (size_t)n);
    return 0;
}
