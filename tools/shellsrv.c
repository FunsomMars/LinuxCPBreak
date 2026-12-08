/*
 * shellsrv.c — 极简 TCP + pty shell 服务端（兜底通道）
 *
 * 为什么需要它：盒子上的 busybox 是否编译了 telnetd 的 -l 选项不确定，
 * 而这个静态二进制不依赖盒子上的任何库和 applet，插上就能用。
 *
 * 用法: shellsrv [port]     默认 2323
 * 连接: 服务器上 nc 192.168.43.1 2323   （或 telnet 也行，会看到少量回显噪声）
 *
 * 编译（见 tools/build_shellsrv.sh）:
 *   arm-linux-gnueabihf-gcc -static -O2 -o shellsrv shellsrv.c -lutil
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pty.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static void relay(int sock, int master) {
    char buf[4096];
    for (;;) {
        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(sock, &rf);
        FD_SET(master, &rf);
        int maxfd = sock > master ? sock : master;
        if (select(maxfd + 1, &rf, NULL, NULL, NULL) < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (FD_ISSET(sock, &rf)) {
            ssize_t n = read(sock, buf, sizeof buf);
            if (n <= 0) break;
            if (write(master, buf, n) < 0) break;
        }
        if (FD_ISSET(master, &rf)) {
            ssize_t n = read(master, buf, sizeof buf);
            if (n <= 0) break;
            if (write(sock, buf, n) < 0) break;
        }
    }
}

static void handle(int c) {
    struct winsize ws;
    memset(&ws, 0, sizeof ws);
    ws.ws_row = 24;
    ws.ws_col = 80;

    int master;
    pid_t pid = forkpty(&master, NULL, NULL, &ws);
    if (pid < 0) { close(c); return; }
    if (pid == 0) {
        /* 子进程：pty 从端已经是 stdin/stdout/stderr */
        execl("/bin/sh", "sh", "-i", (char *)NULL);
        _exit(127);
    }
    relay(c, master);
    close(master);
    close(c);
    kill(pid, SIGHUP);
    waitpid(pid, NULL, WNOHANG);
}

int main(int argc, char **argv) {
    int port = (argc > 1) ? atoi(argv[1]) : 2323;

    signal(SIGCHLD, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);

    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) { perror("socket"); return 1; }

    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((unsigned short)port);

    if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) { perror("bind"); return 1; }
    if (listen(s, 8) < 0) { perror("listen"); return 1; }

    for (;;) {
        int c = accept(s, NULL, NULL);
        if (c < 0) {
            if (errno == EINTR) continue;
            usleep(100000);
            continue;
        }
        pid_t p = fork();
        if (p == 0) {
            close(s);
            setsid();          /* 脱离控制终端，父 shell 退出也不影响 */
            handle(c);
            _exit(0);
        }
        close(c);              /* 父进程关掉，子进程继续用 */
    }
    return 0;
}
