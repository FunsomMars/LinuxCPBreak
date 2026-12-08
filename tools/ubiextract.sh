#!/usr/bin/env bash
# ubiextract.sh — 从盒子固件里解出 rootfs.img（UBI/UBIFS）的文件树
#
#   用法: ./ubiextract.sh <rootfs.img> <输出目录>
#
# 依赖: python3、docker（仅 repack 需要）
# 说明: ubi_reader 装在 tools/.venv-ubi 里，不污染系统 Python。

set -euo pipefail

IMG=${1:?用法: ubiextract.sh <rootfs.img> <输出目录>}
OUT=${2:?用法: ubiextract.sh <rootfs.img> <输出目录>}

[[ -f "$IMG" ]] || { echo "找不到 $IMG" >&2; exit 1; }
IMG=$(cd "$(dirname "$IMG")" && pwd)/$(basename "$IMG")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
VENV="$HERE/.venv-ubi"

if [[ ! -x "$VENV/bin/ubireader_extract_files" ]]; then
  echo "==> 首次运行：创建 venv 并安装 ubi_reader"
  python3 -m venv "$VENV"
  "$VENV/bin/pip" install --quiet --disable-pip-version-check ubi_reader
fi

echo "==> UBI 几何参数（重打包时必须一致，记下来）"
"$VENV/bin/ubireader_display_info" "$IMG" | sed -n '1,30p'

echo
echo "==> 解出文件树到 $OUT"
"$VENV/bin/ubireader_extract_files" -o "$OUT" "$IMG"

echo
echo "==> 完成。顶层目录："
find "$OUT" -maxdepth 2 -mindepth 2 -type d | head
echo
echo "提示: 解出的树里会有些符号链接因为指向绝对路径而在 macOS 上报警告，属正常。"
echo "     修改后请用 ubirepack.sh 重打包。"
