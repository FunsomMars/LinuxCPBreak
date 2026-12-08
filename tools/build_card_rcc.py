#!/usr/bin/env python3
"""
build_card_rcc.py — 构建带"卡片背景图"的启动器资源包

背景：启动器里"蓝牙"和"图片"两张卡片没有背景图。
资源包(Launcher-Box-C212-1024x600.rcc)里确实有 bt_di_n/h.png，
但我们注入的 phote_di_n/h.png 也没让图片卡片显示出来
→ 说明启动器用的资源名和文件名不一致，且无法从反汇编快速确认。

本工具用于两件事：
  1) 探针模式(--tint)：把多个候选资源名分别注入成【不同颜色】的图标，
     上机看一眼卡片图标的颜色，就知道启动器用的是哪个名字。
  2) 修复模式：确定了名字后，注入白色正式图标。

用法：
  # 探针（颜色编码）
  build_card_rcc.py --base <原版C212.rcc> --out probe.rcc \
      --photo-art <图片图标png> --bt-art-from base \
      --candidates-photo phote_di photo_di gallery_di image_di \
      --candidates-bt bt_di bluetooth_di blue_di btdi_di --tint

  # 正式修复（白色）
  build_card_rcc.py --base <原版C212.rcc> --out final.rcc \
      --photo-art <图片图标png> --only photo_di bluetooth_di

颜色表（探针）：按候选顺序 绿/红/黄/青/紫/橙
"""
import argparse, struct, sys
sys.path.insert(0, __import__("os").path.dirname(__file__))
from rcc_inject import parse, read_blob, find_node
from PIL import Image
import io

COLORS = [(0,255,0),(255,0,0),(255,255,0),(0,255,255),(255,0,255),(255,128,0)]

def qt_hash(s):
    h = 0
    for ch in s:
        h = ((h << 4) + ord(ch)) & 0xFFFFFFFF
        h ^= (h & 0xF0000000) >> 23
        h &= 0x0FFFFFFF
    return h

def tint_glyph(png_bytes, color):
    """把图标里的白色描边染成指定颜色（保留背景与 alpha）"""
    im = Image.open(io.BytesIO(png_bytes)).convert("RGBA")
    a = __import__("numpy").array(im).astype(float)
    rgb, al = a[..., :3], a[..., 3]
    lum = rgb.mean(axis=2)
    mask = (lum > 150) & (al > 128)
    for i in range(3):
        rgb[..., i] = __import__("numpy").where(mask, color[i] * (lum/255.0), rgb[..., i])
    a[..., :3] = rgb
    out = io.BytesIO(); Image.fromarray(a.astype("uint8"), "RGBA").save(out, "PNG")
    return out.getvalue()

def build(base_path, out_path, photo_art_path, bt_source, photo_cands, bt_cands, tint):
    src = parse(base_path)
    nodes = [list(n) for n in src["nodes"]]
    assert nodes[1][1] == 2, "第 2 个节点不是 launcher 目录"

    data = bytearray(src["data"])
    names = bytearray(src["raw"][src["name_off"]:src["tree_off"]])

    def art_bytes(name, color=None):
        """取某个已存在资源的图像字节；name 形如 'bt_di_n.png'"""
        i = find_node(src, "launcher/" + name)
        if i is None:
            raise SystemExit(f"基础包里没有 {name}")
        b = read_blob(src, src["nodes"][i][3])
        return tint_glyph(b, color) if color else b

    added = []
    if photo_cands:
        photo_n = open(photo_art_path, "rb").read()
        photo_h = open(photo_art_path.replace("_n.png", "_h.png"), "rb").read()
        for k, base_name in enumerate(photo_cands):
            color = COLORS[k % len(COLORS)] if tint else None
            for suffix, content in (("_n.png", photo_n), ("_h.png", photo_h)):
                nm = base_name + suffix
                if nm in src["names"].values():
                    continue
                c = tint_glyph(content, color) if tint else content
                added.append((nm, c))

    if bt_cands:
        for k, base_name in enumerate(bt_cands):
            color = COLORS[k % len(COLORS)] if tint else None
            for suffix in ("_n.png", "_h.png"):
                nm = base_name + suffix
                if nm in src["names"].values():
                    continue
                content = art_bytes("bt_di" + suffix, color)
                added.append((nm, content))

    # ---- 收集 launcher 的子节点，并记录各自的名字哈希 ----
    first_child = nodes[1][3]
    child_count = nodes[1][2]
    name_hash = {}
    i = src["name_off"]
    while i < src["tree_off"]:
        ln = struct.unpack(">H", src["raw"][i:i+2])[0]
        hh = struct.unpack(">I", src["raw"][i+2:i+6])[0]
        name_hash[i - src["name_off"]] = hh
        i += 6 + ln * 2

    children = []
    for k in range(first_child, first_child + child_count):
        no, fl, cnt, off = nodes[k]
        children.append([no, fl, cnt, off, name_hash.get(no, 0)])

    # ---- 新资源：数据追加 + 名字追加，先收集 ----
    new_children = []
    for nm, content in added:
        off = len(data)
        data += struct.pack(">I", len(content)) + content
        rel = len(names)
        nb = nm                      # 注意：资源名必须带扩展名（原版就是 xxx_di_n.png）
        hh = qt_hash(nb)
        names += struct.pack(">HI", len(nb), hh) + nb.encode("utf-16-be")
        new_children.append([rel, 0, 1, off, hh])
        print(f"  + {nm:28s} {len(content):>7d}B  hash={hh:#010x}")

    # ---- 关键：按名字哈希升序合并（Qt 用二分查找，顺序不能破坏）----
    merged = children + new_children
    merged.sort(key=lambda x: x[4])

    nodes = [nodes[0], nodes[1]]          # root + launcher
    nodes[1][2] = len(merged)             # 更新 childCount
    nodes[1][3] = 2                       # 子节点从索引 2 开始
    for no, fl, cnt, off, hh in merged:
        nodes.append([no, fl, cnt, off])

    tree = bytearray()
    for no, fl, cnt, off in nodes:
        tree += struct.pack(">IHII", no, fl, cnt, off)
    data_off = 20
    name_off = data_off + len(data)
    tree_off = name_off + len(names)
    blob = struct.pack(">5I", 0x71726573, 1, tree_off, data_off, name_off) \
        + bytes(data) + bytes(names) + bytes(tree)
    open(out_path, "wb").write(blob)
    print(f"输出 {out_path}  {len(blob)} 字节  文件数={nodes[1][2]}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--base", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--photo-art", default=None)
    ap.add_argument("--candidates-photo", nargs="*", default=[])
    ap.add_argument("--candidates-bt", nargs="*", default=[])
    ap.add_argument("--tint", action="store_true")
    a = ap.parse_args()
    build(a.base, a.out, a.photo_art, None, a.candidates_photo, a.candidates_bt, a.tint)
