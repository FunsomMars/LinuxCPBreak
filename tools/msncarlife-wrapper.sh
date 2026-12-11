#!/bin/sh
# /usr/bin/msncarlife —— 包装脚本（原程序为 msncarlife.real）
#
# 与 carplay 同款处理：只在 CarLife/OPPO互联 进程里注入 vsync 垫片。
# 实测 msncarlife 自己调用 arkapi_show_fb 翻页，且虽然导入了
# arkapi_wait_for_vsync 却没有在翻页前调用 —— 所以同样会出现未同步翻页。
REAL=/usr/bin/msncarlife.real
SHIM=/usr/lib/vsyncshim.so

USE=0
if [ -r "$SHIM" ]; then
    if LD_PRELOAD="$SHIM" sh -c 'exit 0' 2>/dev/null; then
        USE=1
    fi
fi

if [ "$USE" = "1" ]; then
    exec env LD_PRELOAD="$SHIM" "$REAL" "$@"
else
    exec "$REAL" "$@"
fi
