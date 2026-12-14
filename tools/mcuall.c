/*
 * mcuall.c —— 全入口帧记录（低开销）
 * 同时钩：
 *   MCUAdapter::onParentRecvMcuProtocol        （基类，各适配器）
 *   MCUAdapter_MsnDecoder::onRecvMcuProtocol   （厂商子类，空调/车门）
 *   CanBusAdapter::onParentRecvMcuProtocol     （libCanBus）
 * 日志：/tmp/all.log，单 fd，每帧一次 write
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>

static int g_fd = -1;

static long g_lines = 0;
static void note(const char *tag, const unsigned char *b, int n)
{
    char line[420];
    int i, o = 0;
    if (g_lines > 50000) return;          /* 上限，保护内存盘 */
    if (g_fd < 0) g_fd = open("/tmp/all.log", O_WRONLY|O_CREAT|O_APPEND, 0644);
    if (g_fd < 0) return;
    g_lines++;
    o += snprintf(line+o, sizeof(line)-o, "%s ", tag);
    for (i=0; i<n && o<(int)sizeof(line)-4; i++)
        o += snprintf(line+o, sizeof(line)-o, "%02X ", b[i]);
    line[o++] = '\n';
    write(g_fd, line, o);
}

static void *real_of(const char *lib, const char *sym)
{
    void *p = dlsym(RTLD_NEXT, sym);
    if (!p) {
        void *h = dlopen(lib, RTLD_NOW | RTLD_NOLOAD);
        if (!h) { char path[128]; snprintf(path,sizeof(path),"/usr/lib/%s",lib); h = dlopen(path, RTLD_NOW|RTLD_GLOBAL); }
        if (h) p = dlsym(h, sym);
    }
    return p;
}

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

#define DEFINE_HOOK(fnname, symstr, libname, tag) \
void fnname(void *self, void *qba) __asm__(symstr); \
void fnname(void *self, void *qba) \
{ \
    static void (*real)(void*, void*) = 0; \
    unsigned char b[96]; \
    if (!real) real = (void(*)(void*,void*))real_of(libname, symstr); \
    int n = qba_read(qba, b, sizeof(b)); \
    if (n > 0) note(tag, b, n); \
    if (real) real(self, qba); \
}

DEFINE_HOOK(h_base,  "_ZN10MCUAdapter23onParentRecvMcuProtocolERK10QByteArray", "libMcuCenter.so", "BASE")
DEFINE_HOOK(h_msnd,  "_ZN21MCUAdapter_MsnDecoder17onRecvMcuProtocolERK10QByteArray", "libMcuCenter.so", "MSND")
DEFINE_HOOK(h_canb,  "_ZN13CanBusAdapter23onParentRecvMcuProtocolERK10QByteArray", "libCanBus.so", "CANB")

/* ---- CAN 帧级回调（判断 MCU 是否透传原始 CAN） ---- */
#define DEFINE_CANHOOK(fnname, symstr) \
void fnname(void *self, unsigned char ch, const unsigned char *d, unsigned char ln) __asm__(symstr); \
void fnname(void *self, unsigned char ch, const unsigned char *d, unsigned char ln) \
{ \
    static void (*real)(void*, unsigned char, const unsigned char*, unsigned char) = 0; \
    char tag[32]; \
    if (!real) real = (void(*)(void*, unsigned char, const unsigned char*, unsigned char))real_of("libCanBus.so", symstr); \
    snprintf(tag, sizeof(tag), "CAN ch=%u len=%u", ch, ln); \
    if (d && ln > 0) note(tag, d, ln); \
    if (real) real(self, ch, d, ln); \
}

DEFINE_CANHOOK(h_canHonda, "_ZN18CanBus_Raise_Honda12recvCanDatasEhPKhh")
DEFINE_CANHOOK(h_canDaojun, "_ZN19CanBus_DaoJun_Honda12recvCanDatasEhPKhh")
