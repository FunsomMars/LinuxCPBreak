#!/usr/bin/env python3
"""
gen_card_art.py — 生成与 C212 皮肤同风格的"图片"卡片背景图

背景
  启动器卡片图(_di_n/_di_h)是"整张卡片背景 + 白色线框图标"合成在一起的。
  资源包(Launcher-Box-C212-*.rcc)里没有"图片"卡片，需要自己造一张。

关键做法（保证风格完全一致）
  1. C212 里 12 张卡片的背景其实是**同一张图**，只有中间图标不同
     （实测：图标包围盒之外像素最大差异 ≤1）
  2. 对 12 张图逐像素**取最小值** → 图标(亮)被其他卡的背景替换 → 还原出精确背景
     （实测 0 个残留洞）
  3. 在还原出的背景上画白色线框"相框+山+太阳"图标（4x 超采样后降采样）
  4. n 态用还原背景；h 态(hover)用 h 组还原出的红色高亮背景

前置
  需要一个解包好的 rootfs（来自 rootfs.img），里面含
  msnprofile/resources/Launcher-Box-C212-1024x600.rcc

用法
  python3 gen_card_art.py --rcc <C212.rcc 路径> --out <输出目录>
  产出 phote_di_n.png / phote_di_h.png (220x338 RGBA)

依赖：numpy、Pillow；同目录的 rcc_inject.py 用于读取 rcc
"""
import argparse
import io
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rcc_inject import parse, read_blob, find_node  # noqa: E402

W, H = 220, 338
SS = 4                      # 超采样倍数
GLYPH = (222, 230, 234, 255)


def reconstruct_background(info, suffix):
    """suffix = 'n' 或 'h'；对同组所有卡片逐像素取最小值，还原出纯背景"""
    cards = [v for v in info["names"].values() if v.endswith(f"_{suffix}.png")]
    if not cards:
        raise SystemExit(f"资源包里没有 _{suffix}.png 卡片")
    stack = []
    for nm in cards:
        i = find_node(info, "launcher/" + nm)
        if i is None:
            continue
        arr = np.array(Image.open(io.BytesIO(read_blob(info, info["nodes"][i][3])))
                       .convert("RGBA")).astype(np.int16)
        stack.append(arr)
    s = np.stack(stack)
    bg = np.min(s[..., :3], axis=0)
    alpha = np.max(s[..., 3], axis=0)
    holes = (bg.mean(axis=2) > 120) & (alpha > 128)
    if holes.sum():
        blurred = np.array(Image.fromarray(np.clip(bg, 0, 255).astype(np.uint8))
                           .filter(__import__("PIL.ImageFilter", fromlist=["ImageFilter"])
                                   .GaussianBlur(4))).astype(np.int16)
        bg[holes] = blurred[holes]
    print(f"  [{suffix}] 用 {len(stack)} 张卡片合成背景，残留洞={int(holes.sum())}")
    return bg, alpha


def draw_art(bg, alpha, hover):
    bgi = Image.fromarray(np.clip(bg, 0, 255).astype(np.uint8)).resize((W * SS, H * SS), Image.LANCZOS)
    mask = Image.fromarray(alpha.astype(np.uint8)).resize((W * SS, H * SS), Image.LANCZOS)

    layer = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)

    stroke = 9 * SS
    bx0, by0 = 62 * SS, 118 * SS
    bx1, by1 = 158 * SS, 214 * SS
    d.rounded_rectangle([bx0, by0, bx1, by1], radius=8 * SS, outline=GLYPH, width=stroke)

    sr = 11 * SS
    scx, scy = bx0 + 26 * SS, by0 + 24 * SS
    d.ellipse([scx - sr, scy - sr, scx + sr, scy + sr], fill=GLYPH)

    inner = Image.new("L", (W * SS, H * SS), 0)
    ImageDraw.Draw(inner).rounded_rectangle(
        [bx0 + stroke // 2, by0 + stroke // 2, bx1 - stroke // 2, by1 - stroke // 2],
        radius=6 * SS, fill=255)

    mts = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    dm = ImageDraw.Draw(mts)
    dm.polygon([(bx0 + 2 * SS, by1 - 2 * SS), (bx0 + 46 * SS, by1 - 56 * SS),
                (bx0 + 70 * SS, by1 - 2 * SS)], fill=GLYPH)
    dm.polygon([(bx0 + 44 * SS, by1 - 2 * SS), (bx0 + 70 * SS, by1 - 40 * SS),
                (bx1 - 2 * SS, by1 - 2 * SS)], fill=GLYPH)
    mts.putalpha(Image.composite(mts.getchannel("A"), Image.new("L", (W * SS, H * SS), 0), inner))
    layer.alpha_composite(mts)

    out = bgi.convert("RGBA")
    out.alpha_composite(layer)
    out.putalpha(mask)

    if hover:  # hover 态整体提亮
        a = np.array(out).astype(np.float32)
        a[..., :3] = np.clip(a[..., :3] * 1.45 + 8, 0, 255)
        out = Image.fromarray(a.astype(np.uint8), "RGBA")

    return out.resize((W, H), Image.LANCZOS)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rcc", required=True, help="原版 Launcher-Box-C212-1024x600.rcc")
    ap.add_argument("--out", default=None, help="输出目录")
    a = ap.parse_args()

    outdir = a.out or os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "crops", "cards", "gen")
    os.makedirs(outdir, exist_ok=True)

    info = parse(a.rcc)
    for suffix in ("n", "h"):
        bg, alpha = reconstruct_background(info, suffix)
        art = draw_art(bg, alpha, hover=(suffix == "h"))
        path = os.path.join(outdir, f"phote_di_{suffix}.png")
        art.save(path)
        print("  已生成", path, art.size)


if __name__ == "__main__":
    main()
