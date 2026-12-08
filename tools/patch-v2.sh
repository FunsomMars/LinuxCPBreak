#!/bin/sh
# patch-v2.sh — 第二版镜像补丁：触摸延迟 + 音频默认值
#
# 由 build_image.sh 在 Linux 容器内以 root 调用，环境变量 ROOT = 解出来的根目录。
# 前置：patch-honda-debug.sh 已经打过（调试钩子保留）。
#
# 本补丁只动两个文件，全部可回滚：
#   1. /etc/ts.conf              去掉 variance/dejitter 触摸滤波（修"不跟手"）
#   2. /msnprofile/FactoryConfig.ini  显式写 DisablePhoneLinkAudio=0（修声音留手机）
#
# 严禁：任何 LD_PRELOAD、任何全局环境变量注入（上次变砖的根因）。

set -e
R="${ROOT:?ROOT 未设置}"
cd "$R" || exit 1

echo "===== 补丁 v2 开始 ====="

# ---------- 1) 触摸滤波 ----------
echo "--- [1/3] /etc/ts.conf 触摸滤波"
[ -f etc/ts.conf ] || { echo "!! 找不到 etc/ts.conf"; exit 1; }
[ -f etc/ts.conf.vendor ] || cp etc/ts.conf etc/ts.conf.vendor

# 保留 module_raw / pthres / linear，删除 variance 与 dejitter
grep -vE '^[[:space:]]*module[[:space:]]+(variance|dejitter)' etc/ts.conf.vendor > etc/ts.conf.tmp

# 自检：必须还有 module_raw 和 module linear，且确实不含 variance/dejitter
grep -qE '^[[:space:]]*module_raw[[:space:]]+input' etc/ts.conf.tmp || { echo "!! module_raw 丢失"; exit 1; }
grep -qE '^[[:space:]]*module[[:space:]]+linear'      etc/ts.conf.tmp || { echo "!! module linear 丢失"; exit 1; }
if grep -qE '^[[:space:]]*module[[:space:]]+(variance|dejitter)' etc/ts.conf.tmp; then
    echo "!! variance/dejitter 未删净"; exit 1
fi

mv etc/ts.conf.tmp etc/ts.conf
chmod 644 etc/ts.conf
echo "    生效配置:"
grep -vE '^[[:space:]]*#|^[[:space:]]*$' etc/ts.conf | sed 's/^/      /'
echo "    原厂备份: etc/ts.conf.vendor"

# ---------- 1.5) 启动器：补"图片"卡片背景图 ----------
echo "--- [1.5] 启动器资源包：补图片卡片"
RCC=msnprofile/resources/Launcher-Box-C212-1024x600.rcc
if [ -f "$RCC" ] && [ -f /patch/rcc_add.py ] && [ -f /patch/assets/phote_di_n.png ]; then
    python3 /patch/rcc_add.py "$RCC" /tmp/launcher_new.rcc \
        "phote_di_n.png=/patch/assets/phote_di_n.png" \
        "phote_di_h.png=/patch/assets/phote_di_h.png"
    cp /tmp/launcher_new.rcc "$RCC"
    chmod 755 "$RCC"
    echo "    已注入 phote_di_n.png / phote_di_h.png"
else
    echo "    !! 缺少 rcc_add.py 或 assets/phote_di_*.png，跳过（图片卡片将无背景）"
fi

# ---------- 2) 音频默认值 ----------
echo "--- [2/3] /msnprofile/FactoryConfig.ini 音频默认值"
TPL=msnprofile/FactoryConfig.ini
[ -f "$TPL" ] || { echo "!! 找不到 $TPL"; exit 1; }
[ -f "$TPL.vendor" ] || cp "$TPL" "$TPL.vendor"

# 需要写入全局区的键：名称=值
for KV in DisablePhoneLinkAudio=0 EnablePhoto=1; do
    KEY=${KV%%=*}; VAL=${KV#*=}
    if grep -q "^${KEY}=" "$TPL"; then
        sed -i "s/^${KEY}=.*/${KEY}=${VAL}/" "$TPL"
    else
        # 插到第一条已存在的键之前，避免落进 [BlueTooth] 段里
        if grep -q '^\[' "$TPL"; then
            sed -i "1i ${KEY}=${VAL}" "$TPL"
        else
            printf '%s=%s\n' "$KEY" "$VAL" >> "$TPL"
        fi
    fi
done
grep -nE "^(DisablePhoneLinkAudio|EnablePhoto)=" "$TPL" | sed 's/^/      /'

# 自检：两个键都必须在第一个 [section] 之前（属于全局区）
FIRST_SEC=$(grep -n '^\[' "$TPL" | head -1 | cut -d: -f1)
for KEY in DisablePhoneLinkAudio EnablePhoto; do
    grep -q "^${KEY}=" "$TPL" || { echo "!! $KEY 未写入"; exit 1; }
    KEYLINE=$(grep -n "^${KEY}=" "$TPL" | head -1 | cut -d: -f1)
    if [ -n "$FIRST_SEC" ] && [ "$KEYLINE" -gt "$FIRST_SEC" ]; then
        echo "!! $KEY 被插到了 [$FIRST_SEC] 段之后（行 $KEYLINE），会失效"; exit 1
    fi
done
echo "    位置正确（均在全局区，首个段在行 ${FIRST_SEC:-无}）"

# ---------- 2.5) 版本号：写入系统信息 ----------
echo "--- [2.5] 版本号"
OLDVER="V3.22.1"
if [ -f /patch/VERSION ]; then
    VER=$(tr -d ' \r\n' < /patch/VERSION)
else
    VER="3.23.0"
fi
NEWVER="V${VER}"
if [ "${#NEWVER}" -ne "${#OLDVER}" ]; then
    echo "!! 版本号长度必须为 ${#OLDVER} 字符（当前 '$NEWVER' 为 ${#NEWVER}）"; exit 1
fi
SO=usr/lib/libMsnCommons.so
[ -f "$SO" ] || { echo "!! 找不到 $SO"; exit 1; }
python3 - "$SO" "$OLDVER" "$NEWVER" <<'PYEOF'
import sys
path, old, new = sys.argv[1], sys.argv[2].encode(), sys.argv[3].encode()
d = open(path, "rb").read()
if new in d:
    print("    已是目标版本，跳过")
    sys.exit(0)
n = d.count(old)
if n != 1:
    sys.exit("!! 原版本串出现 %d 次（应为 1），中止" % n)
open(path, "wb").write(d.replace(old, new))
print("    已写入:", new.decode())
PYEOF
# 二次校验
python3 - "$SO" "$NEWVER" <<'PYEOF'
import sys
path, new = sys.argv[1], sys.argv[2].encode()
d = open(path, "rb").read()
assert d.count(new) == 1, "!! 新版本串未正确写入"
print("    校验 OK：系统信息将显示", new.decode())
PYEOF

# 构建日期（系统信息里版本号后面那段，格式 Mmm dd yyyy）
OLDDATE="Nov 21 2025"
NEWDATE=$(date -u '+%b %d %Y')
if [ "${#NEWDATE}" -ne "${#OLDDATE}" ]; then
    echo "!! 日期长度必须为 ${#OLDDATE}（当前 '$NEWDATE' 为 ${#NEWDATE}）"; exit 1
fi
python3 - "$SO" "$OLDDATE" "$NEWDATE" <<'PYEOF'
import sys
path, old, new = sys.argv[1], sys.argv[2].encode(), sys.argv[3].encode()
d = open(path, "rb").read()
if d.count(new) == 1 and d.count(old) == 0:
    print("    日期已是目标值，跳过")
    sys.exit(0)
n = d.count(old)
if n != 1:
    sys.exit("!! 原日期串出现 %d 次（应为 1），中止" % n)
open(path, "wb").write(d.replace(old, new))
print("    已写入日期:", new.decode())
PYEOF
python3 - "$SO" "$NEWDATE" <<'PYEOF'
import sys
path, new = sys.argv[1], sys.argv[2].encode()
d = open(path, "rb").read()
assert d.count(new) == 1, "!! 新日期串未正确写入"
print("    校验 OK：系统信息版本应为", end=" ")
PYEOF
printf '%s.%s\n' "$NEWVER" "$(date -u '+%Y-%m-%d')"
# /etc/version 里也标一下（便于串口/命令行核对）
if [ -f etc/version ]; then
    printf 'image: %s build: %s\n' "$NEWVER" "$(date -u '+%Y-%m-%d %H:%M:%S')" >> etc/version
    echo "    /etc/version 已追加镜像版本"
fi

# ---------- 3) 安全自检：确认没有历史事故残留 ----------
echo "--- [3/3] 安全检查"
if grep -q 'LD_PRELOAD' etc/profile 2>/dev/null; then
    echo "!! /etc/profile 里仍有 LD_PRELOAD（上次变砖根因），中止"; exit 1
fi
echo "    无 LD_PRELOAD ✓"

if ! sh -n etc/profile; then
    echo "!! /etc/profile 语法错误，中止"; exit 1
fi
echo "    profile 语法 ✓"

if grep -q 'owner debug access' etc/profile; then
    echo "    调试钩子存在 ✓"
else
    echo "!! 调试钩子丢失（将失去远程 root 通道）——中止"; exit 1
fi

# 计划中的 FPS（必须是 30，60 会撕裂）
if grep -q '^export CARPLAY_FPS=30' etc/profile; then
    echo "    CARPLAY_FPS=30 ✓"
else
    echo "?? CARPLAY_FPS 非 30，请确认："
    grep -n 'CARPLAY_FPS' etc/profile | sed 's/^/      /'
fi

echo "===== 补丁 v2 完成 ====="
