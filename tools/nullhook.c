/*
 * nullhook.c —— 空钩子：拦截 MCU 协议入口但只做转发，零额外 I/O。
 * 用来区分"注入被检测"还是"日志开销导致超时"。
 */
#define _GNU_SOURCE
#include <dlfcn.h>

void mcu_recv(void *self, void *qba)
    __asm__("_ZN10MCUAdapter23onParentRecvMcuProtocolERK10QByteArray");

void mcu_recv(void *self, void *qba)
{
    static void (*real)(void *, void *) = 0;
    if (!real)
        real = (void (*)(void *, void *))
            dlsym(RTLD_NEXT, "_ZN10MCUAdapter23onParentRecvMcuProtocolERK10QByteArray");
    if (real) real(self, qba);
}
