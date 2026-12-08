#!/bin/sh
# 安装 vsync 垫片（只影响 carplay 进程）
# 用法: sh install-vsyncshim.sh <vsyncshim.so> <wrapper.sh>
set -e
SRC="${1:?用法: install-vsyncshim.sh <vsyncshim.so> <wrapper.sh>}"
WRAP="${2:?缺少 wrapper.sh}"
CARPLAY=/usr/bin/carplay
REAL=/usr/bin/carplay.real

echo "=== 1. 安装垫片到 /data ==="
cp "$SRC" /data/vsyncshim.so
chmod 755 /data/vsyncshim.so
rm -f /tmp/vsyncshim.log
echo "  大小: $(ls -l /data/vsyncshim.so | awk '{print $5}') 字节"

echo "=== 2. 预检：动态链接器能否接受这个垫片 ==="
PREOUT=$(LD_PRELOAD=/data/vsyncshim.so sh -c 'echo __PRELOAD_OK__' 2>/tmp/pre.err) || true
if [ "$PREOUT" != "__PRELOAD_OK__" ] || grep -qi glibc /tmp/pre.err 2>/dev/null; then
    echo "  !! 预检失败："
    echo "     输出=[$PREOUT]"
    [ -s /tmp/pre.err ] && { echo "     stderr:"; cat /tmp/pre.err; }
    rm -f /data/vsyncshim.so
    echo "  !! 已删除垫片，未改动 carplay —— 中止"
    exit 1
fi
echo "  ✓ 预检通过（垫片可被加载，无 GLIBC 错误）"

echo "=== 3. 备份原 carplay（仅首次）==="
mount -o remount,rw /
if [ ! -f "$REAL" ]; then
    cp "$CARPLAY" "$REAL"
    chmod 755 "$REAL"
    echo "  已备份 → $REAL"
else
    echo "  已存在 $REAL，跳过备份"
fi

echo "=== 4. 安装包装脚本 ==="
cp "$WRAP" "$CARPLAY"
chmod 755 "$CARPLAY"
if ! sh -n "$CARPLAY"; then
    echo "  !! 包装脚本语法错误，回滚"
    cp "$REAL" "$CARPLAY"; chmod 755 "$CARPLAY"
    exit 1
fi
sync

echo "=== 5. 状态 ==="
ls -l "$CARPLAY" "$REAL" /data/vsyncshim.so
echo "  ✓ 安装完成；下一次 carplay 启动时生效"
echo "  回滚: sh /tmp/uninstall-vsyncshim.sh"
