#!/bin/sh
# 安装 MCU 协议记录器（安全版：只拦一个函数）
# 用法: sh install-mculog.sh <mculog.so> <wrapper.sh>
set -e
SRC="${1:?用法: install-mculog.sh <mculog.so> <wrapper.sh>}"
WRAP="${2:?缺少 wrapper.sh}"
BIN=/usr/bin/MsnCoreApp
REAL=/usr/bin/MsnCoreApp.real

echo "=== 1. 预检：垫片能否加载 ==="
OUT=$(LD_PRELOAD="$SRC" sh -c 'echo __OK__' 2>&1) || true
if [ "$OUT" != "__OK__" ]; then
    echo "  !! 预检失败: $OUT"; exit 1
fi
echo "  ✓ 通过"

echo "=== 2. 安装 ==="
mount -o remount,rw /
cp "$SRC" /usr/lib/mculog.so
chmod 755 /usr/lib/mculog.so

if [ -f "$BIN" ] && [ ! -f "$REAL" ]; then
    cp "$BIN" "$REAL"; chmod 755 "$REAL"
    echo "  原程序备份 → $REAL"
fi
cp "$WRAP" "$BIN"; chmod 755 "$BIN"
sh -n "$BIN" || { echo "!! wrapper 语法错误，回滚"; cp "$REAL" "$BIN"; exit 1; }

rm -f /tmp/mcu.log
sync
echo "=== 3. 结果 ==="
ls -l /usr/lib/mculog.so "$BIN" "$REAL"
echo
echo "重启后生效。回滚: cp $REAL $BIN && rm -f /usr/lib/mculog.so && reboot"
