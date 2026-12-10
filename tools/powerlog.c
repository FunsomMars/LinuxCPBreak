/*
 * powerlog.c — 电源/ACC 事件记录器
 *
 * 目的：定位"熄火后屏幕有时立刻灭、有时好几分钟才灭"到底卡在哪一环。
 *
 * 做法：每 2 秒往 /data/powerlog.txt 追加一行，内容为
 *      <uptime秒> <gpio名=值 ...>
 * 并立即 fsync。断电后文件保留，下次开机可直接读取。
 *
 * 判读：
 *   - 熄火后心跳还持续很久 → SoC 没断电（应用清理慢 / MCU 未切电源）
 *   - 熄火后心跳立刻中断   → SoC 已断电，屏幕问题在显示归属而非电源
 *   - 某个 GPIO 在熄火瞬间翻转 → 该引脚就是 ACC/电源信号线
 *
 * 编译（静态，目标机无需任何库）:
 *   gcc -static -O2 -o powerlog powerlog.c
 *
 * 用法:
 *   powerlog [输出文件] [间隔秒]       默认 /data/powerlog.txt 2 秒
 *   powerlog /data/powerlog.txt 1 &    后台运行
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <time.h>
#include <fcntl.h>

#define MAXPINS 64

static int read_file(const char *path, char *buf, int len)
{
    int fd = open(path, O_RDONLY);
    int n;
    if (fd < 0) return -1;
    n = read(fd, buf, len - 1);
    close(fd);
    if (n <= 0) return -1;
    buf[n] = 0;
    /* 去掉换行 */
    while (n > 0 && (buf[n-1] == '\n' || buf[n-1] == '\r')) buf[--n] = 0;
    return n;
}

/* 扫描 /sys/class/gpio/gpioN ，收集已导出的引脚号 */
static int collect_pins(int *pins, int max)
{
    DIR *d = opendir("/sys/class/gpio");
    struct dirent *e;
    int n = 0;
    if (!d) return 0;
    while ((e = readdir(d)) != NULL && n < max) {
        if (strncmp(e->d_name, "gpio", 4) == 0) {
            int num = atoi(e->d_name + 4);
            if (num > 0) pins[n++] = num;
        }
    }
    closedir(d);
    return n;
}

int main(int argc, char **argv)
{
    const char *out = (argc > 1) ? argv[1] : "/data/powerlog.txt";
    int interval = (argc > 2) ? atoi(argv[2]) : 2;
    if (interval <= 0) interval = 2;

    for (;;) {
        char line[1024];
        char buf[64];
        int  off = 0;
        int  pins[MAXPINS];
        int  np, i;
        double up = 0;
        time_t now = time(NULL);
        struct tm tm;

        /* uptime */
        if (read_file("/proc/uptime", buf, sizeof(buf)) >= 0)
            up = atof(buf);

        localtime_r(&now, &tm);

        off += snprintf(line + off, sizeof(line) - off, "%ld %.0f %02d:%02d:%02d",
                        (long)now, up, tm.tm_hour, tm.tm_min, tm.tm_sec);

        /* 所有已导出 GPIO 的电平 */
        np = collect_pins(pins, MAXPINS);
        for (i = 0; i < np && off < (int)sizeof(line) - 24; i++) {
            char p[64];
            snprintf(p, sizeof(p), "/sys/class/gpio/gpio%d/value", pins[i]);
            if (read_file(p, buf, sizeof(buf)) >= 0)
                off += snprintf(line + off, sizeof(line) - off, " g%d=%s", pins[i], buf);
        }
        off += snprintf(line + off, sizeof(line) - off, "\n");

        int fd = open(out, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd >= 0) {
            write(fd, line, off);
            fsync(fd);
            close(fd);
        }
        sleep(interval);
    }
    return 0;
}
