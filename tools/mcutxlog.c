/*
 * mcutxlog.c —— 记录应用发往 MCU 的帧（TX 方向）
 * 钩住 ProtocolUtils::writeDatas 与 MCUAdapter/CanBusAdapter 的 writeDatas_direct，
 * 看应用开机时到底给 MCU 发了什么（是否有 CAN 配置命令）。
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int g_fd = -1;
static long g_n = 0;

static int qba_read(void *qba, unsigned char *out, int maxn)
{
    unsigned char *p=(unsigned char*)qba; void *d; int sz,i;
    if (!p) return 0;
    d=*(void**)p; if (!d) return 0;
    sz=*(int*)((char*)d+8); if (sz<=0) return 0;
    if (sz>maxn) sz=maxn;
    for (i=0;i<sz;i++) out[i]=*((unsigned char*)d+16+i);
    return sz;
}

static void note(const char *tag, void *qba)
{
    unsigned char b[96];
    char line[400];
    int n,i,o=0;
    if (g_n > 20000) return;
    if (g_fd < 0) g_fd = open("/tmp/tx.log", O_WRONLY|O_CREAT|O_APPEND, 0644);
    if (g_fd < 0) return;
    n = qba_read(qba, b, sizeof(b));
    if (n <= 0) return;
    o += snprintf(line+o, sizeof(line)-o, "%s ", tag);
    for (i=0;i<n && o<(int)sizeof(line)-4;i++) o += snprintf(line+o, sizeof(line)-o, "%02X ", b[i]);
    line[o++]='\n';
    write(g_fd, line, o);
    g_n++;
}

static void *real_of(const char *lib, const char *sym)
{
    void *p = dlsym(RTLD_NEXT, sym);
    if (!p) {
        void *h = dlopen(lib, RTLD_NOW|RTLD_NOLOAD);
        if (!h) { char path[128]; snprintf(path,sizeof(path),"/usr/lib/%s",lib); h=dlopen(path, RTLD_NOW|RTLD_GLOBAL); }
        if (h) p = dlsym(h, sym);
    }
    return p;
}

#define TXHOOK(fn, sym, lib, tag) \
void fn(void *self, void *qba) __asm__(sym); \
void fn(void *self, void *qba) { \
    static void (*real)(void*,void*)=0; \
    if (!real) real=(void(*)(void*,void*))real_of(lib, sym); \
    note(tag, qba); \
    if (real) real(self, qba); }

TXHOOK(h_mcu_tx, "_ZN10MCUAdapter17writeDatas_directERK10QByteArray", "libMcuCenter.so", "TX_MCU")
TXHOOK(h_can_tx, "_ZN13CanBusAdapter17writeDatas_directERK10QByteArray", "libCanBus.so", "TX_CAN")
TXHOOK(h_proto_tx, "_ZN13ProtocolUtils10writeDatasERK10QByteArray", "libMsnCommons.so", "TX_PROTO")
