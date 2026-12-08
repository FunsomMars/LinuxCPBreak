#!/usr/bin/env python3
"""
rcc_inject.py — 往 Qt4 二进制资源包(.rcc, version 1)里注入文件

用途：把通用皮肤里的 phote 图标补进 C212 皮肤，避免整包替换导致界面风格变化。

格式（逆向所得，已用已知资源校验）：
  Header (20B): 'qres' | version=1 | tree_off | data_off | name_off
  数据区: 每个文件 = u32 大端长度 + 原始内容
  名字区: 每个名字 = u16 长度 + u32 哈希 + UTF-16BE 字符
  树区:   每节点 14B = u32 nameOff(相对名字区) | u16 flags | u32 childCount | u32 dataOff(相对数据区)

用法:
  rcc_inject.py <目标.rcc> <输出.rcc> <源.rcc> <资源名1> [资源名2 ...]
  资源名相对资源根，例如 phote_di_n.png （会自动挂到 launcher/ 目录下）
"""
import struct, sys, hashlib

NODE = 14
FLAG_FILE = 0
FLAG_DIR = 2


def qt_hash(s: str) -> int:
    h = 0
    for ch in s:
        h = ((h << 4) + ord(ch)) & 0xFFFFFFFF
        h ^= (h & 0xF0000000) >> 23
        h &= 0x0FFFFFFF
    return h


def parse(path):
    d = open(path, "rb").read()
    magic, ver, tree_off, data_off, name_off = struct.unpack(">5I", d[:20])
    assert d[:4] == b"qres", "不是 rcc 文件"
    assert ver == 1, f"只支持 version 1，当前 {ver}"

    names = {}          # 相对偏移 -> 名字
    i = name_off
    while i < tree_off:
        ln = struct.unpack(">H", d[i:i + 2])[0]
        hh = struct.unpack(">I", d[i + 2:i + 6])[0]
        nm = d[i + 6:i + 6 + ln * 2].decode("utf-16-be")
        names[i - name_off] = nm
        i += 6 + ln * 2
    assert i == tree_off, "名字区解析未对齐"

    nodes = []
    n = (len(d) - tree_off) // NODE
    for k in range(n):
        o = tree_off + k * NODE
        no, fl, cnt, off = struct.unpack(">IHII", d[o:o + NODE])
        nodes.append([no, fl, cnt, off])

    # 数据区：按 offset 排序后，每个块 = 4字节长度 + 内容
    data_blob = d[data_off:name_off]
    return {
        "raw": d, "tree_off": tree_off, "data_off": data_off,
        "name_off": name_off, "names": names, "nodes": nodes,
        "data": data_blob,
    }


def read_blob(info, off):
    d = info["data"]
    ln = struct.unpack(">I", d[off:off + 4])[0]
    return d[off + 4:off + 4 + ln]


def find_node(info, full_name):
    """full_name 形如 'launcher/xxx.png'，返回节点索引"""
    parts = full_name.split("/")
    # 收集 (名字, 节点序号)
    idx_of = {k: v for k, v in info["names"].items()}
    cur = 0
    for p in parts:
        cnt, child = info["nodes"][cur][2], info["nodes"][cur][3]
        found = None
        for k in range(child, child + cnt):
            nm = idx_of.get(info["nodes"][k][0])
            if nm == p:
                found = k
                break
        if found is None:
            return None
        cur = found
    return cur


def inject(dst_path, out_path, src_path, want):
    dst = parse(dst_path)
    src = parse(src_path)

    # 目录固定为 launcher（节点 1）
    nodes = [list(n) for n in dst["nodes"]]
    dir_idx = find_node(dst, "launcher")
    assert dir_idx is not None, "目标包里没有 launcher 目录"
    d_node = nodes[dir_idx]
    assert d_node[1] == FLAG_DIR

    data = bytearray(dst["data"])
    names_blob = bytearray(dst["raw"][dst["name_off"]:dst["tree_off"]])

    added = []
    for item in want:
        base = item.split("/")[-1]
        full = "launcher/" + base
        if find_node(dst, full) is not None:
            print(f"  跳过（已存在）: {full}")
            continue
        s_idx = find_node(src, full)
        if s_idx is None:
            sys.exit(f"源包里找不到 {full}")
        content = read_blob(src, src["nodes"][s_idx][3])

        new_data_off = len(data)
        data += struct.pack(">I", len(content)) + content

        # 追加名字（相对偏移 = 当前名字区长度）
        name_rel = len(names_blob)
        raw = base.encode("utf-16-be")
        names_blob += struct.pack(">HI", len(base), qt_hash(base)) + raw

        added.append({"name": base, "name_rel": name_rel, "data_off": new_data_off,
                      "size": len(content)})

    if not added:
        print("没有新增内容，直接复制")
        open(out_path, "wb").write(dst["raw"])
        return

    # 新节点紧跟在现有节点之后，索引连续 → 目录的 children 仍然连续
    first_new = len(nodes)
    for a in added:
        nodes.append([a["name_rel"], FLAG_FILE, 1, a["data_off"]])
    nodes[dir_idx][2] += len(added)      # childCount 增加

    # 组装
    tree = bytearray()
    for no, fl, cnt, off in nodes:
        tree += struct.pack(">IHII", no, fl, cnt, off)

    data_off = 20
    name_off = data_off + len(data)
    tree_off = name_off + len(names_blob)

    head = struct.pack(">5I", 0x71726573, 1, tree_off, data_off, name_off)
    open(out_path, "wb").write(head + bytes(data) + bytes(names_blob) + bytes(tree))

    print(f"  已注入 {len(added)} 个资源:")
    for a in added:
        print(f"    launcher/{a['name']}  {a['size']} 字节  dataOff={a['data_off']}")
    print(f"  输出: {out_path}  ({name_off + len(names_blob) + len(tree)} 字节)")


def verify(orig_path, new_path, added_names):
    o, n = parse(orig_path), parse(new_path)
    print("\n--- 校验 ---")
    print(f"  节点数: {len(o['nodes'])} -> {len(n['nodes'])}")
    bad = 0
    for full in ["launcher/" + x for x in o_names(o)]:
        pass
    # 逐个比对原有资源内容
    for rel, nm in o["names"].items():
        if nm == "launcher":
            continue
        oi = find_node(o, "launcher/" + nm)
        ni = find_node(n, "launcher/" + nm)
        if ni is None:
            print(f"  ✗ 丢失 {nm}"); bad += 1; continue
        if read_blob(o, o["nodes"][oi][3]) != read_blob(n, n["nodes"][ni][3]):
            print(f"  ✗ 内容变化 {nm}"); bad += 1
    for a in added_names:
        ni = find_node(n, "launcher/" + a)
        ok = ni is not None and len(read_blob(n, n["nodes"][ni][3])) > 0
        print(f"  {'✓' if ok else '✗'} 新增 {a}")
        if not ok: bad += 1
    print(f"  原有资源全部一致" if bad == 0 else f"  !! {bad} 项异常")
    return bad == 0


def o_names(info):
    return [v for k, v in info["names"].items() if v != "launcher"]


if __name__ == "__main__":
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    dst, out, src, *want = sys.argv[1:]
    inject(dst, out, src, want)
    ok = verify(dst, out, [w.split("/")[-1] for w in want])
    sys.exit(0 if ok else 1)
