#!/bin/sh
# patch-v4.sh —— 在 v2 全部修复的基础上，加入 vsync 垫片（消除撕裂）
set -e
R="${ROOT:?ROOT 未设置}"
export ROOT="$R"

echo "########## 阶段 1/2：v2 补丁（触摸滤波 / 音频默认 / 图片卡片 / 版本号）##########"
sh /patch/patch-v2.sh

echo "########## 阶段 2/2：v4 补丁（vsync 垫片）##########"
cd "$R"

# --- 垫片放进 rootfs（刷机会重置 /data，不能放那里）---
[ -f /patch/vsyncshim-armhf.so ] || { echo "!! 缺少 vsyncshim-armhf.so"; exit 1; }
cp /patch/vsyncshim-armhf.so usr/lib/vsyncshim.so
chmod 755 usr/lib/vsyncshim.so
echo "  已放入 usr/lib/vsyncshim.so ($(wc -c < usr/lib/vsyncshim.so) 字节)"

# --- 安全检查：垫片不得要求高于 2.27 的 glibc ---
if strings usr/lib/vsyncshim.so 2>/dev/null | grep -qE 'GLIBC_2\.(3[0-9]|[4-9][0-9])'; then
    echo "!! 垫片要求过高的 GLIBC，中止（会导致整机起不来）"
    strings usr/lib/vsyncshim.so | grep GLIBC_ | sort -u
    exit 1
fi
echo "  垫片 glibc 要求: $(strings usr/lib/vsyncshim.so | grep -oE 'GLIBC_2\.[0-9]+' | sort -u | tr '\n' ' ')"

# --- 备份原 carplay 二进制，安装包装脚本 ---
[ -f usr/bin/carplay ] || { echo "!! 找不到 usr/bin/carplay"; exit 1; }
if [ ! -f usr/bin/carplay.real ]; then
    cp usr/bin/carplay usr/bin/carplay.real
    chmod 755 usr/bin/carplay.real
    echo "  原二进制 → usr/bin/carplay.real"
fi
cp /patch/carplay-wrapper-release.sh usr/bin/carplay
chmod 755 usr/bin/carplay

# --- 校验 ---
if ! sh -n usr/bin/carplay; then
    echo "!! 包装脚本语法错误，中止"; exit 1
fi
[ -s usr/bin/carplay.real ] || { echo "!! carplay.real 为空"; exit 1; }
echo "  carplay      = $(wc -c < usr/bin/carplay) 字节 (脚本)"
echo "  carplay.real = $(wc -c < usr/bin/carplay.real) 字节"

# --- CarLife / OPPO互联 进程同样需要 vsync 垫片 ---
if [ -f usr/bin/msncarlife ]; then
    if [ ! -f usr/bin/msncarlife.real ]; then
        cp usr/bin/msncarlife usr/bin/msncarlife.real
        chmod 755 usr/bin/msncarlife.real
        echo "  原 msncarlife → usr/bin/msncarlife.real"
    fi
    cp /patch/msncarlife-wrapper.sh usr/bin/msncarlife
    chmod 755 usr/bin/msncarlife
    sh -n usr/bin/msncarlife || { echo "!! msncarlife wrapper 语法错误"; exit 1; }
    echo "  msncarlife = $(wc -c < usr/bin/msncarlife) 字节 (脚本)"
fi

echo "########## v4 补丁完成 ##########"
