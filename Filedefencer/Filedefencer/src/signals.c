/* signals.c - 시그널 처리 (FEAT-15). 핸들러는 종료 플래그만 설정한다 */
#include "filedefencer.h"

volatile sig_atomic_t g_stop = 0;
volatile sig_atomic_t g_signo = 0;
volatile sig_atomic_t g_reload = 0;

void signal_handler(int signo)
{
    if (signo == SIGHUP) {
        g_reload = 1; /* 설정 다시 읽기 요청: 메인 루프가 처리한다 */
        return;
    }
    g_signo = signo;
    g_stop = 1;
}

int signals_install(struct ctx *c)
{
    struct sigaction sa;
    (void)c;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* SA_RESTART 없음: poll()이 EINTR로 깨어나 종료 플래그를 확인한다 */
    if (sigaction(SIGINT, &sa, NULL) < 0 || sigaction(SIGTERM, &sa, NULL) < 0 || sigaction(SIGHUP, &sa, NULL) < 0) {
        fprintf(stderr, "filedefencer: 시그널 핸들러 등록 실패: %s\n", strerror(errno));
        return -1;
    }
    signal(SIGPIPE, SIG_IGN);
    return 0;
}
