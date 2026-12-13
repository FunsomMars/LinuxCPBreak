/*
 * nullhook2.c —— 修正版空钩子
 *
 * 关键修正：
 *   1. 真实函数解析顺序：RTLD_NEXT → dlopen(NOLOAD) → dlopen(全路径, GLOBAL)
 *      （libMcuCenter 由 libLinkLibs 运行时加载，可能不在全局作用域）
 *   2. 防自递归：解析结果若等于自身，视为失败
 *   3. 只在第一次调用写一行日志（确认解析成功），之后零 I/O
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>

#define SYM "_ZN10MCUAdapter23onParentRecvMcuProtocolERK10QByteArray"

typedef void (*recv_t)(void *, void *);

void mcu_recv(void *self, void *qba) __asm__(SYM);
void mcu_recv(void *self, void *qba);

static recv_t g_real = 0;
static int    g_state = 0;   /* 0=未解析 1=成功 2=失败 */

static void note(const char *msg)
{
    int fd = open("/tmp/nullhook2.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { write(fd, msg, strlen(msg)); write(fd, "\n", 1); close(fd); }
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
            if (g_real) note("resolved: dlopen fallback");
        } else {
            note("resolved: RTLD_NEXT");
        }

        /* 防自递归 */
        if ((void *)g_real == (void *)mcu_recv) g_real = 0;

        if (!g_real) { note("RESOLVE FAILED"); g_state = 2; }
        else g_state = 1;
    }

    if (g_real) g_real(self, qba);
}
