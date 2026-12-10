#!/bin/sh
dd if=/dev/mtd4 of=/tmp/m4.bak bs=4096 count=8 2>/dev/null
grep -aE '^\[|^[A-Za-z][A-Za-z0-9_]*=' /tmp/m4.bak > /data/ark.orig.ini
echo "备份行数: $(wc -l < /data/ark.orig.ini)"
echo "--- dithering 键 ---"
grep -ai dithering /data/ark.orig.ini || echo "(无此键)"
echo "--- 显示相关键 ---"
grep -anE '^\[|^(ScreenId|ScreenType|Format|RgbMode|interlace|TvoutType|FrameRate)=' /data/ark.orig.ini
