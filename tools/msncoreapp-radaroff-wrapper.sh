#!/bin/sh
# /usr/bin/MsnCoreApp —— 雷达显示关闭版（原程序为 MsnCoreApp.real）
# 只注入 radaroff.so：RadarDialog::checkAutoVisible 恒返回 0 → 雷达卡片永不自动显示。
REAL=/usr/bin/MsnCoreApp.real
LOG=/usr/lib/radaroff.so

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
