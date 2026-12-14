/*
 * acdlg.c —— 空调对话框 setter 记录器（判断空调数据是否进入应用）
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

static int g_fd = -1;

static void note(const char *fmt, ...)
{
    char b[160];
    va_list ap;
    int n;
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
    note("setACEnable=%d", v);
    if (real) real(self, v);
}

void h_setAirConditionEnable(void *self, int v) __asm__("_ZN15AirConditionDlg21setAirConditionEnableEb");
void h_setAirConditionEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg21setAirConditionEnableEb");
    note("setAirConditionEnable=%d", v);
    if (real) real(self, v);
}

void h_setAirVolume(void *self, int v) __asm__("_ZN15AirConditionDlg12setAirVolumeEh");
void h_setAirVolume(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg12setAirVolumeEh");
    note("setAirVolume=%d", v);
    if (real) real(self, v);
}

void h_setWindDirect(void *self, int v) __asm__("_ZN15AirConditionDlg13setWindDirectEh");
void h_setWindDirect(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg13setWindDirectEh");
    note("setWindDirect=%d", v);
    if (real) real(self, v);
}

void h_setVisible(void *self, int v) __asm__("_ZN15AirConditionDlg10setVisibleEb");
void h_setVisible(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg10setVisibleEb");
    note("setVisible=%d", v);
    if (real) real(self, v);
}

void h_setACVisible(void *self, int v) __asm__("_ZN15AirConditionDlg12setACVisibleEb");
void h_setACVisible(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg12setACVisibleEb");
    note("setACVisible=%d", v);
    if (real) real(self, v);
}

void h_setAutoModeEnable(void *self, int v) __asm__("_ZN15AirConditionDlg17setAutoModeEnableEb");
void h_setAutoModeEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg17setAutoModeEnableEb");
    note("setAutoModeEnable=%d", v);
    if (real) real(self, v);
}

void h_setCirculationMode(void *self, int v) __asm__("_ZN15AirConditionDlg18setCirculationModeEh");
void h_setCirculationMode(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg18setCirculationModeEh");
    note("setCirculationMode=%d", v);
    if (real) real(self, v);
}

void h_setPTCEnable(void *self, int v) __asm__("_ZN15AirConditionDlg12setPTCEnableEb");
void h_setPTCEnable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = (void (*)(void *, int))real_of("_ZN15AirConditionDlg12setPTCEnableEb");
    note("setPTCEnable=%d", v);
    if (real) real(self, v);
}

void h_setTemp(void *self, float a, float b) __asm__("_ZN15AirConditionDlg14setTemperatureEff");
void h_setTemp(void *self, float a, float b)
{
    static void (*real)(void *, float, float) = 0;
    if (!real) real = (void (*)(void *, float, float))real_of("_ZN15AirConditionDlg14setTemperatureEff");
    note("setTemperature=%.1f/%.1f", a, b);
    if (real) real(self, a, b);
}
