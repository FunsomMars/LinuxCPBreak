#!/usr/bin/env python3
"""解析 /tmp/mcu.log（mculog.so 的输出），按帧还原并统计子命令。

用法: python3 parse_mcu_log.py mcu.log
输出:
  1) 每种 (cmd, sub) 出现的次数与样例
  2) 按时间顺序列出所有帧（便于和你的动作对应）
"""
import sys, re, collections

def main(path):
    pat = re.compile(r'^\s*(\d+)\s+(\d+)\s+(.*)$')
    types = collections.Counter()
    samples = {}
    rows = []
    for line in open(path, encoding='utf-8', errors='replace'):
        m = pat.match(line)
        if not m:
            continue
        up, n, hexs = int(m.group(1)), int(m.group(2)), m.group(3)
        b = [int(x, 16) for x in hexs.split()]
        # 帧: FA 00 cmd sub len payload[len] chk AF
        i = 0
        while i < len(b) - 6:
            if b[i] == 0xFA:
                ln = b[i + 4]
                end = i + 5 + ln + 2
                if end <= len(b):
                    cmd, sub = b[i + 2], b[i + 3]
                    payload = b[i + 5:i + 5 + ln]
                    k = (cmd, sub, ln)
                    types[k] += 1
                    samples.setdefault(k, payload)
                    rows.append((up, cmd, sub, payload))
                    i = end
                    continue
            i += 1
    print(f"共 {sum(types.values())} 帧，{len(types)} 种\n")
    print("=== 帧类型统计 ===")
    for (cmd, sub, ln), c in types.most_common():
        s = " ".join(f"{x:02X}" for x in samples[(cmd, sub, ln)][:10])
        print(f"  cmd=0x{cmd:02X} sub=0x{sub:02X} len={ln:<2} 次数={c:<4} 例: {s}")
    print("\n=== 时间序列（前 80 条）===")
    for up, cmd, sub, payload in rows[:80]:
        s = " ".join(f"{x:02X}" for x in payload[:10])
        print(f"  up={up:<6} cmd=0x{cmd:02X} sub=0x{sub:02X}  {s}")

if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'mcu.log')
