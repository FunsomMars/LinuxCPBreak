/*
 * vsyncshim_diag.c —— 诊断版垫片
 *   1) arkapi_show_fb：翻页前等 vsync（与发布版相同行为）
 *   2) arkapi_init_fb_display：打印显示初始化参数（录像/视频尺寸）
 *   3) ScreenStreamSetWidthHeight / ScreenStreamSetAVCC：打印流参数（CarPlay 用）
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

typedef int (*show_fb_t)(int, int);
typedef int (*init_fb_t)(int, int, int, int);

static show_fb_t g_real_show = 0;
static int       g_ready = 0;
static int       g_disabled = 0;
static int       g_logged_init = 0;
static int       g_logged_wh = 0;

static void logf_(const char *fmt, ...)
    __attribute__((format(printf, 1, 2)));
static void logf_(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    int n;
    int fd;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf) - 2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(buf) - 2) n = sizeof(buf) - 2;
    buf[n++] = '\n';
    fd = open("/tmp/vsyncshim.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { write(fd, buf, n); close(fd); }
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
    g_disabled = (off && off[0] == '1');
    logf_("vsyncshim: loaded (%s)", g_disabled ? "DISABLED" : "vsync-before-flip on");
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

/* 显示初始化：把传入的 4 个整数打出来，用于判断视频/显示尺寸 */
int arkapi_init_fb_display(int a, int b, int c, int d)
{
    static init_fb_t real = 0;
    if (!g_ready) shim_init();
    if (!real) {
        real = (init_fb_t)dlsym(RTLD_NEXT, "arkapi_init_fb_display");
        if (!real) {
            void *h = dlopen("libarkcmn.so", RTLD_LAZY);
            if (h) real = (init_fb_t)dlsym(h, "arkapi_init_fb_display");
        }
    }
    if (!g_logged_init) {
        logf_("init_fb_display args: %d, %d, %d, %d", a, b, c, d);
        g_logged_init = 1;
    }
    return real ? real(a, b, c, d) : -1;
}

/* CarPlay 流参数（msncarlife 不使用，无副作用） */
void ScreenStreamSetWidthHeight(int a, int b, int c)
{
    if (!g_ready) shim_init();
    if (!g_logged_wh) {
        logf_("ScreenStreamSetWidthHeight: %d, %d, %d", a, b, c);
        g_logged_wh = 1;
    }
}
