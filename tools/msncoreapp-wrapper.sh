#!/bin/sh
# /usr/bin/MsnCoreApp —— 包装脚本（原程序为 MsnCoreApp.real）
#
# 仅在诊断时注入只读日志垫片 /usr/lib/msnlog.so（记录对 /media 的访问）。
# 自愈：垫片不存在或加载失败 → 直接透传，保证主界面一定能起。
REAL=/usr/bin/MsnCoreApp.real
LOG=/usr/lib/msnlog.so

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
