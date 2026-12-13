/*
 * mculog3.c —— 低开销 MCU 协议记录（在 nullhook2 基础上加记录）
 *
 * 与失败版本的差别：
 *   - 日志 fd 只打开一次（失败版每帧 open/close）
 *   - 每帧一次 write（失败版每字节一次 snprintf）
 *   - 十六进制手工编码
 *   - 真实函数解析：RTLD_NEXT → dlopen(NOLOAD) 兜底（libMcuCenter 是局部作用域）
 *
 * 输出 /tmp/mcu.log：  <up秒> <len> <hex...>
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SYM "_ZN10MCUAdapter23onParentRecvMcuProtocolERK10QByteArray"

typedef void (*recv_t)(void *, void *);

void mcu_recv(void *self, void *qba) __asm__(SYM);
void mcu_recv(void *self, void *qba);

static recv_t g_real   = 0;
static int    g_state  = 0;
static int    g_fd     = -1;
static long   g_lines  = 0;

/* 手工十六进制，避免 snprintf 链 */
static int hexify(char *out, const unsigned char *b, int n, int maxn)
{
    static const char hx[] = "0123456789abcdef";
    int i, o = 0;
    if (n > maxn) n = maxn;
    for (i = 0; i < n; i++) {
        out[o++] = hx[(b[i] >> 4) & 0xF];
        out[o++] = hx[b[i] & 0xF];
        out[o++] = ' ';
    }
    return o;
}

static double uptime_sec(void)
{
    char b[32];
    int n, f = open("/proc/uptime", O_RDONLY);
    double v = 0.0;
    if (f >= 0) {
        n = read(f, b, sizeof(b) - 1);
        close(f);
        if (n > 0) { b[n] = 0; v = atof(b); }
    }
    return v;
}

/* 读 Qt4 QByteArray：size 在 +8，数据在 +16（实测） */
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
    for (i = 0; i < size; i++) out[i] = *((unsigned char *)d + 16 + i);
    return size;
}

void mcu_recv(void *self, void *qba)
{
    if (g_state == 0) {
        void *h = 0;
        g_real = (recv_t)dlsym(RTLD_NEXT, SYM);
        if (!g_real) {
            h = dlopen("libMcuCenter.so", RTLD_NOW | RTLD_NOLOAD);
            if (!h) h = dlopen("/usr/lib/libMcuCenter.so", RTLD_NOW | RTLD_GLOBAL);
            if (h) g_real = (recv_t)dlsym(h, SYM);
        }
        if ((void *)g_real == (void *)mcu_recv) g_real = 0;
        g_state = g_real ? 1 : 2;
        if (g_state == 1)
            g_fd = open("/tmp/mcu.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    }

    if (g_state == 1 && g_fd >= 0 && g_lines < 200000) {
        unsigned char buf[96];
        char line[320];
        int n = qba_read(qba, buf, sizeof(buf));
        if (n > 0) {
            int o = 0;
            o += snprintf(line + o, sizeof(line) - o, "%.0f %d ", uptime_sec(), n);
            o += hexify(line + o, buf, n, 96);
            line[o++] = '\n';
            if (write(g_fd, line, o) > 0) g_lines++;
        }
    }

    if (g_real) g_real(self, qba);
}
