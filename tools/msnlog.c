/*
 * msnlog.c —— 只读诊断垫片：记录 MsnCoreApp 对 /media、/data 的访问
 *
 * 目的：查明"图片应用列不出 U 盘文件"的原因 —— 扫描器到底打开哪个目录、
 *       是否真的读到了文件。
 *
 * 用法：通过 /usr/bin/MsnCoreApp 包装脚本注入，只作用于该进程。
 *       LD_PRELOAD 不写进 /etc/profile（避免全局注入导致整机起不来）。
 *
 * 只记录，不改变任何行为：所有调用都原样转发给真实实现。
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>

static int  g_busy = 0;          /* 防止日志写入自身触发递归 */
static long g_lines = 0;

static void logf_(const char *fmt, ...)
{
    if (g_busy) return;
    if (g_lines > 4000) return;   /* 上限，避免写爆 /tmp */
    g_busy = 1;

    static int (*real_open)(const char *, int, ...) = 0;
    if (!real_open) real_open = dlsym(RTLD_NEXT, "open");

    char buf[512], out[640];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    int n = snprintf(out, sizeof(out), "%ld %s\n", g_lines, buf);
    int fd = real_open("/tmp/msnlog.txt", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        write(fd, out, n);
        close(fd);
        g_lines++;
    }
    g_busy = 0;
}

/* 只关心媒体/数据相关路径，避免刷屏 */
static int interesting(const char *p)
{
    if (!p) return 0;
    return (strstr(p, "/media") != 0) ||
           (strstr(p, "/udisk") != 0) ||
           (strstr(p, "/msncfg") != 0);
}

int open(const char *path, int flags, ...)
{
    static int (*real_open)(const char *, int, ...) = 0;
    va_list ap;
    mode_t mode = 0;

    if (!real_open) real_open = dlsym(RTLD_NEXT, "open");
    if (flags & O_CREAT) {
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    if (interesting(path))
        logf_("open(%s, 0x%x)", path, flags);
    return real_open(path, flags, mode);
}

DIR *opendir(const char *name)
{
    static DIR *(*real_opendir)(const char *) = 0;
    if (!real_opendir) real_opendir = dlsym(RTLD_NEXT, "opendir");
    if (interesting(name)) logf_("opendir(%s)", name);
    return real_opendir(name);
}

int access(const char *path, int mode)
{
    static int (*real_access)(const char *, int) = 0;
    if (!real_access) real_access = dlsym(RTLD_NEXT, "access");
    if (interesting(path)) logf_("access(%s, %d)", path, mode);
    return real_access(path, mode);
}

int stat(const char *path, struct stat *st)
{
    static int (*real_stat)(const char *, struct stat *) = 0;
    if (!real_stat) real_stat = dlsym(RTLD_NEXT, "stat");
    if (interesting(path)) logf_("stat(%s)", path);
    return real_stat(path, st);
}

int lstat(const char *path, struct stat *st)
{
    static int (*real_lstat)(const char *, struct stat *) = 0;
    if (!real_lstat) real_lstat = dlsym(RTLD_NEXT, "lstat");
    if (interesting(path)) logf_("lstat(%s)", path);
    return real_lstat(path, st);
}
