/*
 * fbsnap.c — 把 framebuffer 抓成 PNG（在设备上直接压缩，避免慢速 tftp 传裸数据）
 *
 * 编译（静态，避免目标机库版本不匹配）:
 *   armhf: gcc -static -O2 -o fbsnap fbsnap.c -lpng -lz -lm
 *
 * 用法:
 *   fbsnap <fb设备> <输出png> [宽度] [高度] [起始字节偏移]
 *   例: fbsnap /dev/fb4 /tmp/shot.png 1920 720 0        # 第一帧
 *       fbsnap /dev/fb4 /tmp/shot.png 1920 720 5529600  # 第二帧（双缓冲）
 *
 * 说明:
 *   - 自动读取 fb 的 stride/bpp；若与参数不符会打印提示
 *   - 像素假定为 32bpp，内存字节序 B,G,R,A（与 ARGB8888 小端一致）
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>
#include <png.h>

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr,
            "用法: %s <fb设备> <输出png> [宽度] [高度] [起始字节偏移]\n", argv[0]);
        return 1;
    }
    const char *dev = argv[1];
    const char *out = argv[2];
    int want_w = (argc > 3) ? atoi(argv[3]) : 0;
    int want_h = (argc > 4) ? atoi(argv[4]) : 0;
    long off   = (argc > 5) ? atol(argv[5]) : 0;

    int fd = open(dev, O_RDONLY);
    if (fd < 0) { perror("open fb"); return 1; }

    struct fb_var_screeninfo vi;
    struct fb_fix_screeninfo fi;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vi) < 0) { perror("FBIOGET_VSCREENINFO"); return 1; }
    if (ioctl(fd, FBIOGET_FSCREENINFO, &fi) < 0) { perror("FBIOGET_FSCREENINFO"); return 1; }

    int stride = (int)fi.line_length;
    int bpp    = vi.bits_per_pixel / 8;
    int W = want_w ? want_w : (int)vi.xres;
    int H = want_h ? want_h : (int)vi.yres;

    fprintf(stderr,
        "fb=%s xres=%u yres=%u virtual=%ux%u stride=%d bpp=%d smem_len=%u\n",
        dev, vi.xres, vi.yres, vi.xres_virtual, vi.yres_virtual, stride, bpp, fi.smem_len);
    fprintf(stderr, "抓取 %dx%d @off=%ld\n", W, H, off);

    if (bpp != 4) { fprintf(stderr, "只支持 32bpp\n"); return 1; }

    size_t need = off + (size_t)stride * H;
    if (need > fi.smem_len) {
        fprintf(stderr, "请求范围 %zu 超出 smem_len %u\n", need, fi.smem_len);
        return 1;
    }

    unsigned char *mem = mmap(NULL, fi.smem_len, PROT_READ, MAP_SHARED, fd, 0);
    if (mem == MAP_FAILED) { perror("mmap"); return 1; }

    unsigned char *rgb = malloc((size_t)W * H * 3);
    if (!rgb) { fprintf(stderr, "OOM\n"); return 1; }

    unsigned char *src = mem + off;
    for (int y = 0; y < H; y++) {
        unsigned char *row = src + (size_t)y * stride;
        unsigned char *dst = rgb + (size_t)y * W * 3;
        for (int x = 0; x < W; x++) {
            dst[x*3 + 0] = row[x*4 + 2];   /* R */
            dst[x*3 + 1] = row[x*4 + 1];   /* G */
            dst[x*3 + 2] = row[x*4 + 0];   /* B */
        }
    }

    FILE *fp = fopen(out, "wb");
    if (!fp) { perror("fopen out"); return 1; }

    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png_create_info_struct(png);
    if (!png || !info) { fprintf(stderr, "png init failed\n"); return 1; }
    if (setjmp(png_jmpbuf(png))) { fprintf(stderr, "png write failed\n"); return 1; }

    png_init_io(png, fp);
    png_set_IHDR(png, info, W, H, 8, PNG_COLOR_TYPE_RGB,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);
    for (int y = 0; y < H; y++)
        png_write_row(png, rgb + (size_t)y * W * 3);
    png_write_end(png, NULL);
    fclose(fp);

    munmap(mem, fi.smem_len);
    close(fd);
    fprintf(stderr, "已写出 %s\n", out);
    return 0;
}
