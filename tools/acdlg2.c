/*
 * acdlg2.c —— 空调 setter 记录 + 调用者定位
 *
 * 记录：setter 值 + 调用者返回地址（2 层）+ 首次调用时 dump /proc/self/maps
 * 用 /tmp/acmaps.txt 把地址映射到具体库，从而找出"谁在喂空调数据"。
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static int g_fd = -1;
static int g_map_dumped = 0;

static void dump_maps(void)
{
    int in, out;
    char buf[2048];
    int n;
    if (g_map_dumped) return;
    g_map_dumped = 1;
    in = open("/proc/self/maps", O_RDONLY);
    if (in < 0) return;
    out = open("/tmp/acmaps.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644);
    if (out < 0) { close(in); return; }
    while ((n = read(in, buf, sizeof(buf))) > 0) write(out, buf, n);
    close(in); close(out);
}

static void note(const char *fmt, ...)
{
    char b[200];
    va_list ap;
    int n;
    dump_maps();
    if (g_fd < 0) g_fd = open("/tmp/acdlg.log", O_WRONLY|O_CREAT|O_APPEND, 0644);
    if (g_fd < 0) return;
    va_start(ap, fmt);
    n = vsnprintf(b, sizeof(b)-2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(b)-2) n = sizeof(b)-2;
    b[n++] = '\n';
    write(g_fd, b, n);
}

static void *real_of(const char *sym)
{
    void *p = dlsym(RTLD_NEXT, sym);
    if (!p) {
        void *h = dlopen("libMsnCommons.so", RTLD_NOW | RTLD_NOLOAD);
        if (!h) h = dlopen("/usr/lib/libMsnCommons.so", RTLD_NOW | RTLD_GLOBAL);
        if (h) p = dlsym(h, sym);
    }
    return p;
}

void h_setACEnable(void *self, int v) __asm__("_ZN15AirConditionDlg11setACEnableEb");
void h_setACEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg11setACEnableEb");
    note("setACEnable=%d caller=%p/%p", v,
         __builtin_return_address(0), __builtin_return_address(1));
    if (real) real(self, v);
}

void h_setAirConditionEnable(void *self, int v) __asm__("_ZN15AirConditionDlg21setAirConditionEnableEb");
void h_setAirConditionEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg21setAirConditionEnableEb");
    note("setAirConditionEnable=%d caller=%p/%p", v,
         __builtin_return_address(0), __builtin_return_address(1));
    if (real) real(self, v);
}

void h_setAirVolume(void *self, int v) __asm__("_ZN15AirConditionDlg12setAirVolumeEh");
void h_setAirVolume(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg12setAirVolumeEh");
    note("setAirVolume=%d caller=%p/%p", v,
         __builtin_return_address(0), __builtin_return_address(1));
    if (real) real(self, v);
}

void h_setWindDirect(void *self, int v) __asm__("_ZN15AirConditionDlg13setWindDirectEh");
void h_setWindDirect(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg13setWindDirectEh");
    note("setWindDirect=%d caller=%p/%p", v,
         __builtin_return_address(0), __builtin_return_address(1));
    if (real) real(self, v);
}

void h_setVisible(void *self, int v) __asm__("_ZN15AirConditionDlg10setVisibleEb");
void h_setVisible(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg10setVisibleEb");
    note("setVisible=%d caller=%p/%p", v,
         __builtin_return_address(0), __builtin_return_address(1));
    if (real) real(self, v);
}

void h_setACVisible(void *self, int v) __asm__("_ZN15AirConditionDlg12setACVisibleEb");
void h_setACVisible(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg12setACVisibleEb");
    note("setACVisible=%d caller=%p/%p", v,
         __builtin_return_address(0), __builtin_return_address(1));
    if (real) real(self, v);
}

void h_setAutoModeEnable(void *self, int v) __asm__("_ZN15AirConditionDlg17setAutoModeEnableEb");
void h_setAutoModeEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg17setAutoModeEnableEb");
    note("setAutoModeEnable=%d caller=%p/%p", v,
         __builtin_return_address(0), __builtin_return_address(1));
    if (real) real(self, v);
}

void h_setCirculationMode(void *self, int v) __asm__("_ZN15AirConditionDlg18setCirculationModeEh");
void h_setCirculationMode(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg18setCirculationModeEh");
    note("setCirculationMode=%d caller=%p/%p", v,
         __builtin_return_address(0), __builtin_return_address(1));
    if (real) real(self, v);
}

void h_setPTCEnable(void *self, int v) __asm__("_ZN15AirConditionDlg12setPTCEnableEb");
void h_setPTCEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg12setPTCEnableEb");
    note("setPTCEnable=%d caller=%p/%p", v,
         __builtin_return_address(0), __builtin_return_address(1));
    if (real) real(self, v);
}
