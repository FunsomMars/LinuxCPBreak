/*
 * mcutx.c —— 向 MCU 串口发送一帧（只写，不读、不改串口参数）
 *
 * 用法: mcutx "FA 00 13 59 02 01 00 B3 AF"
 *
 * 安全设计：
 *   - 只 O_WRONLY 打开，不读取（不会抢应用的数据）
 *   - 不调用 tcsetattr（不改波特率/模式）
 *   - 一次 write，写完即关，尽量缩短与应用的写冲突窗口
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    int bytes[64], n = 0, i, fd;
    unsigned char buf[64];
    const char *p, *dev;

    if (argc < 2) { fprintf(stderr, "用法: %s \"FA 00 ...\" [设备]\n", argv[0]); return 1; }
    p = argv[1];
    while (*p && n < 64) {
        while (*p == ' ' || *p == ',') p++;
        if (!*p) break;
        if (sscanf(p, "%x", &i) != 1) break;
        bytes[n++] = i & 0xFF;
        /* 跳过已解析的十六进制 */
        while (*p && ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F'))) p++;
    }
    if (n < 4) { fprintf(stderr, "字节数太少\n"); return 1; }

    dev = (argc > 2) ? argv[2] : "/dev/ttyHS0";
    fd = open(dev, O_WRONLY | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) { perror("open"); return 1; }

    for (i = 0; i < n; i++) buf[i] = (unsigned char)bytes[i];
    if (write(fd, buf, n) != n) { perror("write"); close(fd); return 1; }
    close(fd);
    fprintf(stderr, "已发送 %d 字节\n", n);
    return 0;
}
