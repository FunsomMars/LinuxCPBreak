/*
 * vsync2.c — 面板刷新率可靠性验证
 *
 * 相比 vsynctest，增加了：
 *   1) 逐次间隔统计（mean/min/max/stddev）—— 抖动大说明不是硬件周期同步
 *   2) 同时测 fb0 和 fb4 —— 若两者一致，说明是同一个 LCD 控制器时钟
 *   3) 连续两轮，观察是否稳定
 *
 * 编译: arm-linux-gnueabihf-gcc -static -O2 -o vsync2 vsync2.c -lm
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <math.h>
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

static void probe(const char *path, int n, int round) {
    int fd = open(path, O_RDWR);
    if (fd < 0) {
        printf("%-8s open failed: %s\n", path, strerror(errno));
        return;
    }
    int z = 0;
    if (ioctl(fd, FBIO_WAITFORVSYNC, &z) != 0) {
        printf("%-8s VSYNC unsupported: %s\n", path, strerror(errno));
        close(fd);
        return;
    }

    double *d = malloc(sizeof(double) * n);
    double prev = now();
    int got = 0;
    for (int i = 0; i < n; i++) {
        if (ioctl(fd, FBIO_WAITFORVSYNC, &z) != 0) break;
        double cur = now();
        d[got++] = cur - prev;
        prev = cur;
    }

    if (got < 4) {
        printf("%-8s only %d samples\n", path, got);
        close(fd);
        free(d);
        return;
    }

    double sum = 0, sum2 = 0, mn = 1e9, mx = 0;
    for (int i = 0; i < got; i++) {
        sum += d[i];
        sum2 += d[i] * d[i];
        if (d[i] < mn) mn = d[i];
        if (d[i] > mx) mx = d[i];
    }
    double mean = sum / got;
    double var = sum2 / got - mean * mean;
    double sd = (var > 0) ? sqrt(var) : 0;

    printf("R%d %-8s n=%3d  mean=%7.2f ms (%6.2f Hz)  min=%7.2f  max=%7.2f  sd=%6.2f ms\n",
           round, path, got, mean * 1000.0, 1.0 / mean, mn * 1000.0, mx * 1000.0,
           sd * 1000.0);
    close(fd);
    free(d);
}

int main(void) {
    printf("=== vsync2: 刷新率可靠性验证 ===\n");
    for (int round = 1; round <= 2; round++) {
        probe("/dev/fb0", 100, round);
        probe("/dev/fb4", 100, round);
    }
    printf("=== 判读 ===\n");
    printf("sd < 1ms 且 min/max 接近 mean  -> 硬件周期同步，可信\n");
    printf("sd 很大或 max 远超 mean        -> 非周期/被调度拖慢，不可信\n");
    printf("fb0 与 fb4 一致                -> 同一个 LCD 时钟\n");
    return 0;
}
