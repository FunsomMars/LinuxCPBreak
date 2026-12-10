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



/* ---------- readdir：记录枚举到的文件名（判断扫描器到底看到了什么） ---------- */
#define MAXDIRS 64
static struct { DIR *d; char path[192]; } g_dirs[MAXDIRS];

static void dir_track(DIR *d, const char *path)
{
    int i;
    if (!d) return;
    for (i = 0; i < MAXDIRS; i++) {
        if (!g_dirs[i].d) {
            g_dirs[i].d = d;
            strncpy(g_dirs[i].path, path, sizeof(g_dirs[i].path) - 1);
            g_dirs[i].path[sizeof(g_dirs[i].path) - 1] = 0;
            return;
        }
    }
}

static const char *dir_path(DIR *d)
{
    int i;
    for (i = 0; i < MAXDIRS; i++)
        if (g_dirs[i].d == d) return g_dirs[i].path;
    return "?";
}

static void dir_untrack(DIR *d)
{
    int i;
    for (i = 0; i < MAXDIRS; i++)
        if (g_dirs[i].d == d) { g_dirs[i].d = 0; g_dirs[i].path[0] = 0; return; }
}

struct dirent *readdir(DIR *d)
{
    static struct dirent *(*real_readdir)(DIR *) = 0;
    struct dirent *e;
    if (!real_readdir) real_readdir = dlsym(RTLD_NEXT, "readdir");
    e = real_readdir(d);
    if (e && strstr(dir_path(d), "/media") != 0) {
        if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0)
            logf_("readdir(%s) -> %s", dir_path(d), e->d_name);
    }
    return e;
}

int closedir(DIR *d)
{
    static int (*real_closedir)(DIR *) = 0;
    if (!real_closedir) real_closedir = dlsym(RTLD_NEXT, "closedir");
    dir_untrack(d);
    return real_closedir(d);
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
    DIR *d;
    if (!real_opendir) real_opendir = dlsym(RTLD_NEXT, "opendir");
    if (interesting(name)) logf_("opendir(%s)", name);
    d = real_opendir(name);
    if (d && interesting(name)) dir_track(d, name);
    return d;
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

/* ---------- 64 位变体（Qt4 32 位通常用 _FILE_OFFSET_BITS=64） ---------- */
struct dirent64 *readdir64(DIR *d)
{
    static struct dirent64 *(*real_readdir64)(DIR *) = 0;
    struct dirent64 *e;
    if (!real_readdir64) real_readdir64 = dlsym(RTLD_NEXT, "readdir64");
    if (!real_readdir64) return 0;
    e = real_readdir64(d);
    if (e && strstr(dir_path(d), "/media") != 0) {
        if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0)
            logf_("readdir64(%s) -> %s", dir_path(d), e->d_name);
    }
    return e;
}

int stat64(const char *path, struct stat64 *st)
{
    static int (*real_stat64)(const char *, struct stat64 *) = 0;
    if (!real_stat64) real_stat64 = dlsym(RTLD_NEXT, "stat64");
    if (interesting(path)) logf_("stat64(%s)", path);
    return real_stat64(path, st);
}

int open64(const char *path, int flags, ...)
{
    static int (*real_open64)(const char *, int, ...) = 0;
    va_list ap;
    mode_t mode = 0;
    if (!real_open64) real_open64 = dlsym(RTLD_NEXT, "open64");
    if (flags & O_CREAT) { va_start(ap, flags); mode = (mode_t)va_arg(ap, int); va_end(ap); }
    if (interesting(path)) logf_("open64(%s, 0x%x)", path, flags);
    return real_open64(path, flags, mode);
}

/* ---------- 线程安全变体：Qt4 实际使用的 readdir_r / readdir64_r ---------- */
int readdir_r(DIR *d, struct dirent *entry, struct dirent **result)
{
    static int (*real_r)(DIR *, struct dirent *, struct dirent **) = 0;
    int rc;
    if (!real_r) real_r = dlsym(RTLD_NEXT, "readdir_r");
    if (!real_r) return 0;
    rc = real_r(d, entry, result);
    if (rc == 0 && result && *result && strstr(dir_path(d), "/media") != 0) {
        const char *n = (*result)->d_name;
        if (strcmp(n, ".") != 0 && strcmp(n, "..") != 0)
            logf_("readdir_r(%s) -> %s", dir_path(d), n);
    }
    return rc;
}

int readdir64_r(DIR *d, struct dirent64 *entry, struct dirent64 **result)
{
    static int (*real_r64)(DIR *, struct dirent64 *, struct dirent64 **) = 0;
    int rc;
    if (!real_r64) real_r64 = dlsym(RTLD_NEXT, "readdir64_r");
    if (!real_r64) return 0;
    rc = real_r64(d, entry, result);
    if (rc == 0 && result && *result && strstr(dir_path(d), "/media") != 0) {
        const char *n = (*result)->d_name;
        if (strcmp(n, ".") != 0 && strcmp(n, "..") != 0)
            logf_("readdir64_r(%s) -> %s", dir_path(d), n);
    }
    return rc;
}

/* ---------- Qt4 QString 读取（d->size 在 +8，UTF-16 数据在 +12） ---------- */
static void read_qstring(void *qobj, char *out, int outlen)
{
    unsigned char *p = (unsigned char *)qobj;
    void *d;
    int size, i, o = 0;
    const unsigned short *txt;

    if (!p) { out[0] = 0; return; }
    d = *(void **)p;
    if (!d) { out[0] = 0; return; }
    size = *(int *)((char *)d + 8);
    txt = (const unsigned short *)((char *)d + 12);
    if (size < 0 || size > 400) size = (size < 0) ? 0 : 400;
    for (i = 0; i < size && o < outlen - 1; i++) {
        unsigned short c = txt[i];
        out[o++] = (c < 128) ? (char)c : '?';
    }
    out[o] = 0;
}

/* QRegExp::QRegExp(QString const&, Qt::CaseSensitivity, PatternSyntax) */
void qregexp_ctor(void *self, void *pattern, int cs, int syntax)
    __asm__("_ZN7QRegExpC1ERK7QStringN2Qt15CaseSensitivityENS_13PatternSyntaxE");
void qregexp_ctor(void *self, void *pattern, int cs, int syntax)
{
    static void (*real)(void *, void *, int, int) = 0;
    char s[420];
    if (!real)
        real = (void (*)(void *, void *, int, int))
            dlsym(RTLD_NEXT, "_ZN7QRegExpC1ERK7QStringN2Qt15CaseSensitivityENS_13PatternSyntaxE");
    read_qstring(pattern, s, sizeof(s));
    {
        /* 同时输出 QStringData 的原始十六进制，便于离线准确解码 */
        unsigned char *pp = (unsigned char *)pattern;
        void *dd = pp ? *(void **)pp : 0;
        char hx[200];
        int i, o = 0;
        if (dd) {
            unsigned char *b = (unsigned char *)dd;
            for (i = 0; i < 32 && o < (int)sizeof(hx) - 3; i++) {
                hx[o++] = "0123456789abcdef"[b[i] >> 4];
                hx[o++] = "0123456789abcdef"[b[i] & 15];
            }
        }
        hx[o] = 0;
        logf_("QRegExp ctor: pattern=[%s] cs=%d syntax=%d hex=%s", s, cs, syntax, hx);
    }
    if (real) real(self, pattern, cs, syntax);
}

/* QRegExp::indexIn(QString const&, int, CaretMode) const */
int qregexp_indexin(void *self, void *str, int offset, int cm)
    __asm__("_ZNK7QRegExp7indexInERK7QStringiNS_9CaretModeE");
int qregexp_indexin(void *self, void *str, int offset, int cm)
{
    static int (*real)(void *, void *, int, int) = 0;
    char s[420];
    int r;
    if (!real)
        real = (int (*)(void *, void *, int, int))
            dlsym(RTLD_NEXT, "_ZNK7QRegExp7indexInERK7QStringiNS_9CaretModeE");
    if (!real) return -1;
    r = real(self, str, offset, cm);
    read_qstring(str, s, sizeof(s));
    logf_("indexIn: input=[%s] -> %d", s, r);
    return r;
}
