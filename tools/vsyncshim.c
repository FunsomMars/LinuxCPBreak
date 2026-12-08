/*
 * vsyncshim.c — 消除 CarPlay 撕裂
 *
 * 原理：libScreenStream.so 通过 arkapi_show_fb(fd, addr) 切换图层地址（翻页），
 *       但没有先等垂直同步，导致翻页发生在扫描过程中 → 撕裂。
 *       ARK 自带 arkapi_wait_for_vsync(fd) = ioctl(fd, FBIO_WAITFORVSYNC, 0)，
 *       这里在每次 show_fb 之前补一次等待。
 *
 * 部署：LD_PRELOAD=/data/vsyncshim.so （在 /etc/profile 里、MsnCoreApp 启动前导出）
 * 回滚：删掉那行 export，重启
 *
 * 编译：arm-linux-gnueabihf-gcc -shared -fPIC -O2 -o vsyncshim.so vsyncshim.c -ldl
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <linux/fb.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

typedef int (*show_fb_t)(int fd, int addr);

int arkapi_show_fb(int fd, int addr) {
    static show_fb_t real = 0;

    if (!real) {
        real = (show_fb_t)dlsym(RTLD_NEXT, "arkapi_show_fb");
        /* 打印一次，确认垫片生效（写入 /tmp 便于事后核对） */
        FILE *f = fopen("/tmp/vsyncshim.log", "a");
        if (f) {
            fprintf(f, "vsyncshim loaded, real=%p\n", (void *)real);
            fclose(f);
        }
    }

    /* 翻转前等一次垂直同步 */
    if (fd >= 0) {
        int zero = 0;
        ioctl(fd, FBIO_WAITFORVSYNC, &zero);
    }

    return real ? real(fd, addr) : -1;
}
