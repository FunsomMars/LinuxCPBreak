#!/bin/sh
set -e
cp /data/ark.orig.ini /data/ark_dither.ini
# 在 Format=7 之后插入 dithering=1（第 5 行前插入）
sed -i '5i dithering=1' /data/ark_dither.ini 2>/dev/null || sed -i '5i\
dithering=1' /data/ark_dither.ini
echo "--- 结果 ---"
grep -n 'dithering' /data/ark_dither.ini || echo "插入失败"
echo "行数: $(wc -l < /data/ark_dither.ini)  (原 147)"
echo "--- 前 8 行 ---"
sed -n '1,8p' /data/ark_dither.ini
sync
