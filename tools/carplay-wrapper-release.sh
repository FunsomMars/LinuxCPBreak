#!/bin/sh
# /usr/bin/carplay —— 包装脚本（原二进制为 /usr/bin/carplay.real）
#
# 1) 注入 vsync 垫片（消除 CarPlay 撕裂）：/usr/lib/vsyncshim.so
# 2) 可选帧率覆盖：/data/carplay_fps 里写数字（如 60）；删掉文件 = 用 profile 默认值
#
# 自愈：启用垫片前先试加载，失败就自动不带垫片运行 —— 保证 carplay 一定能起来。
REAL=/usr/bin/carplay.real
SHIM=/usr/lib/vsyncshim.so
FPSFILE=/data/carplay_fps

if [ -r "$FPSFILE" ]; then
    _fps=$(cat "$FPSFILE" 2>/dev/null)
    [ -n "$_fps" ] && { CARPLAY_FPS="$_fps"; export CARPLAY_FPS; }
fi

USE_SHIM=0
if [ -r "$SHIM" ]; then
    # 试加载：能跑通才用（防止 glibc 不兼容 / 文件损坏导致 carplay 起不来）
    if LD_PRELOAD="$SHIM" sh -c 'exit 0' 2>/dev/null; then
        USE_SHIM=1
    fi
fi

if [ "$USE_SHIM" = "1" ]; then
    exec env LD_PRELOAD="$SHIM" "$REAL" "$@"
else
    exec "$REAL" "$@"
fi
