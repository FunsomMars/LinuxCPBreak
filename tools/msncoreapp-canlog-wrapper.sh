#!/bin/sh
# /usr/bin/MsnCoreApp —— 诊断包装（原程序为 MsnCoreApp.real）
# 仅注入 CAN 记录垫片 /usr/lib/canlog.so；加载失败自动透传，保证主界面能起。
REAL=/usr/bin/MsnCoreApp.real
LOG=/usr/lib/canlog.so

USE=0
if [ -r "$LOG" ]; then
    if LD_PRELOAD="$LOG" sh -c 'exit 0' 2>/dev/null; then
        USE=1
    fi
fi

if [ "$USE" = "1" ]; then
    exec env LD_PRELOAD="$LOG" "$REAL" "$@"
else
    exec "$REAL" "$@"
fi
