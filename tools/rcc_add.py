#!/usr/bin/env python3
"""
rcc_add.py — 往 Qt4 资源包(.rcc, version 1) 里安全地追加/替换资源

只依赖标准库（不依赖 PIL/numpy），可在镜像构建容器里直接运行。

== 两条血泪教训（务必保留）==

1) **同级节点必须按"名字哈希"升序排列**
   Qt 的资源查找对同一目录下的子节点做二分查找。原版 rcc 的子节点严格按
   qt_hash(name) 升序。若把新节点直接追加到末尾，顺序被破坏，
   二分查找会走错分支 —— 表现为"有的资源找得到、有的找不到"，
   而且**会连带把原本正常的卡片弄丢**（实测：加 2 个图标导致蓝牙卡片变空白）。

2) **资源名必须带扩展名**
   原版名字形如 `bt_di_n.png`。若写成 `phote_di_n`（漏掉 .png），
   名字哈希与查找键都不匹配，资源在包里但永远找不到。

用法:
  rcc_add.py <基础rcc> <输出rcc> <名字=文件> [<名字=文件> ...]

  名字用 @ 后缀形式指定（必须带扩展名）：
    rcc_add.py base.rcc out.rcc phote_di_n.png=art_n.png phote_di_h.png=art_h.png

安全性:
  - 只改动必要的字节：数据区/名字区追加，树区按哈希重排
  - 已存在同名资源会被替换内容（保留位置）
  - 输出后会自检：子节点哈希升序、名字区对齐、原有资源逐字节一致
"""
import os
import struct
import sys

NODE = 14
FLAG_FILE = 0
FLAG_DIR = 2
MAGIC = 0x71726573  # 'qres'


def qt_hash(s):
    h = 0
    for ch in s:
        h = ((h << 4) + ord(ch)) & 0xFFFFFFFF
        h ^= (h & 0xF0000000) >> 23
        h &= 0x0FFFFFFF
    return h


def parse(path):
    d = open(path, "rb").read()
    magic, ver, tree_off, data_off, name_off = struct.unpack(">5I", d[:20])
    if d[:4] != b"qres":
        raise SystemExit(f"{path}: 不是 rcc 文件")
    if ver != 1:
        raise SystemExit(f"{path}: 只支持 version 1，当前 {ver}")

    names = {}   # 相对名字区偏移 -> (名字, 哈希)
    i = name_off
    while i < tree_off:
        ln = struct.unpack(">H", d[i:i + 2])[0]
        hh = struct.unpack(">I", d[i + 2:i + 6])[0]
        nm = d[i + 6:i + 6 + ln * 2].decode("utf-16-be")
        names[i - name_off] = (nm, hh)
        i += 6 + ln * 2
    if i != tree_off:
        raise SystemExit(f"{path}: 名字区未对齐 ({i} != {tree_off})")

    nodes = []
    n = (len(d) - tree_off) // NODE
    for k in range(n):
        o = tree_off + k * NODE
        nodes.append(list(struct.unpack(">IHII", d[o:o + NODE])))

    return {
        "raw": d, "data_off": data_off, "name_off": name_off,
        "tree_off": tree_off, "names": names, "nodes": nodes,
        "data": d[data_off:name_off],
        "names_raw": d[name_off:tree_off],
    }


def blob(info, off):
    ln = struct.unpack(">I", info["data"][off:off + 4])[0]
    return info["data"][off + 4:off + 4 + ln]


def add(base_path, out_path, pairs, verbose=True):
    """pairs: [(完整资源名(含扩展名), 文件路径), ...]，资源挂在 launcher 目录下"""
    src = parse(base_path)
    nodes = [list(n) for n in src["nodes"]]
    root, launcher = nodes[0], nodes[1]
    if launcher[1] != FLAG_DIR:
        raise SystemExit("第 2 个节点不是目录，布局不符合预期")

    first, count = launcher[3], launcher[2]
    if first != 2 or first + count != len(nodes):
        raise SystemExit(f"意外布局: first={first} count={count} total={len(nodes)}")

    data = bytearray(src["data"])
    names = bytearray(src["names_raw"])

    # 现有子节点（带哈希）
    children = []
    for k in range(first, first + count):
        no = nodes[k][0]
        nm, hh = src["names"][no]
        children.append([no, nodes[k][1], nodes[k][2], nodes[k][3], hh, nm])

    by_name = {c[5]: c for c in children}

    for full_name, path in pairs:
        if not full_name.endswith((".png", ".jpg", ".jpeg")):
            raise SystemExit(f"资源名必须带扩展名: {full_name}")
        content = open(path, "rb").read()
        hh = qt_hash(full_name)
        if full_name in by_name:
            # 替换已有资源的内容：追加新数据，改 offset
            off = len(data)
            data += struct.pack(">I", len(content)) + content
            by_name[full_name][3] = off
            if verbose:
                print(f"  ~ 替换 {full_name}  {len(content)}B")
            continue
        off = len(data)
        data += struct.pack(">I", len(content)) + content
        rel = len(names)
        raw = full_name.encode("utf-16-be")
        names += struct.pack(">HI", len(full_name), hh) + raw
        children.append([rel, FLAG_FILE, 1, off, hh, full_name])
        if verbose:
            print(f"  + 新增 {full_name}  {len(content)}B  hash={hh:#010x}")

    # ★ 按名字哈希升序重排（Qt 用它做二分查找）
    children.sort(key=lambda c: c[4])

    out_nodes = [root, launcher]
    launcher[2] = len(children)
    launcher[3] = 2
    for no, fl, cnt, off, hh, nm in children:
        out_nodes.append([no, fl, cnt, off])

    tree = bytearray()
    for no, fl, cnt, off in out_nodes:
        tree += struct.pack(">IHII", no, fl, cnt, off)

    data_off = 20
    name_off = data_off + len(data)
    tree_off = name_off + len(names)
    blob_out = struct.pack(">5I", MAGIC, 1, tree_off, data_off, name_off) \
        + bytes(data) + bytes(names) + bytes(tree)
    open(out_path, "wb").write(blob_out)

    # ---- 自检 ----
    chk = parse(out_path)
    cnt2, first2 = chk["nodes"][1][2], chk["nodes"][1][3]
    hs = [chk["names"][chk["nodes"][k][0]][1] for k in range(first2, first2 + cnt2)]
    ok_sorted = all(hs[i] <= hs[i + 1] for i in range(len(hs) - 1))
    ok_total = first2 + cnt2 == len(chk["nodes"])
    # 原有资源内容不变
    bad = []
    for c in children:
        if c[5] in dict(pairs):
            continue
        k = next(i for i in range(first2, first2 + cnt2)
                 if chk["names"][chk["nodes"][i][0]][0] == c[5])
        if blob(chk, chk["nodes"][k][3]) != blob(src, c[3]):
            bad.append(c[5])

    if verbose:
        print(f"  输出 {out_path}  {len(blob_out)}B  子节点 {cnt2}")
        print(f"  自检: 哈希升序={'✓' if ok_sorted else '✗'}  节点连续={'✓' if ok_total else '✗'}"
              f"  原有资源一致={'✓' if not bad else '✗ ' + ','.join(bad)}")
    if not (ok_sorted and ok_total and not bad):
        raise SystemExit("自检失败，输出不可用")
    return True


if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    base, out = sys.argv[1], sys.argv[2]
    pairs = []
    for spec in sys.argv[3:]:
        if "=" not in spec:
            sys.exit(f"参数格式应为 名字=文件: {spec}")
        nm, p = spec.split("=", 1)
        if not os.path.exists(p):
            sys.exit(f"找不到文件: {p}")
        pairs.append((nm, p))
    add(base, out, pairs)
