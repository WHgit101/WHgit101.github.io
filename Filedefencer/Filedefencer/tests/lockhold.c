/* lockhold: manifest 레코드에 쓰기 잠금을 일정 시간 쥐고 있는다 (list의 읽기 잠금 검증용)
 * 사용법: lockhold <격리디렉토리> <id> <초> */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>

#define REC 1200

int main(int argc, char **argv)
{
    char path[4096];
    struct flock fl;
    int fd, id, secs;
    if (argc != 4) {
        fprintf(stderr, "usage: %s <qdir> <id> <secs>\n", argv[0]);
        return 1;
    }
    id = atoi(argv[2]);
    secs = atoi(argv[3]);
    snprintf(path, sizeof path, "%s/manifest.bin", argv[1]);
    fd = open(path, O_RDWR);
    if (fd < 0) {
        perror("open");
        return 2;
    }
    memset(&fl, 0, sizeof fl);
    fl.l_type = F_WRLCK;
    fl.l_whence = SEEK_SET;
    fl.l_start = (off_t)(id - 1) * REC;
    fl.l_len = REC;
    if (fcntl(fd, F_SETLKW, &fl) < 0) {
        perror("fcntl");
        return 2;
    }
    printf("lockhold: id=%d 레코드에 쓰기 잠금을 %d초 동안 유지합니다\n", id, secs);
    fflush(stdout);
    sleep((unsigned)secs);
    printf("lockhold: 잠금 해제\n");
    return 0;
}
