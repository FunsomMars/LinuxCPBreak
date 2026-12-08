#!/usr/bin/env bash
# ubirepack.sh — 把 rootfs 文件树重新打包成盒子能刷的 UBI 镜像
#
#   用法: ./ubirepack.sh <rootfs 文件树> <输出 rootfs.img>
#
# 参数来自实测（Box-C213/C211 平台，ARK1680 NAND）：
#   page/min-io = 2048     LEB = 126976     PEB = 131072     max LEBs = 736
#   卷名 rootfs, dynamic, autoresize（首次挂载自动撑满 106MB 分区）
#
# 依赖: docker（用 alpine + mtd-utils，不污染 macOS）

set -euo pipefail

SRC=${1:?用法: ubirepack.sh <rootfs 文件树> <输出 rootfs.img>}
OUT=${2:?用法: ubirepack.sh <rootfs 文件树> <输出 rootfs.img>}

[[ -d "$SRC" ]] || { echo "找不到目录 $SRC" >&2; exit 1; }
SRC=$(cd "$SRC" && pwd)
mkdir -p "$(dirname "$OUT")"
OUTDIR=$(cd "$(dirname "$OUT")" && pwd)
OUTNAME=$(basename "$OUT")

# 安全检查：必须看起来像一个 Linux 根文件系统
for d in bin etc usr lib; do
  [[ -d "$SRC/$d" ]] || { echo "错误: $SRC 下缺少 /$d，这不像 rootfs" >&2; exit 1; }
done

command -v docker >/dev/null || { echo "需要 docker（mtd-utils 在容器里跑）" >&2; exit 1; }

echo "==> 打包 $SRC  ->  $OUTDIR/$OUTNAME"
docker run --rm --platform linux/amd64 \
  -v "$SRC:/src:ro" -v "$OUTDIR:/out" \
  alpine:3.20 sh -euc '
    apk add --no-cache mtd-utils >/dev/null 2>&1
    mkfs.ubifs -x zlib -m 2048 -e 126976 -c 736 -r /src -o /tmp/rootfs.ubifs
    echo "    ubifs: $(stat -c%s /tmp/rootfs.ubifs) bytes"
    printf "[ubifs]\nmode=ubi\nvol_id=0\nvol_type=dynamic\nvol_name=rootfs\nvol_flags=autoresize\nimage=/tmp/rootfs.ubifs\n" > /tmp/ubinize.cfg
    ubinize -o "/out/'"$OUTNAME"'" -m 2048 -p 131072 -s 2048 -v /tmp/ubinize.cfg 2>&1 | sed "s/^/    /"
  '

echo
echo "==> 产出: $OUTDIR/$OUTNAME ($(stat -f%z "$OUTDIR/$OUTNAME") bytes)"
echo "==> 建议校验（应显示 LEB 126976 / PEB 131072 / Volume rootfs）："

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
VENV="$HERE/.venv-ubi"
if [[ -x "$VENV/bin/ubireader_display_info" ]]; then
  "$VENV/bin/ubireader_display_info" "$OUTDIR/$OUTNAME" | sed -n '1,20p'
else
  echo "    (运行一次 ubiextract.sh 后会装好 ubi_reader，即可自动校验)"
fi
