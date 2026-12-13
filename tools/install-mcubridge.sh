#!/bin/sh
# 安装 MCU 串口桥接（诊断用，可一键禁用）
set -e
BIN=/usr/bin/mcubridge
PROFILE=/etc/profile
FLAG=/data/enable_mcubridge

echo "=== 1. 安装二进制 ==="
mount -o remount,rw /
cp /tmp/mcubridge /usr/bin/mcubridge
chmod 755 /usr/bin/mcubridge
ls -l /usr/bin/mcubridge

echo "=== 2. 打 profile 补丁（幂等）==="
if grep -q 'MCU bridge (diagnostic)' "$PROFILE"; then
    echo "  已存在，跳过"
else
    cp "$PROFILE" /data/profile.pre-mcubridge
    # 在 MsnCoreApp 启动前插入
    sed -i '/^MsnCoreApp -qws&$/i\
# ===== MCU bridge (diagnostic) =====\
if [ -x /usr/bin/mcubridge ] \&\& [ -f /data/enable_mcubridge ]; then\
    /usr/bin/mcubridge >/dev/null 2>\&1 \&\
    sleep 1\
fi\
# ===== end MCU bridge =====' "$PROFILE"
    echo "  已插入"
fi
sh -n "$PROFILE" && echo "  profile 语法 OK"
grep -n 'MCU bridge' "$PROFILE" | head -3

echo "=== 3. 启用标志 ==="
touch "$FLAG"
ls -l "$FLAG"
sync
echo "=== 完成：重启后生效；禁用请 rm $FLAG 并重启 ==="
