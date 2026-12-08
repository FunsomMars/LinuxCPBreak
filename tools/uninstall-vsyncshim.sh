#!/bin/sh
# 回滚 vsync 垫片（在盒子上执行）
mount -o remount,rw /
if [ -f /usr/bin/carplay.real ]; then
    cp /usr/bin/carplay.real /usr/bin/carplay
    chmod 755 /usr/bin/carplay
    echo "  已恢复原始 /usr/bin/carplay"
fi
rm -f /data/vsyncshim.so
echo "  已删除 /data/vsyncshim.so"
sync
echo "  重启生效"
