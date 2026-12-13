/*
 * mcubridge.c —— MCU 串口桥接 + 记录（被动转发，不修改任何字节）
 *
 * 目的：让应用和一个记录进程都能看到 MCU 的报文，而不往应用里注入任何东西
 *       （注入会触发 "demo software" 授权降级）。
 *
 * 结构：
 *
 *   MCU ── /dev/ttyHS0.real ──► [mcubridge] ──► /dev/pts/N
 *                                      │              ▲
 *                                      │              └── /dev/ttyHS0（符号链接，应用照常打开）
 *                                      └──► /tmp/mcu_frames.log（记录收发的字节）
 *
 * 安全设计：
 *   - 只做字节搬运，不改内容、不参与协议
 *   - 日志写入失败不影响转发
 *   - 退出时把 /dev/ttyHS0 符号链接恢复成真实设备
 *   - /dev 是 devtmpfs，**重启后所有改动自动消失**（最坏情况一个断电重启就恢复）
 *
 * 用法：
 *   mcubridge [/dev/ttyHS0.real] [/dev/ttyHS0] [/tmp/mcu_frames.log]
 *
 * 编译：gcc -static -O2 -o mcubridge mcubridge.c
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <termios.h>
#include <signal.h>
#include <poll.h>
#include <time.h>
#include <sys/stat.h>

#define REAL_DEV  "/dev/ttyHS0.real"
#define LINK_DEV  "/dev/ttyHS0"
#define LOG_PATH  "/tmp/mcu_frames.log"
#define LOGBUF_SZ 120            /* 每行最多记录的字节数 */
#define LOG_MAX   (4L * 1024 * 1024)

static volatile sig_atomic_t g_stop = 0;

static void on_sig(int s) { (void)s; g_stop = 1; }

/* 把 /dev/ttyHS0 恢复成指向真实设备（保证应用始终能打开） */
static void restore_link(const char *link, const char *real)
{
    struct stat st;
    if (lstat(link, &st) == 0 && S_ISLNK(st.st_mode))
        return;                 /* 已经是符号链接，无需处理 */
    unlink(link);
    if (symlink(real, link) < 0) { /* 尽力而为 */ }
}

static void logline(int fd, double up, char dir, const unsigned char *b, int n)
{
    char line[256];
    int o = 0, i;

    if (fd < 0) return;
    o += snprintf(line + o, sizeof(line) - o, "%.0f %c ", up, dir);
    for (i = 0; i < n && i < LOGBUF_SZ && o < (int)sizeof(line) - 4; i++)
        o += snprintf(line + o, sizeof(line) - o, "%02X ", b[i]);
    line[o++] = '\n';
    if (write(fd, line, o) < 0) { /* 忽略：日志失败不影响转发 */ }
}

static double uptime_sec(void)
{
    char b[32];
    int f = open("/proc/uptime", O_RDONLY);
    double v = 0.0;
    if (f >= 0) {
        int n = read(f, b, sizeof(b) - 1);
        close(f);
        if (n > 0) { b[n] = 0; v = atof(b); }
    }
    return v;
}

/* 设置 115200 8N1 raw */
static void set_raw(int fd)
{
    struct termios t;
    if (tcgetattr(fd, &t) < 0) return;
    cfmakeraw(&t);
    cfsetispeed(&t, B115200);
    cfsetospeed(&t, B115200);
    t.c_cflag &= ~(PARENB | CSTOPB | CRTSCTS);
    t.c_cflag &= ~CSIZE;
    t.c_cflag |= CS8 | CLOCAL | CREAD;
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    tcsetattr(fd, TCSANOW, &t);
    tcflush(fd, TCIOFLUSH);
}

int main(int argc, char **argv)
{
    const char *real = (argc > 1) ? argv[1] : REAL_DEV;
    const char *link = (argc > 2) ? argv[2] : LINK_DEV;
    const char *logp = (argc > 3) ? argv[3] : LOG_PATH;

    int real_fd = -1, master = -1, log_fd = -1;
    char slave[64];
    unsigned char buf[512];
    long logged = 0;

    signal(SIGTERM, on_sig);
    signal(SIGINT,  on_sig);
    signal(SIGHUP,  on_sig);

    /* 0. 若 /dev/ttyHS0 还是真实设备节点，先改名成 .real 备份 */
    {
        struct stat st;
        if (lstat(link, &st) == 0 && !S_ISLNK(st.st_mode)) {
            unlink(real);
            if (rename(link, real) < 0) {
                perror("rename link->real");
                return 1;
            }
        }
    }

    /* 1. 打开真实串口并配置 */
    real_fd = open(real, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (real_fd < 0) {
        perror("open real");
        restore_link(link, real);      /* 失败也不能让应用找不到设备 */
        return 1;
    }
    set_raw(real_fd);

    /* 2. 创建 pty 主从 */
    master = posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0) { perror("posix_openpt"); restore_link(link, real); return 1; }
    if (grantpt(master) < 0 || unlockpt(master) < 0) {
        perror("grantpt/unlockpt");
        restore_link(link, real); return 1;
    }
    {
        char *p = ptsname(master);
        if (!p) { perror("ptsname"); restore_link(link, real); return 1; }
        strncpy(slave, p, sizeof(slave) - 1);
        slave[sizeof(slave) - 1] = 0;
    }

    /* 3. 把从设备设成 raw（应用打开前先设好） */
    {
        int s = open(slave, O_RDWR | O_NOCTTY | O_NONBLOCK);
        if (s >= 0) { set_raw(s); close(s); }
    }

    /* 4. 让 /dev/ttyHS0 指向 pty 从设备 */
    unlink(link);
    if (symlink(slave, link) < 0) { perror("symlink"); restore_link(link, real); return 1; }

    /* 5. 打开日志（失败也继续转发） */
    log_fd = open(logp, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
    logline(log_fd, uptime_sec(), 'I', (const unsigned char *)"bridge-up", 9);

    /* 6. 转发循环 */
    while (!g_stop) {
        struct pollfd pfd[2];
        int r;

        pfd[0].fd = real_fd; pfd[0].events = POLLIN;
        pfd[1].fd = master;  pfd[1].events = POLLIN;

        r = poll(pfd, 2, 500);
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (r == 0) continue;

        if (pfd[0].revents & POLLIN) {
            int n = read(real_fd, buf, sizeof(buf));
            if (n > 0) {
                if (write(master, buf, n) < 0) { /* pty 写失败：丢弃 */ }
                if (log_fd >= 0 && logged < LOG_MAX) {
                    logline(log_fd, uptime_sec(), 'R', buf, n);
                    logged += n;
                }
            }
        }
        if (pfd[1].revents & POLLIN) {
            int n = read(master, buf, sizeof(buf));
            if (n > 0) {
                if (write(real_fd, buf, n) < 0) { /* 串口写失败：丢弃 */ }
                if (log_fd >= 0 && logged < LOG_MAX) {
                    logline(log_fd, uptime_sec(), 'T', buf, n);
                    logged += n;
                }
            }
        }
    }

    /* 7. 退出：恢复符号链接 */
    unlink(link);
    if (symlink(real, link) < 0) { /* 尽力而为 */ }
    logline(log_fd, uptime_sec(), 'I', (const unsigned char *)"bridge-down", 11);
    if (log_fd >= 0) close(log_fd);
    if (master >= 0) close(master);
    if (real_fd >= 0) close(real_fd);
    return 0;
}
