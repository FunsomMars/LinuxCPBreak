/*
 * vsyncshim.c — 让 CarPlay 翻页等垂直同步，消除撕裂
 *
 * 原理
 *   libScreenStream.so / libarkadapt.so 调用 arkapi_show_fb(fd, addr) 切换显示缓冲地址，
 *   但没有先等垂直同步 → 翻页可能落在扫描过程中 → 上半屏旧帧、下半屏新帧 = 撕裂。
 *   libarkcmn.so 提供 arkapi_wait_for_vsync(fd)（= ioctl(fd, FBIO_WAITFORVSYNC, 0)）。
 *   本垫片拦截 arkapi_show_fb，在调用真正实现之前先等一次 vsync。
 *
 * 部署（★绝对不能写进 /etc/profile 全局导出，上次变砖就是这么来的）
 *   /usr/bin/carplay           → 改成包装脚本
 *   /usr/bin/carplay.real      → 原二进制
 *   包装脚本: exec env LD_PRELOAD=/data/vsyncshim.so /usr/bin/carplay.real "$@"
 *
 * 关掉垫片（不改文件）
 *   export VSYNCSHIM_OFF=1     → 直接透传，不等待
 *
 * 日志
 *   /tmp/vsyncshim.log         → 记录加载与调用计数，便于事后核对
 *
 * 兼容性要求（重要）
 *   目标机 glibc 2.27。必须用 glibc ≤2.27 的工具链编译，
 *   否则会出现 "version `GLIBC_2.34' not found" 导致整个进程起不来。
 *   本文件刻意不使用 stdio/printf，只用 open/write/close/ioctl/dlsym，
 *   这些符号在 glibc 2.4 时代就已定型。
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
static unsigned long g_calls = 0;
static unsigned long g_bytes = 0;
static int g_dumped = 0;

static void log_line(const char *s)
{
    int fd = open("/tmp/vsyncshim.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        write(fd, s, strlen(s));
        close(fd);
    }
}

static void log_num(const char *prefix, unsigned long v)
{
    char buf[64];
    int  i = 0, j;
    char tmp[24];
    int  n = 0;

    while (*prefix && i < 48) buf[i++] = *prefix++;
    if (v == 0) tmp[n++] = '0';
    while (v > 0) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    for (j = n - 1; j >= 0 && i < 62; j--) buf[i++] = tmp[j];
    buf[i++] = '\n';
    buf[i]   = 0;
    log_line(buf);
}

static void log_n3(const char *prefix, long a, long b, long c)
{
    char buf[96];
    int  i = 0, j, n;
    char tmp[24];
    const char *p = prefix;

    while (*p && i < 40) buf[i++] = *p++;
    for (int k = 0; k < 3; k++) {
        long v = (k == 0) ? a : (k == 1 ? b : c);
        n = 0;
        if (v < 0) { buf[i++] = '-'; v = -v; }
        if (v == 0) tmp[n++] = '0';
        while (v > 0) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
        for (j = n - 1; j >= 0 && i < 88; j--) buf[i++] = tmp[j];
        if (k < 2) buf[i++] = ',';
    }
    buf[i++] = '\n';
    buf[i] = 0;
    log_line(buf);
}

static void shim_init(void)
{
    const char *off;

    /* 首选 RTLD_NEXT（调用者是 libScreenStream/libarkadapt，真正的实现在 libarkcmn） */
    g_real_show = (show_fb_t)dlsym(RTLD_NEXT, "arkapi_show_fb");

    /* 兜底：某些情况下 RTLD_NEXT 找不到，显式加载 libarkcmn 再取一次 */
    if (!g_real_show) {
        void *h = dlopen("libarkcmn.so", RTLD_LAZY);
        if (!h) h = dlopen("/usr/lib/libarkcmn.so", RTLD_LAZY);
        if (h) g_real_show = (show_fb_t)dlsym(h, "arkapi_show_fb");
        if (g_real_show)
            log_line("vsyncshim: resolved via dlopen(libarkcmn.so)\n");
    }
    off = getenv("VSYNCSHIM_OFF");
    g_disabled = (off && off[0] == '1') ? 1 : 0;

    if (!g_real_show)
        log_line("vsyncshim: WARN arkapi_show_fb not found (RTLD_NEXT)\n");
    else if (g_disabled)
        log_line("vsyncshim: loaded but DISABLED by VSYNCSHIM_OFF=1\n");
    else
        log_line("vsyncshim: loaded, vsync-before-flip enabled\n");

    g_ready = 1;
}

int arkapi_show_fb(int fd, int addr)
{
    if (!g_ready)
        shim_init();

    if (!g_real_show)
        return -1;            /* 找不到原实现：明确失败，便于发现 */

    if (!g_disabled && fd >= 0) {
        int zero = 0;
        ioctl(fd, FBIO_WAITFORVSYNC, &zero);   /* 等消隐，翻页落在回扫期间 */
        g_calls++;
        if (g_calls == 1 || (g_calls % 300) == 0)
            log_num("vsyncshim: flips=", g_calls);
    }

    return g_real_show(fd, addr);
}

/* ------------------------------------------------------------------
 * 诊断用：把 CarPlay 协商到的推流分辨率打出来
 *   ScreenStreamSetWidthHeight(r0, r1, r2)：实现在 libScreenStream.so，
 *   反汇编显示它把 r1/r2 存进 context（offset 0xc / 0x10），r0 未使用。
 *   因此这里按三参数拦截，日志里第 2、3 个数字就是 宽,高。
 * ------------------------------------------------------------------ */
typedef void (*setwh_t)(int, int, int);

void ScreenStreamSetWidthHeight(int a, int b, int c)
{
    static setwh_t real_setwh = 0;

    if (!g_ready)
        shim_init();

    if (!real_setwh) {
        real_setwh = (setwh_t)dlsym(RTLD_NEXT, "ScreenStreamSetWidthHeight");
        if (!real_setwh) {
            void *h = dlopen("libScreenStream.so", RTLD_LAZY);
            if (!h) h = dlopen("/usr/lib/libScreenStream.so", RTLD_LAZY);
            if (h) real_setwh = (setwh_t)dlsym(h, "ScreenStreamSetWidthHeight");
        }
    }

    log_n3("vsyncshim: ScreenStreamSetWidthHeight(w,h,?)=", a, b, c);

    if (real_setwh)
        real_setwh(a, b, c);
}

/* ------------------------------------------------------------------
 * 诊断用：dump 前几帧的压缩码流，用于解析 H.264 SPS 得到真实编码分辨率
 *   PushFrame(buf, len) —— libScreenStream.so 导出
 *   只在启动初期 dump 前 3 帧，每帧最多 512 字节，写 /tmp/frame_N.hex
 * ------------------------------------------------------------------ */
typedef int (*pushframe_t)(void *, int);

static void dump_hex(const char *path, const unsigned char *p, int n)
{
    static const char hx[] = "0123456789abcdef";
    char out[1200];
    int i, o = 0;
    if (n > 512) n = 512;
    for (i = 0; i < n && o < (int)sizeof(out) - 3; i++) {
        out[o++] = hx[(p[i] >> 4) & 0xF];
        out[o++] = hx[p[i] & 0xF];
    }
    out[o++] = '\n';
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) { write(fd, out, o); close(fd); }
}

int PushFrame(void *buf, int len)
{
    static pushframe_t real_push = 0;
    static int frames = 0;

    if (!g_ready)
        shim_init();

    if (!real_push) {
        real_push = (pushframe_t)dlsym(RTLD_NEXT, "PushFrame");
        if (!real_push) {
            void *h = dlopen("libScreenStream.so", RTLD_LAZY);
            if (!h) h = dlopen("/usr/lib/libScreenStream.so", RTLD_LAZY);
            if (h) real_push = (pushframe_t)dlsym(h, "PushFrame");
        }
    }

    if (buf && len > 0) {
        /* 强制关键帧：存在 /data/kf 时调用 force_key_frame()（定义在 libcarplay.so） */
        if (access("/data/kf", F_OK) == 0) {
            typedef void (*kf_t)(void);
            static kf_t kf = (kf_t)-1;
            if (kf == (kf_t)-1) {
                kf = (kf_t)dlsym(RTLD_DEFAULT, "force_key_frame");
                if (!kf) {
                    void *h = dlopen("libcarplay.so", RTLD_LAZY);
                    if (h) kf = (kf_t)dlsym(h, "force_key_frame");
                }
            }
            if (kf && kf != (kf_t)-1) {
                kf();
                log_n3("vsyncshim: force_key_frame called, frame=", frames, 0, 0);
            } else {
                log_line("vsyncshim: force_key_frame NOT found\n");
            }
            unlink("/data/kf");
        }

        /* 按需抓帧：存在 /data/dump_on 时抓取，最多 80 帧 */
        if (access("/data/dump_on", F_OK) == 0 && g_dumped < 80) {
            char path[32] = "/tmp/frame_0.hex";
            path[11] = (char)('0' + (frames < 10 ? frames : 9));
            dump_hex(path, (const unsigned char *)buf, len);
            /* 同时写完整二进制（用于在 PC 上解码验证画质） */
            char bpath[40] = "/tmp/full_00.bin";
            bpath[10] = (char)('0' + (g_dumped / 10) % 10);
            bpath[11] = (char)('0' + g_dumped % 10);
            g_dumped++;
            int fd = open(bpath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0) {
                int left = (len > 200000) ? 200000 : len;
                write(fd, buf, left);
                close(fd);
            }
            log_n3("vsyncshim: PushFrame#", frames, len, 0);
        }
        frames++;
        g_bytes += (unsigned)len;
        /* 每 60 帧统计一次码率（假设 30fps → 约 2 秒窗口） */
        if ((frames % 60) == 0) {
            log_n3("vsyncshim: frames=", frames, (long)(g_bytes / 1024), 0);
            g_bytes = 0;
        }
    }

    return real_push ? real_push(buf, len) : 0;
}

/* ------------------------------------------------------------------
 * 诊断用：抓 AVCC extradata（里面含 SPS/PPS，可解出编码分辨率）
 *   ScreenStreamSetAVCC(ctx?, data, len) —— 实参 r1=data, r2=len
 * ------------------------------------------------------------------ */
typedef int (*setavcc_t)(void *, void *, int);

int ScreenStreamSetAVCC(void *a, void *data, int len)
{
    static setavcc_t real_setavcc = 0;

    if (!g_ready)
        shim_init();

    if (!real_setavcc) {
        real_setavcc = (setavcc_t)dlsym(RTLD_NEXT, "ScreenStreamSetAVCC");
        if (!real_setavcc) {
            void *h = dlopen("libScreenStream.so", RTLD_LAZY);
            if (!h) h = dlopen("/usr/lib/libScreenStream.so", RTLD_LAZY);
            if (h) real_setavcc = (setavcc_t)dlsym(h, "ScreenStreamSetAVCC");
        }
    }

    if (data && len > 0) {
        dump_hex("/tmp/avcc.hex", (const unsigned char *)data, len);
        log_n3("vsyncshim: AVCC(len,?,?)=", len, 0, 0);
    }

    return real_setavcc ? real_setavcc(a, data, len) : 0;
}
