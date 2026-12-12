/*
 * canlog.c —— 车辆 CAN 报文记录垫片
 *
 * 目的：摸清这个盒子能从车上拿到哪些数据。
 *
 * 原理：MsnCoreApp 通过 libCanBus 的 CanBus_Raise_Honda 接收 MCU 转发来的 CAN 帧，
 *       入口是 recvCanDatas(this, id, data, len)。这里拦截该函数，
 *       把 (id, data) 记到 /tmp/canlog.txt，然后原样转给真实实现 ——
 *       只记录，不影响任何行为。
 *
 * 去重：同一个 id 的 payload 没变化就不重复记录，日志只记"变化"，
 *       这样用户每做一个动作（开门/调空调），日志里出现的就是对应报文。
 *
 * 用法：由 /usr/bin/MsnCoreApp 包装脚本注入（只作用于该进程）。
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>

static long g_lines = 0;
static int  g_busy = 0;

/* 每个 id 上次的 payload，用于去重 */
static unsigned char g_last[256][16];
static unsigned char g_lastlen[256];
static unsigned char g_seen[256];

static void logline(const char *s)
{
    if (g_busy) return;
    if (g_lines > 20000) return;
    g_busy = 1;
    int fd = open("/tmp/canlog.txt", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        write(fd, s, strlen(s));
        close(fd);
        g_lines++;
    }
    g_busy = 0;
}

typedef void (*recv_t)(void *, unsigned char, const unsigned char *, unsigned char);

static void handle(const char *who, void *self, unsigned char id,
                   const unsigned char *data, unsigned char len, recv_t real)
{
    if (data && len > 0) {
        unsigned int n = (len > 16) ? 16 : len;
        int changed = !g_seen[id] || g_lastlen[id] != len;
        unsigned int i;

        if (!changed) {
            for (i = 0; i < n; i++)
                if (g_last[id][i] != data[i]) { changed = 1; break; }
        }

        if (changed) {
            char line[192];
            int o = 0;
            double up = 0.0;
            int f = open("/proc/uptime", O_RDONLY);
            if (f >= 0) {
                char b[32];
                int r = read(f, b, sizeof(b) - 1);
                close(f);
                if (r > 0) { b[r] = 0; up = atof(b); }
            }
            o += snprintf(line + o, sizeof(line) - o,
                          "t=%ld up=%.0f %s id=%02X len=%u data=",
                          (long)time(0), up, who, id, len);
            for (i = 0; i < n && o < (int)sizeof(line) - 4; i++)
                o += snprintf(line + o, sizeof(line) - o, "%02X ", data[i]);
            line[o++] = '\n';
            line[o] = 0;
            logline(line);

            g_seen[id] = 1;
            g_lastlen[id] = len;
            for (i = 0; i < n; i++) g_last[id][i] = data[i];
        }
    }
    if (real) real(self, id, data, len);
}


void h_BS_Mazda12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN16CanBus_XBS_Mazda12recvCanDatasEhPKhh");
void h_BS_Mazda12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN16CanBus_XBS_Mazda12recvCanDatasEhPKhh");
    handle("N16CanBus_XBS_Mazda12rec", self, id, data, len, real);
}

void h_se_Haval12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN18CanBus_Raise_Haval12recvCanDatasEhPKhh");
void h_se_Haval12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN18CanBus_Raise_Haval12recvCanDatasEhPKhh");
    handle("N18CanBus_Raise_Haval12r", self, id, data, len, real);
}

void h_lkswagen12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN23CanBus_Raise_Volkswagen12recvCanDatasEhPKhh");
void h_lkswagen12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN23CanBus_Raise_Volkswagen12recvCanDatasEhPKhh");
    handle("N23CanBus_Raise_Volkswag", self, id, data, len, real);
}

void h_us_XinRi12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN12CanBus_XinRi12recvCanDatasEhPKhh");
void h_us_XinRi12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN12CanBus_XinRi12recvCanDatasEhPKhh");
    handle("N12CanBus_XinRi12recvCan", self, id, data, len, real);
}

void h_aise_GAC12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN16CanBus_Raise_GAC12recvCanDatasEhPKhh");
void h_aise_GAC12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN16CanBus_Raise_GAC12recvCanDatasEhPKhh");
    handle("N16CanBus_Raise_GAC12rec", self, id, data, len, real);
}

void h__Venucia12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN20CanBus_Raise_Venucia12recvCanDatasEhPKhh");
void h__Venucia12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN20CanBus_Raise_Venucia12recvCanDatasEhPKhh");
    handle("N20CanBus_Raise_Venucia1", self, id, data, len, real);
}

void h_se_Honda12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN18CanBus_Raise_Honda12recvCanDatasEhPKhh");
void h_se_Honda12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN18CanBus_Raise_Honda12recvCanDatasEhPKhh");
    handle("N18CanBus_Raise_Honda12r", self, id, data, len, real);
}

void h_e_Nissan12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN19CanBus_Raise_Nissan12recvCanDatasEhPKhh");
void h_e_Nissan12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN19CanBus_Raise_Nissan12recvCanDatasEhPKhh");
    handle("N19CanBus_Raise_Nissan12", self, id, data, len, real);
}

void h_un_Honda12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN19CanBus_DaoJun_Honda12recvCanDatasEhPKhh");
void h_un_Honda12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN19CanBus_DaoJun_Honda12recvCanDatasEhPKhh");
    handle("N19CanBus_DaoJun_Honda12", self, id, data, len, real);
}

void h__Renault12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN20CanBus_Raise_Renault12recvCanDatasEhPKhh");
void h__Renault12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN20CanBus_Raise_Renault12recvCanDatasEhPKhh");
    handle("N20CanBus_Raise_Renault1", self, id, data, len, real);
}

void h_Raise_GM12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN15CanBus_Raise_GM12recvCanDatasEhPKhh");
void h_Raise_GM12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN15CanBus_Raise_GM12recvCanDatasEhPKhh");
    handle("N15CanBus_Raise_GM12recv", self, id, data, len, real);
}

void h_ise_Jeep12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN17CanBus_Raise_Jeep12recvCanDatasEhPKhh");
void h_ise_Jeep12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN17CanBus_Raise_Jeep12recvCanDatasEhPKhh");
    handle("N17CanBus_Raise_Jeep12re", self, id, data, len, real);
}

void h_e_Toyota12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
    __asm__("_ZN19CanBus_Raise_Toyota12recvCanDatasEhPKhh");
void h_e_Toyota12recvCanDatasEhPKhh(void *self, unsigned char id, const unsigned char *data, unsigned char len)
{
    static recv_t real = 0;
    if (!real) real = (recv_t)dlsym(RTLD_NEXT, "_ZN19CanBus_Raise_Toyota12recvCanDatasEhPKhh");
    handle("N19CanBus_Raise_Toyota12", self, id, data, len, real);
}

/* ================= 串口层：直接抓 /dev/ttyHS0 的读写 ================= */
static int g_tty_fd = -1;
static int g_inlog = 0;

static int (*r_open)(const char *, int, ...) = 0;
static ssize_t (*r_read)(int, void *, size_t) = 0;
static ssize_t (*r_write)(int, const void *, size_t) = 0;
static int (*r_close)(int) = 0;

static void tty_log(const char *tag, const unsigned char *b, int n)
{
    char line[512];
    int o = 0, i;
    if (g_inlog) return;
    g_inlog = 1;
    {
        double up = 0.0;
        int f = r_open("/proc/uptime", O_RDONLY);
        if (f >= 0) {
            char b[32];
            int rr = r_read(f, b, sizeof(b) - 1);
            r_close(f);
            if (rr > 0) { b[rr] = 0; up = atof(b); }
        }
        o += snprintf(line + o, sizeof(line) - o, "up=%.0f %s n=%d ", up, tag, n);
    }
    for (i = 0; i < n && i < 48 && o < (int)sizeof(line) - 4; i++)
        o += snprintf(line + o, sizeof(line) - o, "%02X ", b[i]);
    line[o++] = '\n';
    int fd = r_open("/tmp/canlog.txt", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { r_write(fd, line, o); r_close(fd); }
    g_inlog = 0;
}

int open(const char *path, int flags, ...)
{
    mode_t mode = 0;
    va_list ap;
    if (!r_open) r_open = dlsym(RTLD_NEXT, "open");
    if (flags & O_CREAT) { va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }
    int fd = r_open(path, flags, mode);
    if (fd >= 0 && path && strstr(path, "ttyHS0")) g_tty_fd = fd;
    return fd;
}

ssize_t read(int fd, void *buf, size_t n)
{
    if (!r_read) r_read = dlsym(RTLD_NEXT, "read");
    ssize_t r = r_read(fd, buf, n);
    if (fd == g_tty_fd && r > 0) tty_log("RX", (const unsigned char *)buf, (int)r);
    return r;
}

ssize_t write(int fd, const void *buf, size_t n)
{
    if (!r_write) r_write = dlsym(RTLD_NEXT, "write");
    if (fd == g_tty_fd && n > 0) tty_log("TX", (const unsigned char *)buf, (int)n);
    return r_write(fd, buf, n);
}

int close(int fd)
{
    if (!r_close) r_close = dlsym(RTLD_NEXT, "close");
    if (fd == g_tty_fd) g_tty_fd = -1;
    return r_close(fd);
}

/* ================= 语义标注：记录应用侧的关键更新 ================= */
static void slog(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    int n, fd;
    if (g_inlog) return;
    g_inlog = 1;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf) - 2, fmt, ap);
    va_end(ap);
    if (n < 0) { g_inlog = 0; return; }
    if (n > (int)sizeof(buf) - 2) n = sizeof(buf) - 2;
    buf[n++] = '\n';
    fd = r_open("/tmp/canlog.txt", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { r_write(fd, buf, n); r_close(fd); }
    g_inlog = 0;
}

/* QByteArray 读取：d->size 在 +8，数据在 +12 */
static int qba_read(void *qba, unsigned char *out, int maxn)
{
    unsigned char *p = (unsigned char *)qba;
    void *d;
    int size, i;
    if (!p) return 0;
    d = *(void **)p;
    if (!d) return 0;
    size = *(int *)((char *)d + 8);
    if (size <= 0) return 0;
    if (size > maxn) size = maxn;
    for (i = 0; i < size; i++) out[i] = *((unsigned char *)d + 12 + i);
    return size;
}

/* 空调 setter */
void ac_set_enable(void *self, int v) __asm__("_ZN15AirConditionDlg11setACEnableEb");
void ac_set_enable(void *self, int v)
{
    static void (*real)(void *, int) = 0;
    if (!real) real = dlsym(RTLD_NEXT, "_ZN15AirConditionDlg11setACEnableEb");
    slog("UI  ACEnable=%d", v & 0xff);
    if (real) real(self, v);
}

void ac_set_volume(void *self, unsigned char v) __asm__("_ZN15AirConditionDlg12setAirVolumeEh");
void ac_set_volume(void *self, unsigned char v)
{
    static void (*real)(void *, unsigned char) = 0;
    if (!real) real = dlsym(RTLD_NEXT, "_ZN15AirConditionDlg12setAirVolumeEh");
    slog("UI  AirVolume=%u", v);
    if (real) real(self, v);
}

void ac_set_wind(void *self, unsigned char v) __asm__("_ZN15AirConditionDlg13setWindDirectEh");
void ac_set_wind(void *self, unsigned char v)
{
    static void (*real)(void *, unsigned char) = 0;
    if (!real) real = dlsym(RTLD_NEXT, "_ZN15AirConditionDlg13setWindDirectEh");
    slog("UI  WindDirect=%u", v);
    if (real) real(self, v);
}

void ac_set_temp(void *self, float a, float b) __asm__("_ZN15AirConditionDlg14setTemperatureEff");
void ac_set_temp(void *self, float a, float b)
{
    static void (*real)(void *, float, float) = 0;
    if (!real) real = dlsym(RTLD_NEXT, "_ZN15AirConditionDlg14setTemperatureEff");
    slog("UI  Temperature=%.1f/%.1f", a, b);
    if (real) real(self, a, b);
}

/* MCU 协议入口 */
void honda_recv_mcu(void *self, void *qba) __asm__("_ZN18CanBus_Raise_Honda17onRecvMcuProtocolERK10QByteArray");
void honda_recv_mcu(void *self, void *qba)
{
    static void (*real)(void *, void *) = 0;
    unsigned char b[64];
    int n, i, o = 0;
    char line[220];
    if (!real) real = dlsym(RTLD_NEXT, "_ZN18CanBus_Raise_Honda17onRecvMcuProtocolERK10QByteArray");
    n = qba_read(qba, b, sizeof(b));
    if (n > 0) {
        o += snprintf(line + o, sizeof(line) - o, "MCU n=%d ", n);
        for (i = 0; i < n && o < (int)sizeof(line) - 4; i++)
            o += snprintf(line + o, sizeof(line) - o, "%02X ", b[i]);
        line[o] = 0;
        slog("%s", line);
    }
    if (real) real(self, qba);
}

/* DaoJun_Honda 与基类入口（覆盖所有车型适配器） */
void daojun_recv_mcu(void *self, void *qba) __asm__("_ZN19CanBus_DaoJun_Honda17onRecvMcuProtocolERK10QByteArray");
void daojun_recv_mcu(void *self, void *qba)
{
    static void (*real)(void *, void *) = 0;
    unsigned char b[64];
    int n, i, o = 0;
    char line[200];
    if (!real) real = dlsym(RTLD_NEXT, "_ZN19CanBus_DaoJun_Honda17onRecvMcuProtocolERK10QByteArray");
    n = qba_read(qba, b, sizeof(b));
    if (n > 0) {
        o += snprintf(line + o, sizeof(line) - o, "MCU[DJ] n=%d ", n);
        for (i = 0; i < n && o < (int)sizeof(line) - 4; i++)
            o += snprintf(line + o, sizeof(line) - o, "%02X ", b[i]);
        line[o] = 0;
        slog("%s", line);
    }
    if (real) real(self, qba);
}

void base_recv_mcu(void *self, void *qba) __asm__("_ZN13CanBusAdapter23onParentRecvMcuProtocolERK10QByteArray");
void base_recv_mcu(void *self, void *qba)
{
    static void (*real)(void *, void *) = 0;
    unsigned char b[64];
    int n, i, o = 0;
    char line[200];
    if (!real) real = dlsym(RTLD_NEXT, "_ZN13CanBusAdapter23onParentRecvMcuProtocolERK10QByteArray");
    n = qba_read(qba, b, sizeof(b));
    if (n > 0) {
        o += snprintf(line + o, sizeof(line) - o, "MCU[BASE] n=%d ", n);
        for (i = 0; i < n && o < (int)sizeof(line) - 4; i++)
            o += snprintf(line + o, sizeof(line) - o, "%02X ", b[i]);
        line[o] = 0;
        slog("%s", line);
    }
    if (real) real(self, qba);
}

/* McuCenter 基类入口（所有 MCU 适配器共用） */
void mcu_base_recv(void *self, void *qba) __asm__("_ZN10MCUAdapter23onParentRecvMcuProtocolERK10QByteArray");
void mcu_base_recv(void *self, void *qba)
{
    static void (*real)(void *, void *) = 0;
    unsigned char b[64];
    int n, i, o = 0;
    char line[200];
    if (!real) real = dlsym(RTLD_NEXT, "_ZN10MCUAdapter23onParentRecvMcuProtocolERK10QByteArray");
    n = qba_read(qba, b, sizeof(b));
    if (n > 0) {
        o += snprintf(line + o, sizeof(line) - o, "MCU[N] n=%d ", n);
        for (i = 0; i < n && o < (int)sizeof(line) - 4; i++)
            o += snprintf(line + o, sizeof(line) - o, "%02X ", b[i]);
        line[o] = 0;
        slog("%s", line);
    }
    if (real) real(self, qba);
}
