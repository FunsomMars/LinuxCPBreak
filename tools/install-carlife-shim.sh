#!/bin/sh
# 给 msncarlife（CarLife / OPPO互联）也装上 vsync 垫片
# 用法: sh install-carlife-shim.sh <vsyncshim.so> <msncarlife-wrapper.sh>
set -e
SRC="${1:?用法: install-carlife-shim.sh <vsyncshim.so> <wrapper.sh>}"
WRAP="${2:?缺少 wrapper.sh}"
BIN=/usr/bin/msncarlife
REAL=/usr/bin/msncarlife.real

echo "=== 1. 垫片放入 rootfs（若已有则跳过）==="
if [ ! -s /usr/lib/vsyncshim.so ]; then
    mount -o remount,rw /
    cp "$SRC" /usr/lib/vsyncshim.so
    chmod 755 /usr/lib/vsyncshim.so
fi
ls -l /usr/lib/vsyncshim.so

echo "=== 2. 预检：垫片可加载？ ==="
OUT=$(LD_PRELOAD=/usr/lib/vsyncshim.so sh -c 'echo __OK__' 2>&1) || true
if [ "$OUT" != "__OK__" ]; then
    echo "  !! 预检失败: $OUT"; exit 1
fi
echo "  ✓ 通过"

echo "=== 3. 备份并替换 msncarlife ==="
mount -o remount,rw /
if [ -f "$BIN" ]; then
    [ -f "$REAL" ] || cp "$BIN" "$REAL"
    chmod 755 "$REAL"
    cp "$WRAP" "$BIN"
    chmod 755 "$BIN"
    sh -n "$BIN" || { echo "!! wrapper 语法错误，回滚"; cp "$REAL" "$BIN"; exit 1; }
    echo "  msncarlife   = $(wc -c < "$BIN") 字节 (脚本)"
    echo "  msncarlife.real = $(wc -c < "$REAL") 字节"
else
    echo "  (没有 msncarlife，跳过)"
fi
sync
echo "=== 完成：下次打开 CarLife/OPPO互联 生效 ==="
