#!/bin/sh
set -e
# 备份当前参数
dd if=/dev/mtd4 of=/tmp/m4.bak bs=4096 count=8 2>/dev/null
grep -aE '^\[|^[A-Za-z][A-Za-z0-9_]*=' /tmp/m4.bak > /data/ark.orig.ini
echo "当前备份: $(wc -l < /data/ark.orig.ini) 行"
grep -aE '^(LVDSCfg|dithering|CLKFreq|Format)=' /data/ark.orig.ini
# 生成新参数：只改 LVDSCfg
cp /data/ark.orig.ini /data/ark_lvds24.ini
sed -i 's/^LVDSCfg=.*/LVDSCfg=0x160FD/' /data/ark_lvds24.ini
echo "--- 新参数 ---"
grep -aE '^(LVDSCfg|dithering|CLKFreq|Format)=' /data/ark_lvds24.ini
echo "行数: $(wc -l < /data/ark_lvds24.ini)"
sync
