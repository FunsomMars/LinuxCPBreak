#!/usr/bin/env python3
"""解析 mcuwatch.so 的 /tmp/watch.log（RX 帧 + UI setter 记录）。

用法:
  python3 tools/analyze_watch.py tools/watch.log [--timeline]

watch.log 内容:
  RX FA seq cmd sub len payload... chk AF
  UI RadarDatas=xx xx xx xx xx xx xx xx
  UI StatusBar.setTemperature=NN
  VINFO xx xx ...
"""
import collections
import re
import sys

DOOR_BITS = ["驾驶门", "副驾门", "左后门", "右后门", None, "后备箱"]


def parse_rx(line):
    """RX 十六进制 -> (b, checksum_ok)。"""
    b = [int(x, 16) for x in line[3:].split()]
    if len(b) < 7 or b[0] != 0xFA or b[-1] != 0xAF or b[4] + 7 != len(b):
        return b, None
    x = 0
    for v in b[:-2]:
        x ^= v
    return b, x == b[-2]


def decode(b):
    cmd, sub, ln, p = b[2], b[3], b[4], b[5:5 + b[4]]
    if (cmd, sub) == (0x16, 0x10) and ln == 8:
        corners = []
        for i, name in enumerate(("FL", "FR", "RL", "RR")):
            if p[2 * i] or p[2 * i + 1]:
                corners.append(f"{name}={p[2*i]}{p[2*i+1]}")
        return "雷达8字节  " + (" ".join(corners) if corners else "全零")
    if (cmd, sub) == (0x16, 0x30) and ln == 1:
        names = [n for i, n in enumerate(DOOR_BITS) if n and p[0] & (1 << i)]
        return "车门 " + ("+".join(names) if names else "全关")
    if (cmd, sub) == (0x16, 0x1F) and ln == 4:
        return f"空调 payload[0]={p[0]:02X} 状态={p[1]:02X} 左={p[2]/2:.1f}℃ 右={p[3]/2:.1f}℃"
    if (cmd, sub) == (0x13, 0x32):
        return "MCU版本 " + bytes(p).decode("ascii", "replace")
    if (cmd, sub) == (0x13, 0x20):
        return f"触摸 {ln}B: " + " ".join(f"{v:02X}" for v in p)
    return ""


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "tools/watch.log"
    timeline = "--timeline" in sys.argv
    lines = [l.rstrip("\n") for l in open(path, encoding="utf-8", errors="replace")]
    types = collections.Counter()
    samples = {}
    radar_payloads = collections.Counter()
    radar_calls = collections.Counter()
    ui_counts = collections.Counter()
    frames = 0
    bad = 0
    rows = []
    pending_radar = None
    for line in lines:
        if line.startswith("RX "):
            b, ok = parse_rx(line)
            if b[0] != 0xFA:
                continue
            frames += 1
            if ok is not True:
                bad += 1
            k = (b[2], b[3], b[4])
            types[k] += 1
            samples.setdefault(k, b[5:5 + b[4]])
            rows.append((k, line, decode(b)))
            pending_radar = b if (b[2], b[3]) == (0x16, 0x10) else None
        elif line.startswith("UI RadarDatas="):
            v = line.split("=", 1)[1].strip().upper()
            ui_counts["RadarDatas"] += 1
            radar_calls[v] += 1
            if pending_radar is not None:
                payload = " ".join(f"{x:02X}" for x in pending_radar[5:13])
                if payload != v:
                    print(f"!! 雷达帧与紧随 UI 不一致: RX {payload} / UI {v}")
            pending_radar = None
        elif line.startswith("UI "):
            name = line[3:].split("=", 1)[0]
            ui_counts[name] += 1
        elif line.startswith("VINFO "):
            ui_counts["VINFO"] += 1
    print(f"{path}: {len(lines)} 行, {frames} 帧, 校验失败 {bad} 帧\n")
    print("=== 帧类型统计 ===")
    for (cmd, sub, ln), c in sorted(types.items(), key=lambda kv: -kv[1]):
        s = " ".join(f"{x:02X}" for x in samples[(cmd, sub, ln)][:16])
        print(f"  {cmd:02X}/{sub:02X} len={ln:<2} x{c:<3} 例: {s}")
    print("\n=== 雷达帧（16/10）取值 ===")
    for (cmd, sub, ln), c in types.items():
        if (cmd, sub) == (0x16, 0x10):
            for line in lines:
                if line.startswith("RX "):
                    b = [int(x, 16) for x in line[3:].split()]
                    if (b[2], b[3]) == (0x16, 0x10):
                        radar_payloads[" ".join(f"{x:02X}" for x in b[5:5 + b[4]])] += 1
            print(f"  帧数 {c}")
            for v, n in radar_payloads.most_common():
                print(f"    {v}  x{n}")
    print("\n=== UI 记录 ===")
    for k, n in ui_counts.items():
        print(f"  {k}: {n}")
    if radar_calls:
        print("  RadarDatas 参数取值:")
        for v, n in radar_calls.most_common():
            print(f"    {v}  x{n}")
    if timeline:
        print("\n=== 时间线 ===")
        for k, line, note in rows:
            print(f"  {line[:60]:<61} {note}")


if __name__ == "__main__":
    main()
