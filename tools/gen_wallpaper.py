#!/usr/bin/env python3
"""
gen_wallpaper.py — 生成 1920x720 蓝色星空科技感壁纸

设计目标：
  - 深蓝渐变 + 多色星云辉光 + 1500 颗分层亮度星点（少量带十字星芒）
  - 右下角行星地平线弧线，中下部极淡网格（科技感）
  - 四周暗角 + 上下轻微压暗 → 给 UI 卡片留出可读空间

依赖：numpy、Pillow
用法：
  python3 gen_wallpaper.py [输出目录]
  默认输出 <repo>/wallpaper/starfield-blue-1920x720.{jpg,png}
"""
import os
import sys
import numpy as np
from PIL import Image, ImageFilter

W, H = 1920, 720


def generate(seed: int = 20261207):
    rng = np.random.default_rng(seed)
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    xn, yn = xx / W, yy / H

    # ---- 1. 底色：深蓝垂直渐变 ----
    top = np.array([4, 8, 22], dtype=np.float32)
    mid = np.array([8, 18, 46], dtype=np.float32)
    bottom = np.array([3, 6, 16], dtype=np.float32)
    t = yn[..., None]
    img = np.where(t < 0.55,
                   top + (mid - top) * (t / 0.55),
                   mid + (bottom - mid) * ((t - 0.55) / 0.45))

    # ---- 2. 星云辉光 ----
    def glow(cx, cy, radius, color, strength, falloff=2.2):
        d = np.sqrt(((xn - cx) * (W / H)) ** 2 + (yn - cy) ** 2) / radius
        f = np.exp(-(d ** falloff) * 3.0) * strength
        return f[..., None] * np.array(color, dtype=np.float32)

    for args in [
        (0.22, 0.30, 0.55, (40, 110, 220), 0.55),
        (0.72, 0.22, 0.42, (90, 70, 220), 0.42),
        (0.52, 0.95, 0.60, (30, 160, 210), 0.38),
        (0.90, 0.75, 0.35, (60, 60, 180), 0.30),
        (0.06, 0.85, 0.30, (20, 120, 190), 0.25),
    ]:
        img += glow(*args)

    # ---- 3. 星点 ----
    star_layer = np.zeros((H, W), dtype=np.float32)
    n_stars = 1500
    xs = rng.integers(0, W, n_stars)
    ys = rng.integers(0, H, n_stars)
    mag = rng.power(2.6, n_stars)
    bright = (0.18 + mag * 0.95) * (1.25 - 0.6 * (ys / H))
    for x, y, b in zip(xs, ys, bright):
        star_layer[y, x] = max(star_layer[y, x], b)

    big_x = rng.integers(0, W, 26)
    big_y = rng.integers(0, H, 26)
    for x, y in zip(big_x, big_y):
        star_layer[y, x] = 1.0
        for dx in range(-1, 2):
            for dy in range(-1, 2):
                if 0 <= x + dx < W and 0 <= y + dy < H:
                    star_layer[y + dy, x + dx] = max(star_layer[y + dy, x + dx], 0.75)
        for k in range(2, 9):
            a = 0.55 * (1 - k / 10.0)
            for dx, dy in ((k, 0), (-k, 0), (0, k), (0, -k)):
                if 0 <= x + dx < W and 0 <= y + dy < H:
                    star_layer[y + dy, x + dx] = max(star_layer[y + dy, x + dx], a)

    star_rgb = np.zeros((H, W, 3), dtype=np.float32)
    star_rgb[..., 0] = star_layer * 235
    star_rgb[..., 1] = star_layer * 245
    star_rgb[..., 2] = star_layer * 255

    halo = np.asarray(
        Image.fromarray((star_layer * 255).astype(np.uint8))
        .filter(ImageFilter.GaussianBlur(2.6)), dtype=np.float32) / 255.0
    img += halo[..., None] * np.array([70, 110, 200], dtype=np.float32)
    img += star_rgb

    # ---- 4. 科技感元素 ----
    grid = np.zeros((H, W), dtype=np.float32)
    step = 96
    grid[(yy.astype(int) % step) == 0] += 0.030
    grid[(xx.astype(int) % step) == 0] += 0.030
    grid *= (yn ** 1.6)
    img += grid[..., None] * np.array([60, 130, 210], dtype=np.float32)

    cx, cy, R = 0.98 * W, 1.55 * H, 1.05 * H
    dist = np.abs(np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) - R)
    img += np.exp(-(dist / 2.2) ** 2)[..., None] * np.array([40, 150, 235], dtype=np.float32) * 0.55
    img += np.exp(-(dist / 26.0) ** 2)[..., None] * np.array([30, 120, 220], dtype=np.float32) * 0.16

    # ---- 5. 暗角 ----
    vig = 1.0 - 0.42 * (((xn - 0.5) * 1.35) ** 2 + ((yn - 0.5) * 1.05) ** 2)
    img *= np.clip(vig, 0.45, 1.0)[..., None]
    img *= (0.86 + 0.14 * np.clip(np.sin(np.pi * yn), 0, 1))[..., None]
    img = np.clip(img, 0, 255)

    return Image.fromarray(img.astype(np.uint8), "RGB").filter(ImageFilter.GaussianBlur(0.6))


def main():
    outdir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "wallpaper")
    os.makedirs(outdir, exist_ok=True)
    im = generate()
    jpg = os.path.join(outdir, "starfield-blue-1920x720.jpg")
    png = os.path.join(outdir, "starfield-blue-1920x720.png")
    im.save(jpg, quality=94, subsampling=0, optimize=True)
    im.save(png, optimize=True)
    print("已生成:", jpg)
    print("已生成:", png, im.size)


if __name__ == "__main__":
    main()
