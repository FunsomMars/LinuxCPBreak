#!/bin/sh
# /usr/bin/carplay —— 包装脚本（原二进制为 carplay.real）
#
# 只对 carplay 进程做两件事，绝不改动 /etc/profile 或全局环境：
#   1) 注入 vsync 垫片（消除撕裂）
#   2) 可选的帧率覆盖：/data/carplay_fps 文件里写数字即可（如 60）
#      删掉该文件 = 退回 /etc/profile 里的默认值
REAL=/usr/bin/carplay.real
SHIM=/data/vsyncshim.so
FPSFILE=/data/carplay_fps

# 帧率覆盖（可选，来自文件，便于随时改动/回退）
if [ -r "$FPSFILE" ]; then
    _fps=$(cat "$FPSFILE" 2>/dev/null)
    [ -n "$_fps" ] && { CARPLAY_FPS="$_fps"; export CARPLAY_FPS; }
fi

if [ -r "$SHIM" ]; then
    exec env LD_PRELOAD="$SHIM" "$REAL" "$@"
else
    exec "$REAL" "$@"
fi
