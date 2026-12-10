/*
 * vsyncshim_min.c — 发布用最小垫片：只在翻页前等垂直同步（消除撕裂）
 * 不含任何诊断/抓帧钩子，行为与 V4/V5 镜像内的一致。
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

typedef int (*show_fb_t)(int fd, int addr);

static show_fb_t g_real_show = 0;
static int      g_ready     = 0;
static int      g_disabled  = 0;

static void log_line(const char *s)
{
    int fd = open("/tmp/vsyncshim.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { write(fd, s, strlen(s)); close(fd); }
}

static void shim_init(void)
{
    const char *off = getenv("VSYNCSHIM_OFF");
    g_real_show = (show_fb_t)dlsym(RTLD_NEXT, "arkapi_show_fb");
    if (!g_real_show) {
        void *h = dlopen("libarkcmn.so", RTLD_LAZY);
        if (!h) h = dlopen("/usr/lib/libarkcmn.so", RTLD_LAZY);
        if (h) g_real_show = (show_fb_t)dlsym(h, "arkapi_show_fb");
    }
    g_disabled = (off && off[0] == '1') ? 1 : 0;
    if (!g_real_show) log_line("vsyncshim: WARN arkapi_show_fb not found\n");
    else if (g_disabled) log_line("vsyncshim: loaded but DISABLED\n");
    else log_line("vsyncshim: loaded, vsync-before-flip enabled\n");
    g_ready = 1;
}

int arkapi_show_fb(int fd, int addr)
{
    if (!g_ready) shim_init();
    if (!g_real_show) return -1;
    if (!g_disabled && fd >= 0) {
        int zero = 0;
        ioctl(fd, FBIO_WAITFORVSYNC, &zero);
    }
    return g_real_show(fd, addr);
}
