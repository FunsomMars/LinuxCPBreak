/*
 * mculog.c —— 安全版 MCU 协议记录垫片
 *
 * 设计原则（吸取 2026-12-12 的教训）：
 *   **只拦截一个 C++ 函数**，绝不拦截 open/read/write 等系统调用。
 *   即使出问题，最坏也只是这个函数不记录，不会影响授权/触摸/电源链路。
 *
 * 拦截点：
 *   MCUAdapter::onParentRecvMcuProtocol(QByteArray const&)   —— libMcuCenter 基类入口
 *   所有 MCU 适配器（BoxP100/BoxP500/HUD/...）都经过这里。
 *
 * 输出：/tmp/mcu.log，每行一帧：
 *   <up秒> <len> <十六进制>
 *
 * Qt4 QByteArray 内存布局（实测）：d 指针 → QStringData 结构
 *   +0  ref
 *   +4  alloc
 *   +8  size
 *   +12 (保留)
 *   +16 数据起始      ← 实测偏移
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>

static int     (*r_open)(const char *, int, ...) = 0;
static ssize_t (*r_write)(int, const void *, size_t) = 0;
static int     (*r_close)(int) = 0;
static long     g_lines = 0;

static void ensure_real(void)
{
    if (!r_open) {
        r_open  = (int (*)(const char *, int, ...))dlsym(RTLD_NEXT, "open");
        r_write = (ssize_t (*)(int, const void *, size_t))dlsym(RTLD_NEXT, "write");
        r_close = (int (*)(int))dlsym(RTLD_NEXT, "close");
    }
}

static void logline(const char *s)
{
    int fd;
    ensure_real();
    if (!r_open || g_lines > 20000) return;
    fd = r_open("/tmp/mcu.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        r_write(fd, s, strlen(s));
        r_close(fd);
        g_lines++;
    }
}

static double uptime_sec(void)
{
    char b[32];
    int f, n;
    double v = 0.0;
    ensure_real();
    f = r_open("/proc/uptime", O_RDONLY);
    if (f >= 0) {
        n = (int)read(f, b, sizeof(b) - 1);
        r_close(f);
        if (n > 0) { b[n] = 0; v = atof(b); }
    }
    return v;
}

/* 读 Qt4 QByteArray：size 在 +8，数据在 +16 */
static int qba_read(void *qba, unsigned char *out, int maxn)
{
    unsigned char *p = (unsigned char *)qba;
    void *d;
    int size, i;

    if (!p) return 0;
    d = *(void **)p;
    if (!d) return 0;
    size = *(int *)((char *)d + 8);
    if (size <= 0) return 0;
    if (size > maxn) size = maxn;
    for (i = 0; i < size; i++)
        out[i] = *((unsigned char *)d + 16 + i);
    return size;
}

void mcu_recv(void *self, void *qba)
    __asm__("_ZN10MCUAdapter23onParentRecvMcuProtocolERK10QByteArray");

void mcu_recv(void *self, void *qba)
{
    static void (*real)(void *, void *) = 0;
    unsigned char b[128];
    char line[400];
    int n, i, o = 0;

    if (!real)
        real = (void (*)(void *, void *))
            dlsym(RTLD_NEXT, "_ZN10MCUAdapter23onParentRecvMcuProtocolERK10QByteArray");

    n = qba_read(qba, b, sizeof(b));
    if (n > 0) {
        o += snprintf(line + o, sizeof(line) - o, "%.0f %d ", uptime_sec(), n);
        for (i = 0; i < n && o < (int)sizeof(line) - 4; i++)
            o += snprintf(line + o, sizeof(line) - o, "%02X ", b[i]);
        line[o++] = '\n';
        line[o] = 0;
        logline(line);
    }

    if (real) real(self, qba);
}
