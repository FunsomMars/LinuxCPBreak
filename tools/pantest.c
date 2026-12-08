/*
 * pantest.c — 测量 FBIOPAN_DISPLAY 是否与 vsync 同步
 *
 * 如果每次 pan 耗时 ≈ 一个刷新周期（29ms），说明驱动已经同步，撕裂另有原因；
 * 如果耗时 ≈ 0，说明翻转不等 vsync —— 这就是撕裂的根源，可以用 LD_PRELOAD 补一次等待。
 *
 * 编译: arm-linux-gnueabihf-gcc -static -O2 -o pantest pantest.c
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <unistd.h>

static double now(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec + (double)tv.tv_usec / 1e6;
}

int main(int argc, char **argv) {
    const char *path = (argc > 1) ? argv[1] : "/dev/fb4";
    int fd = open(path, O_RDWR);
    if (fd < 0) { printf("open %s: %s\n", path, strerror(errno)); return 1; }

    struct fb_var_screeninfo v;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) != 0) {
        printf("FBIOGET_VSCREENINFO: %s\n", strerror(errno)); return 1;
    }
    printf("fb=%s  visible=%ux%u  virtual=%ux%u  yoffset=%u\n",
           path, v.xres, v.yres, v.xres_virtual, v.yres_virtual, v.yoffset);

    if (v.yres_virtual < v.yres * 2) {
        printf("单缓冲（yres_virtual 不足两屏），无法测试 pan\n");
        return 0;
    }

    int n = 12;
    double sum = 0, mn = 1e9, mx = 0;
    unsigned base = v.yoffset;
    for (int i = 0; i < n; i++) {
        struct fb_var_screeninfo t = v;
        t.yoffset = (i & 1) ? v.yres : 0;
        t.activate = FB_ACTIVATE_NOW;
        double t0 = now();
        int r = ioctl(fd, FBIOPAN_DISPLAY, &t);
        double dt = now() - t0;
        if (r != 0) { printf("pan failed: %s\n", strerror(errno)); break; }
        sum += dt; if (dt < mn) mn = dt; if (dt > mx) mx = dt;
        printf("  pan#%02d -> yoffset=%u  %.3f ms\n", i, t.yoffset, dt * 1000.0);
    }
    printf("--- mean=%.2f ms  min=%.2f  max=%.2f ---\n", sum / n * 1000.0, mn * 1000.0, mx * 1000.0);
    printf("判读: mean≈29ms → 已与 vsync 同步;  mean<1ms → 不同步（撕裂来源）\n");

    /* 恢复 */
    struct fb_var_screeninfo r = v;
    r.yoffset = base;
    ioctl(fd, FBIOPAN_DISPLAY, &r);
    close(fd);
    return 0;
}
