/*
 * mcuwatch.c —— 雷达关闭 + 全量协议/UI 记录（低开销）
 *
 * 1) RadarDialog::checkAutoVisible() 恒返回 0   -> 雷达卡片永不显示（已验证）
 * 2) 记录 MsnDecoder::onRecvMcuProtocol 的所有帧（含 16/10 雷达、16/20 温度等）
 * 3) 记录几个关键 UI setter 的调用：
 *      StatusBar::setTemperature(int)               车外温度
 *      RadarDialog::updateRadarDatas(unsigned char*) 雷达数据
 *      VehicleInfoWindow::onRecvProtocol(QByteArray) 油耗/行程
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>

static int  g_fd = -1;
static long g_lines = 0;

static void note(const char *fmt, ...)
{
    char b[400];
    va_list ap;
    int n;
    if (g_lines > 30000) return;
    if (g_fd < 0) g_fd = open("/tmp/watch.log", O_WRONLY|O_CREAT|O_APPEND, 0644);
    if (g_fd < 0) return;
    va_start(ap, fmt);
    n = vsnprintf(b, sizeof(b)-2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(b)-2) n = sizeof(b)-2;
    b[n++] = '\n';
    write(g_fd, b, n);
    g_lines++;
}

static int qba_read(void *qba, unsigned char *out, int maxn)
{
    unsigned char *p=(unsigned char*)qba; void *d; int sz,i;
    if (!p) return 0;
    d=*(void**)p; if (!d) return 0;
    sz=*(int*)((char*)d+8); if (sz<=0) return 0;
    if (sz>maxn) sz=maxn;
    for (i=0;i<sz;i++) out[i]=*((unsigned char*)d+16+i);
    return sz;
}

static void *real_of(const char *lib, const char *sym)
{
    void *p = dlsym(RTLD_NEXT, sym);
    if (!p) {
        void *h = dlopen(lib, RTLD_NOW|RTLD_NOLOAD);
        if (!h) { char path[128]; snprintf(path,sizeof(path),"/usr/lib/%s",lib); h=dlopen(path, RTLD_NOW|RTLD_GLOBAL); }
        if (h) p = dlsym(h, sym);
    }
    return p;
}

/* ---- 1) 雷达显示关闭 ---- */
int radar_check_auto(void *self) __asm__("_ZN11RadarDialog16checkAutoVisibleEv");
int radar_check_auto(void *self) { (void)self; return 0; }

/* ---- 2) MsnDecoder 全部帧 ---- */
#define SYM_DEC "_ZN21MCUAdapter_MsnDecoder17onRecvMcuProtocolERK10QByteArray"
void msndec(void *self, void *qba) __asm__(SYM_DEC);
void msndec(void *self, void *qba)
{
    static void (*real)(void*,void*)=0;
    unsigned char b[96]; char line[400]; int n,i,o=0;
    if (!real) real=(void(*)(void*,void*))real_of("libMcuCenter.so", SYM_DEC);
    n=qba_read(qba,b,sizeof(b));
    if (n>0) {
        o+=snprintf(line+o,sizeof(line)-o,"RX ");
        for (i=0;i<n&&o<(int)sizeof(line)-4;i++) o+=snprintf(line+o,sizeof(line)-o,"%02X ",b[i]);
        line[o]=0; note("%s", line);
    }
    if (real) real(self, qba);
}

/* ---- 3) 车外温度 ---- */
#define SYM_TEMP "_ZN9StatusBar14setTemperatureEi"
void sb_temp(void *self, int v) __asm__(SYM_TEMP);
void sb_temp(void *self, int v)
{
    static void (*real)(void*,int)=0;
    if (!real) real=(void(*)(void*,int))real_of("libMsnCommons.so", SYM_TEMP);
    note("UI StatusBar.setTemperature=%d", v);
    if (real) real(self, v);
}

/* ---- 4) 雷达数据 ---- */
#define SYM_RDATA "_ZN11RadarDialog16updateRadarDatasEPh"
void rd_data(void *self, unsigned char *p) __asm__(SYM_RDATA);
void rd_data(void *self, unsigned char *p)
{
    static void (*real)(void*,unsigned char*)=0;
    if (!real) real=(void(*)(void*,unsigned char*))real_of("libCarReversing.so", SYM_RDATA);
    if (p) note("UI RadarDatas=%02X %02X %02X %02X %02X %02X %02X %02X",
                p[0],p[1],p[2],p[3],p[4],p[5],p[6],p[7]);
    if (real) real(self, p);
}

/* ---- 5) 车辆信息（油耗/行程）协议 ---- */
#define SYM_VINFO "_ZN17VehicleInfoWindow14onRecvProtocolERK10QByteArray"
void vinfo(void *self, void *qba) __asm__(SYM_VINFO);
void vinfo(void *self, void *qba)
{
    static void (*real)(void*,void*)=0;
    unsigned char b[96]; char line[400]; int n,i,o=0;
    if (!real) real=(void(*)(void*,void*))real_of("libVehicleInfo.so", SYM_VINFO);
    n=qba_read(qba,b,sizeof(b));
    if (n>0) {
        o+=snprintf(line+o,sizeof(line)-o,"VINFO ");
        for (i=0;i<n&&o<(int)sizeof(line)-4;i++) o+=snprintf(line+o,sizeof(line)-o,"%02X ",b[i]);
        line[o]=0; note("%s", line);
    }
    if (real) real(self, qba);
}
