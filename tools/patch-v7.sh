#!/bin/sh
# patch-v7.sh — 在 V6（V3.26.0）基础上只做两件事：
#   1) 安装"仅关闭雷达显示"的 MsnCoreApp 包装脚本（不记录日志、不加其它钩子）
#   2) 版本号 V3.26.0 → V3.27.0，日期 Dec 11 2026 → Dec 23 2026
#
# 输入必须是 V6 的 rootfs（build_image.sh 已在容器内解包，ROOT 为其根目录）。
# 有意不改：vsync 垫片 / 触摸 / 音频 / 图片卡片 / dithering / 内核 / U-Boot / 面板时序。

set -e
R="${ROOT:?ROOT 未设置}"
cd "$R" || exit 1

echo "===== 补丁 v7（V6 → V7：只关雷达显示）开始 ====="

# ---------- 0) 基线确认：必须是 V6 ----------
echo "--- [0/4] 确认 V6 基线"
[ -f usr/bin/MsnCoreApp ] || { echo "!! 找不到 usr/bin/MsnCoreApp"; exit 1; }
[ ! -e usr/bin/MsnCoreApp.real ] || { echo "!! 已存在 MsnCoreApp.real（不是干净 V6 基线）"; exit 1; }
[ ! -e usr/lib/radaroff.so ] || { echo "!! 已存在 radaroff.so（不是干净 V6 基线）"; exit 1; }
[ ! -e usr/lib/mcuwatch.so ] || { echo "!! 发现测试用 mcuwatch.so（不是干净 V6 基线）"; exit 1; }
[ -f usr/lib/vsyncshim.so ] || { echo "!! 找不到 V6 的 vsyncshim.so"; exit 1; }
[ -f usr/bin/carplay.real ] && [ -f usr/bin/msncarlife.real ] || {
    echo "!! V6 的 carplay/msncarlife 包装基线不完整"; exit 1; }

python3 - <<'PYEOF'
import sys
p = "usr/lib/libMsnCommons.so"
d = open(p, "rb").read()
for s in (b"V3.26.0", b"Dec 11 2026"):
    if d.count(s) != 1:
        sys.exit("!! 基线版本串 %r 出现 %d 次（应为 1）" % (s, d.count(s)))
p = "usr/bin/MsnCoreApp"
d = open(p, "rb").read()
if not d.startswith(b"\x7fELF"):
    sys.exit("!! V6 的 MsnCoreApp 不是原始 ELF，基线异常")
if len(d) != 663860:
    sys.exit("!! V6 的 MsnCoreApp 大小异常: %d" % len(d))
print("    V6 基线确认：版本串各 1 次；MsnCoreApp 为原始 ELF 663860 B")
PYEOF

# ---------- 1) 雷达关闭垫片 ----------
echo "--- [1/4] 安装 radaroff.so"
[ -f /patch/radaroff.so ] || { echo "!! 缺少 /patch/radaroff.so"; exit 1; }
cp /patch/radaroff.so usr/lib/radaroff.so
chmod 755 usr/lib/radaroff.so
python3 - <<'PYEOF'
import sys
d = open("usr/lib/radaroff.so", "rb").read()
if not d.startswith(b"\x7fELF"):
    sys.exit("!! radaroff.so 不是 ELF")
if b"_ZN11RadarDialog16checkAutoVisibleEv" not in d:
    sys.exit("!! radaroff.so 缺少 checkAutoVisible 钩子符号")
if b"GLIBC_2.4" not in d:
    sys.exit("!! radaroff.so 缺少预期的 GLIBC_2.4")
for bad in (b"GLIBC_2.28", b"GLIBC_2.3", b"GLIBC_2.34"):
    if bad in d:
        sys.exit("!! radaroff.so 出现了不兼容的符号版本: %r" % bad)
print("    radaroff.so: %d B，ELF，checkAutoVisible 钩子存在，GLIBC_2.4" % len(d))
PYEOF

# ---------- 2) 原 MsnCoreApp 备份为 .real，换成只注入 radaroff.so 的包装脚本 ----------
echo "--- [2/4] 安装 MsnCoreApp 包装脚本"
cp -p usr/bin/MsnCoreApp usr/bin/MsnCoreApp.real
chmod 755 usr/bin/MsnCoreApp.real
cp /patch/msncoreapp-radaroff-wrapper.sh usr/bin/MsnCoreApp
chmod 755 usr/bin/MsnCoreApp
sh -n usr/bin/MsnCoreApp || { echo "!! MsnCoreApp 包装脚本语法错误"; exit 1; }
grep -q '^LOG=/usr/lib/radaroff.so$' usr/bin/MsnCoreApp || { echo "!! 包装脚本路径不对"; exit 1; }
if grep -q 'mcuwatch\|watch.log\|onRecvMcuProtocol' usr/bin/MsnCoreApp; then
    echo "!! 包装脚本包含测试/日志逻辑，拒绝"; exit 1
fi
python3 - <<'PYEOF'
import os
n = os.path.getsize("usr/bin/MsnCoreApp.real")
if n != 663860:
    raise SystemExit("!! MsnCoreApp.real 大小异常: %d" % n)
print("    MsnCoreApp.real = 663860 B（V6 原程序）")
print("    MsnCoreApp      = %d B（包装脚本）" % os.path.getsize("usr/bin/MsnCoreApp"))
PYEOF

# ---------- 3) 版本号 ----------
echo "--- [3/4] 版本号 V3.26.0 → V3.27.0 / Dec 11 2026 → Dec 23 2026"
python3 - <<'PYEOF'
import sys
p = "usr/lib/libMsnCommons.so"
d = open(p, "rb").read()
if d.count(b"V3.27.0") == 1 and d.count(b"Dec 23 2026") == 1:
    print("    已是目标版本，跳过")
    sys.exit(0)
for old, new in ((b"V3.26.0", b"V3.27.0"), (b"Dec 11 2026", b"Dec 23 2026")):
    if len(old) != len(new):
        sys.exit("!! 长度不同")
    if d.count(old) != 1:
        sys.exit("!! 原串 %r 出现 %d 次（应为 1）" % (old, d.count(old)))
    d = d.replace(old, new)
open(p, "wb").write(d)
for s in (b"V3.27.0", b"Dec 23 2026"):
    if d.count(s) != 1:
        sys.exit("!! 新串 %r 校验失败" % s)
print("    libMsnCommons.so 版本/日期已写入（各 7/11 字节，只改这两处）")
PYEOF
BUILD_TIME=$(date -u '+%Y-%m-%d %H:%M:%S')
printf 'image: V3.27.0 build: %s\n' "$BUILD_TIME" >> etc/version
echo "    etc/version 已追加：image: V3.27.0 build: $BUILD_TIME"

# ---------- 4) 安全自检 ----------
echo "--- [4/4] 安全自检"
if grep -q 'LD_PRELOAD' etc/profile 2>/dev/null; then
    echo "!! /etc/profile 含 LD_PRELOAD（事故根因），中止"; exit 1
fi
sh -n etc/profile || { echo "!! /etc/profile 语法错误"; exit 1; }
for f in usr/bin/carplay usr/bin/msncarlife usr/bin/MsnCoreApp; do
    sh -n "$f" || { echo "!! 包装脚本语法错误: $f"; exit 1; }
done
[ -f usr/lib/vsyncshim.so ] || { echo "!! vsyncshim.so 丢失"; exit 1; }
[ -f usr/lib/radaroff.so ] || { echo "!! radaroff.so 丢失"; exit 1; }
if find . -name 'mcuwatch.so' -o -name 'radaroff.so.bak' | grep -q .; then
    echo "!! 发现测试残留"; exit 1
fi
echo "    /etc/profile 无 LD_PRELOAD ✓；V6 的 carplay/msncarlife 包装与 vsyncshim.so 保留 ✓"
echo "===== 补丁 v7 完成 ====="
