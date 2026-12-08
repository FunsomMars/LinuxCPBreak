#!/bin/bash
# png2jpg.sh — 把目录里的 PNG 批量转成 JPG（盒子的图片应用只支持 JPG）
# 用法: ./png2jpg.sh <目录>
set -e
DIR=${1:?用法: png2jpg.sh <目录>}
cd "$DIR"
n=0
for f in *.png *.PNG; do
    [ -e "$f" ] || continue
    out="${f%.*}.jpg"
    sips -s format jpeg -s formatOptions 92 "$f" --out "$out" >/dev/null 2>&1 \
      && { echo "  $f -> $out"; n=$((n+1)); }
done
echo "完成，共转换 $n 个文件（原 PNG 保留，可自行删除）"
