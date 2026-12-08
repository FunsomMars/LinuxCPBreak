#!/bin/sh
# /usr/bin/carplay —— 包装脚本（原二进制改名为 carplay.real）
#
# 只对本进程注入 LD_PRELOAD，绝不改动 /etc/profile 或全局环境。
# 找不到 shim 时直接透传，保证 carplay 一定能起来。
REAL=/usr/bin/carplay.real
SHIM=/data/vsyncshim.so

if [ -r "$SHIM" ]; then
    exec env LD_PRELOAD="$SHIM" "$REAL" "$@"
else
    exec "$REAL" "$@"
fi
