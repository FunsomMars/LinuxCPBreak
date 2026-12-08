#!/bin/sh
# 安装 vsync 垫片（在盒子上执行）
# 用法: sh install-vsyncshim.sh <vsyncshim.so 路径>
set -e
SRC="${1:?用法: install-vsyncshim.sh <vsyncshim.so 路径>}"
CARPLAY=/usr/bin/carplay

mount -o remount,rw /

# 1) 装垫片
cp "$SRC" /data/vsyncshim.so
chmod 755 /data/vsyncshim.so
rm -f /tmp/vsyncshim.log
echo "  已安装 /data/vsyncshim.so ($(ls -l /data/vsyncshim.so | awk '{print $5}') 字节)"

# 2) 首次安装时把原二进制改名
if [ ! -f /usr/bin/carplay.real ]; then
    cp "$CARPLAY" /usr/bin/carplay.real
    chmod 755 /usr/bin/carplay.real
    echo "  已备份原二进制 → /usr/bin/carplay.real"
fi

# 3) 安装包装脚本
cp /data/carplay-wrapper.sh "$CARPLAY" 2>/dev/null || {
    echo "  !! 找不到 /data/carplay-wrapper.sh"; exit 1; }
chmod 755 "$CARPLAY"
sync
echo "  已替换 /usr/bin/carplay 为包装脚本"
echo "  重启 carplay 或整机后生效"
