/*
 * vsynctest.c — 实测面板刷新率与内存带宽
 *
 * 编译: arm-linux-gnueabihf-gcc -static -O2 -o vsynctest vsynctest.c
 * 用途: 在盒子上运行，回答两个问题：
 *   1) 面板真实刷新率是多少（FBIO_WAITFORVSYNC 计时）
 *   2) 内存实际可用带宽是多少（memcpy 吞吐）
 */
#define _GNU_SOURCE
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
    const char *fbpath = (argc > 1) ? argv[1] : "/dev/fb0";
    printf("=== vsynctest ===\n");
    printf("fb: %s\n", fbpath);

    /* ---------- 1. 面板刷新率 ---------- */
    int fd = open(fbpath, O_RDWR);
    if (fd < 0) {
        printf("VSYNC: open failed: %s\n", strerror(errno));
    } else {
        int zero = 0, ok = 0, iters = 120;
        double t0 = now();
        for (int i = 0; i < iters; i++) {
            if (ioctl(fd, FBIO_WAITFORVSYNC, &zero) != 0) break;
            ok++;
        }
        double t1 = now();
        if (ok >= 10) {
            printf("VSYNC: %d/%d ok, elapsed=%.3fs -> REFRESH = %.2f Hz\n",
                   ok, iters, t1 - t0, ok / (t1 - t0));
        } else {
            printf("VSYNC: unsupported (ok=%d, errno=%d %s)\n", ok, errno,
                   strerror(errno));
        }
        close(fd);
    }

    /* ---------- 2. 内存带宽 ---------- */
    size_t frame = 1920u * 720u * 4u; /* 5.53 MB, 一帧 32bpp */
    unsigned char *a = malloc(frame);
    unsigned char *b = malloc(frame);
    if (!a || !b) {
        printf("MEM: malloc failed\n");
        return 0;
    }
    memset(a, 0xA5, frame);
    memset(b, 0x5A, frame);

    int loops = 30;
    volatile unsigned char sink = 0;
    double m0 = now();
    for (int i = 0; i < loops; i++) {
        memcpy(b, a, frame);
        sink ^= b[(i * 7919u) % frame];   /* 防止被优化掉 */
    }
    double m1 = now();
    double mb = (double)frame * loops / (1024.0 * 1024.0);
    printf("MEMCPY: %.1f MB in %.3fs -> %.1f MB/s (read+write)\n", mb, m1 - m0,
           mb / (m1 - m0));

    /* memset 只写，更接近 fb 填充的负载 */
    double z0 = now();
    for (int i = 0; i < loops; i++) {
        memset(b, i, frame);
        sink ^= b[(i * 104729u) % frame];
    }
    double z1 = now();
    printf("MEMSET: %.1f MB in %.3fs -> %.1f MB/s (write only)\n", mb, z1 - z0,
           mb / (z1 - z0));

    printf("sink=%u (防止优化)\n", (unsigned)sink);
    free(a);
    free(b);
    return 0;
}
