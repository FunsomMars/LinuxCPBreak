#!/usr/bin/env bash
# build_image.sh — 解包 → 打补丁 → 重打包，全程在 Linux 容器里以 root 完成
#
#   用法: ./build_image.sh <固件包目录> <输出目录> [补丁脚本]
#
# 为什么必须在容器里做：
#   ubi_reader 的 _set_file_perms() 是「先 os.chown 再 os.chmod」。
#   在 macOS 上非 root 无法 chown 到 0:0，chown 抛异常后 chmod 被整段跳过，
#   解出来的树会丢掉全部可执行位（实测 /bin/busybox 变 -rw-r--r--）。
#   拿这种树重打包，刷进去就是一块起不来的砖。
#
# 产出: <输出目录>/rootfs.img（可直接替换进原厂升级包）

set -euo pipefail

PKG=${1:?用法: build_image.sh <固件包目录> <输出目录> [补丁脚本]}
OUT=${2:?用法: build_image.sh <固件包目录> <输出目录> [补丁脚本]}

[[ -f "$PKG/rootfs.img" ]] || { echo "错误: $PKG 下没有 rootfs.img" >&2; exit 1; }
PKG=$(cd "$PKG" && pwd)
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
PATCHFILE=${3:-$HERE/patch-honda-debug.sh}
[[ -f "$PATCHFILE" ]] || { echo "错误: 找不到补丁 $PATCHFILE" >&2; exit 1; }
PATCHFILE=$(cd "$(dirname "$PATCHFILE")" && pwd)/$(basename "$PATCHFILE")

# 参数（从镜像实测）：page 2048 / LEB 126976 / PEB 131072
# 分区 106MB -> 最多 848 个 PEB，-c 用 848 让 autoresize 能撑满

# 构建环境镜像：默认用本地缓存的 carplay-builder:1（离线、秒级启动）
# 首次使用会自动构建一次；可用环境变量覆盖
BUILDER_IMAGE="${CARPLAY_BUILDER_IMAGE:-carplay-builder:1}"
if ! docker image inspect "$BUILDER_IMAGE" >/dev/null 2>&1; then
    echo "==> 首次构建：生成本地构建镜像 $BUILDER_IMAGE（仅此一次需要联网）"
    docker build -t "$BUILDER_IMAGE" -f "$HERE/Dockerfile.builder" "$HERE" >/dev/null
fi

echo "==> 容器内构建（解包 / 打补丁 / 重打包）  使用镜像: $BUILDER_IMAGE"
docker run --rm --platform linux/arm64 \
  -v "$PKG:/pkg:ro" \
  -v "$OUT:/out" \
  -v "$HERE:/patch:ro" \
  -v "$PATCHFILE:/patch.sh:ro" \
  "$BUILDER_IMAGE" bash -euc '
    echo "--- 解包"
    rm -rf /work && mkdir -p /work
    ubireader_extract_files -k -o /work /pkg/rootfs.img >/dev/null 2>&1 || true
    ROOT=$(find /work -maxdepth 2 -type d -name rootfs | head -1)
    [ -n "$ROOT" ] || { echo "解包失败"; exit 1; }
    echo "    ROOT=$ROOT"

    # 关键自检：可执行位必须还在
    EXEC=$(find "$ROOT" -type f -perm -u+x | wc -l)
    echo "    可执行文件数: $EXEC"
    [ "$EXEC" -gt 200 ] || { echo "!! 可执行位丢失，拒绝继续（这就是会变砖的树）"; exit 1; }

    echo "--- 打补丁"
    ROOT="$ROOT" sh /patch.sh

    echo "--- 重打包"
    chown -R 0:0 "$ROOT"
    mkfs.ubifs -x lzo -m 2048 -e 126976 -c 848 -r "$ROOT" -o /work/rootfs.ubifs >/dev/null
    echo "    ubifs: $(stat -c%s /work/rootfs.ubifs) bytes"
    printf "[ubifs]\nmode=ubi\nvol_id=0\nvol_type=dynamic\nvol_name=rootfs\nvol_flags=autoresize\nimage=/work/rootfs.ubifs\n" > /work/ubinize.cfg
    ubinize -o /out/rootfs.img -m 2048 -p 131072 -s 2048 /work/ubinize.cfg 2>&1 | grep -E "LEB|PEB|autoresize|done" | sed "s/^/    /"

    echo "--- 回读校验"
    rm -rf /work2 && mkdir -p /work2
    ubireader_extract_files -k -o /work2 /out/rootfs.img >/dev/null 2>&1 || true
    R2=$(find /work2 -maxdepth 2 -type d -name rootfs | head -1)
    echo "    回读可执行文件数: $(find "$R2" -type f -perm -u+x | wc -l)"
    ls -l "$R2/bin/busybox" "$R2/usr/bin/shellsrv" 2>/dev/null | sed "s/^/    /"
    echo "    profile 尾部:"
    tail -6 "$R2/etc/profile" | sed "s/^/      /"
  '

echo
echo "==> 产出: $OUT/rootfs.img ($(stat -f%z "$OUT/rootfs.img" 2>/dev/null || stat -c%s "$OUT/rootfs.img") bytes)"
"$HERE/.venv-ubi/bin/ubireader_display_info" "$OUT/rootfs.img" 2>/dev/null | sed -n '1,8p' || true
