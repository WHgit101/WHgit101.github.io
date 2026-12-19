/* lock.c - 단일 실행 잠금과 manifest 레코드 잠금 (FEAT-14) */
#include "filedefencer.h"
#include <fcntl.h>
#include <sys/stat.h>

/* 서비스 잠금 파일(pid 파일)에 쓰기 잠금을 건다. 이미 다른 프로세스가 쥐고 있으면 -1, holder에 그 PID.
 * 잠금을 얻으면 자신의 PID를 기록한다. 프로세스가 죽으면 커널이 잠금을 풀어 주므로 낡은 pid 파일이 남아도 안전하다. */
int lock_acquire_instance(const char *lockpath, pid_t *holder)
{
    struct flock fl;
    char buf[32];
    int fd, n;

    *holder = 0;
    fd = open(lockpath, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0)
        return -1;
    memset(&fl, 0, sizeof fl);
    fl.l_type = F_WRLCK;
    fl.l_whence = SEEK_SET;
    if (fcntl(fd, F_SETLK, &fl) < 0) {
        int e = errno;
        if (e == EACCES || e == EAGAIN) {
            struct flock g = fl;
            if (fcntl(fd, F_GETLK, &g) == 0 && g.l_type != F_UNLCK)
                *holder = g.l_pid;
            e = EAGAIN;
        }
        close(fd);
        errno = e;
        return -1;
    }
    n = snprintf(buf, sizeof buf, "%d\n", (int)getpid());
    if (ftruncate(fd, 0) == 0 && pwrite(fd, buf, (size_t)n, 0) < 0) {
        /* pid 기록 실패는 치명적이지 않다: 잠금 자체가 실행 여부의 기준 */
    }
    return fd; /* fd를 열어 두는 동안 잠금이 유지된다 */
}

/* 서비스가 실행 중인지 조회한다: 잠금을 쥔 PID를 holder로 돌려주고 1, 아니면 0 */
int lock_query(const char *lockpath, pid_t *holder)
{
    struct flock g;
    int fd = open(lockpath, O_RDWR | O_CLOEXEC);
    *holder = 0;
    if (fd < 0)
        return 0;
    memset(&g, 0, sizeof g);
    g.l_type = F_WRLCK;
    g.l_whence = SEEK_SET;
    if (fcntl(fd, F_GETLK, &g) < 0 || g.l_type == F_UNLCK) {
        close(fd);
        return 0;
    }
    *holder = g.l_pid;
    close(fd);
    return 1;
}

/* manifest의 id번째 레코드 영역에 읽기/쓰기 잠금을 건다(F_SETLKW) */
int record_lock(int fd, uint32_t id, short type)
{
    struct flock fl;
    memset(&fl, 0, sizeof fl);
    fl.l_type = type;
    fl.l_whence = SEEK_SET;
    fl.l_start = (off_t)(id - 1) * QREC_SIZE;
    fl.l_len = QREC_SIZE;
    for (;;) {
        if (fcntl(fd, F_SETLKW, &fl) == 0)
            return 0;
        if (errno == EINTR)
            continue;
        return -1;
    }
}
