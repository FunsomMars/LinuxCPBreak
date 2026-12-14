/*
 * mcuac.c —— MsnDecoder 协议帧 + 空调 UI 值 联合记录
 *
 * 目的：一次按键同时记录
 *   RX <hex>            ← MCUAdapter_MsnDecoder::onRecvMcuProtocol 收到的帧
 *   UI <name>=<value>   ← 应用随后设置的空调字段
 * 这样可以直接把帧里的字节和字段值对上，解出空调协议。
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

static void note(const char *fmt, ...)
{
    char b[400];
    va_list ap;
    int n;
    if (g_fd < 0) g_fd = open("/tmp/mcuac.log", O_WRONLY|O_CREAT|O_APPEND, 0644);
    if (g_fd < 0) return;
    va_start(ap, fmt);
    n = vsnprintf(b, sizeof(b)-2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(b)-2) n = sizeof(b)-2;
    b[n++] = '\n';
    write(g_fd, b, n);
}

static void *real_of(const char *envvar, const char *lib, const char *sym)
{
    void *p = dlsym(RTLD_NEXT, sym);
    if (!p) {
        void *h = dlopen(lib, RTLD_NOW | RTLD_NOLOAD);
        if (!h) { char path[128]; snprintf(path, sizeof(path), "/usr/lib/%s", lib); h = dlopen(path, RTLD_NOW | RTLD_GLOBAL); }
        if (h) p = dlsym(h, sym);
    }
    (void)envvar;
    return p;
}

/* QByteArray: size at +8, data at +16 */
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

/* MsnDecoder 协议入口 */
void msndec_recv(void *self, void *qba) __asm__("_ZN21MCUAdapter_MsnDecoder17onRecvMcuProtocolERK10QByteArray");
void msndec_recv(void *self, void *qba)
{
    static void (*real)(void *, void *) = 0;
    unsigned char b[96];
    char line[400];
    int n, i, o=0;
    if (!real) real = (void (*)(void *, void *))real_of("", "libMcuCenter.so",
        "_ZN21MCUAdapter_MsnDecoder17onRecvMcuProtocolERK10QByteArray");
    n = qba_read(qba, b, sizeof(b));
    if (n > 0) {
        o += snprintf(line+o, sizeof(line)-o, "RX ");
        for (i=0; i<n && o<(int)sizeof(line)-4; i++) o += snprintf(line+o, sizeof(line)-o, "%02X ", b[i]);
        line[o]=0;
        note("%s", line);
    }
    if (real) real(self, qba);
}

void h_setACEnable(void *self, int v) __asm__("_ZN15AirConditionDlg11setACEnableEb");
void h_setACEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("", "libMsnCommons.so", "_ZN15AirConditionDlg11setACEnableEb");
    note("UI setACEnable=%d", v);
    if (real) real(self, v);
}

void h_setAirConditionEnable(void *self, int v) __asm__("_ZN15AirConditionDlg21setAirConditionEnableEb");
void h_setAirConditionEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("", "libMsnCommons.so", "_ZN15AirConditionDlg21setAirConditionEnableEb");
    note("UI setAirConditionEnable=%d", v);
    if (real) real(self, v);
}

void h_setAirVolume(void *self, int v) __asm__("_ZN15AirConditionDlg12setAirVolumeEh");
void h_setAirVolume(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("", "libMsnCommons.so", "_ZN15AirConditionDlg12setAirVolumeEh");
    note("UI setAirVolume=%d", v);
    if (real) real(self, v);
}

void h_setWindDirect(void *self, int v) __asm__("_ZN15AirConditionDlg13setWindDirectEh");
void h_setWindDirect(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("", "libMsnCommons.so", "_ZN15AirConditionDlg13setWindDirectEh");
    note("UI setWindDirect=%d", v);
    if (real) real(self, v);
}

void h_setACVisible(void *self, int v) __asm__("_ZN15AirConditionDlg12setACVisibleEb");
void h_setACVisible(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("", "libMsnCommons.so", "_ZN15AirConditionDlg12setACVisibleEb");
    note("UI setACVisible=%d", v);
    if (real) real(self, v);
}

void h_setAutoModeEnable(void *self, int v) __asm__("_ZN15AirConditionDlg17setAutoModeEnableEb");
void h_setAutoModeEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("", "libMsnCommons.so", "_ZN15AirConditionDlg17setAutoModeEnableEb");
    note("UI setAutoModeEnable=%d", v);
    if (real) real(self, v);
}

void h_setCirculationMode(void *self, int v) __asm__("_ZN15AirConditionDlg18setCirculationModeEh");
void h_setCirculationMode(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("", "libMsnCommons.so", "_ZN15AirConditionDlg18setCirculationModeEh");
    note("UI setCirculationMode=%d", v);
    if (real) real(self, v);
}

void h_setPTCEnable(void *self, int v) __asm__("_ZN15AirConditionDlg12setPTCEnableEb");
void h_setPTCEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("", "libMsnCommons.so", "_ZN15AirConditionDlg12setPTCEnableEb");
    note("UI setPTCEnable=%d", v);
    if (real) real(self, v);
}
