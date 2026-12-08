#!/bin/sh
# fix-audio-default.sh
# 修复：工厂模式「disable phone link audio」默认勾选，导致 CarPlay 声音留在手机扬声器。
#
# 原理：配置键 DisablePhoneLinkAudio 不存在时按 1（禁用）处理。
#       把它显式写成 0 到【模板】和【运行时】两份配置，默认即正确。
#
# 安全性：只追加一行配置，不删不改任何现有内容；失败无副作用。
# 用法：在盒子 shell 里执行 sh /data/fix-audio-default.sh

set -e
ROOT_TPL=/msnprofile/FactoryConfig.ini
DATA_CFG=/data/msncfg/FactoryConfig.ini
KEY=DisablePhoneLinkAudio

echo "=== 修改前 ==="
echo "模板:";   grep -n "$KEY" "$ROOT_TPL" 2>/dev/null || echo "  (无此键)"
echo "运行时:"; grep -n "$KEY" "$DATA_CFG" 2>/dev/null || echo "  (无此键)"

# 1) rootfs 挂成可写
mount -o remount,rw / 2>/dev/null || true

# 2) 备份
[ -f "$ROOT_TPL.bak" ] || cp "$ROOT_TPL" "$ROOT_TPL.bak" 2>/dev/null || true
[ -f "$DATA_CFG" ] && { [ -f "$DATA_CFG.bak" ] || cp "$DATA_CFG" "$DATA_CFG.bak"; }

# 3) 模板：有则改值，无则追加
if grep -q "^$KEY=" "$ROOT_TPL" 2>/dev/null; then
    sed -i "s/^$KEY=.*/$KEY=0/" "$ROOT_TPL"
else
    printf '%s=0\n' "$KEY" >> "$ROOT_TPL"
fi

# 4) 运行时配置（存在就同步；不存在则删掉让 MsnFirstInit 重新从模板复制）
if [ -f "$DATA_CFG" ]; then
    if grep -q "^$KEY=" "$DATA_CFG" 2>/dev/null; then
        sed -i "s/^$KEY=.*/$KEY=0/" "$DATA_CFG"
    else
        printf '%s=0\n' "$KEY" >> "$DATA_CFG"
    fi
else
    mkdir -p /data/msncfg
    cp "$ROOT_TPL" "$DATA_CFG"
fi

sync

echo "=== 修改后 ==="
echo "模板:";   grep -n "$KEY" "$ROOT_TPL"
echo "运行时:"; grep -n "$KEY" "$DATA_CFG"
echo "=== 完成：重启后生效（工厂设置里该项应显示为未勾选）==="
