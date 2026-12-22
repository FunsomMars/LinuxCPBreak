/*
 * radaroff.c —— 关闭雷达弹窗显示
 *
 * 只拦一个函数：RadarDialog::checkAutoVisible()
 *   它决定"雷达卡片是否自动显示"，恒返回 0 = 永不自动显示。
 * 不碰任何系统调用、不写日志，开销为零。
 *
 * 注意：只关闭"显示"，雷达数据本身仍通过 16/10 帧到达应用。
 */
#define _GNU_SOURCE
#include <dlfcn.h>

int radar_check_auto(void *self) __asm__("_ZN11RadarDialog16checkAutoVisibleEv");
int radar_check_auto(void *self)
{
    (void)self;
    return 0;      /* 恒隐藏 */
}
