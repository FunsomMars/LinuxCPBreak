#!/bin/sh
# /usr/bin/MsnCoreApp —— 雷达关闭 + 全量记录版（原程序 MsnCoreApp.real）
REAL=/usr/bin/MsnCoreApp.real
LOG=/usr/lib/mcuwatch.so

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
