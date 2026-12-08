#!/usr/bin/env python3
"""把盒子 framebuffer 的裸数据转成 PNG。

用法:
  fb2png.py <raw文件> <输出png> [--dev fb0|fb4]

fb0: 1920x720  32bpp (内存顺序 B,G,R,A)
fb4: 1920x1440 双缓冲，取第一帧 1920x720
"""
import sys, os
import numpy as np
from PIL import Image

W, H = 1920, 720

def main():
    src = sys.argv[1]; dst = sys.argv[2]
    dev = "fb0"
    if "--dev" in sys.argv:
        dev = sys.argv[sys.argv.index("--dev") + 1]
    data = open(src, "rb").read()
    need = W * H * 4
    if len(data) < need:
        raise SystemExit(f"数据不足: {len(data)} < {need}")
    a = np.frombuffer(data[:need], np.uint8).reshape(H, W, 4)
    rgb = a[..., [2, 1, 0]]           # B,G,R -> R,G,B
    Image.fromarray(rgb, "RGB").save(dst)
    print(f"{dev}: {W}x{H} -> {dst}")

if __name__ == "__main__":
    main()
