#!/bin/sh
# patch-honda-debug.sh — 在 rootfs 树里植入"刷完即可远程 root"的钩子
#
# 由 build_image.sh 在 Linux 容器内以 root 调用，环境变量 ROOT = 解出来的根目录。
# 只做三件事：挂 devpts、开两个 shell 通道、留一个成功标记。不动 UI、不动 MCU。

R="${ROOT:?ROOT 未设置}"
cd "$R" || exit 1

# 备份原 profile（刷坏了还能从串口换回来）
[ -f etc/profile.orig ] || cp etc/profile etc/profile.orig

# 兜底 shell 服务端（静态 ARM，不依赖 busybox 编译选项）
if [ -f /patch/shellsrv ]; then
    cp /patch/shellsrv usr/bin/shellsrv
    chmod 755 usr/bin/shellsrv
    echo "    已植入 usr/bin/shellsrv"
fi

cat >> etc/profile <<'EOF'

# ===== owner debug access (added) =====
# 设备节点自愈必须在父 shell 做：下面的子 shell 是并发执行的，放里面会有竞态
[ -c /dev/null ] || mknod /dev/null c 1 3
[ -c /dev/zero ] || mknod /dev/zero c 1 5
# rcS 没有挂 devpts，不挂的话 telnetd 拿不到 pty 会直接失败
mkdir -p /dev/pts
mount -t devpts devpts /dev/pts 2>/dev/null
# mdev 不一定建 ptmx；没有它 telnetd/shellsrv 都拿不到 pty（实测 connection reset）
[ -e /dev/ptmx ] || { ln -s pts/ptmx /dev/ptmx 2>/dev/null || mknod /dev/ptmx c 5 2 2>/dev/null; }
# 服务全部放子 shell 后台：shellsrv 是前台 server 循环，不 background 会把 profile 卡死
(
  /usr/sbin/telnetd -l /bin/sh 2>/dev/null     # 通道 1: 23
  /usr/sbin/ftpd -w /data 2>/dev/null          # 通道 3: 21, 只开放 /data
  [ -x /usr/bin/shellsrv ] && exec /usr/bin/shellsrv 2323 2>/dev/null   # 通道 2: 2323
) &
# 备用通道：USB 网卡（g_ncm 已加载），PC 侧可配 192.168.42.1/24
( sleep 10; ifconfig usb0 192.168.42.2 netmask 255.255.255.0 up 2>/dev/null ) &
# 刷机成功标记（前台，确保一定执行）
date > /data/rooted.txt 2>/dev/null
# ===== end owner debug access =====
EOF

# 语法自检：profile 出错会导致开机没有界面
if ! sh -n etc/profile; then
    echo "!! /etc/profile 语法错误，中止"
    exit 1
fi
echo "    profile 语法 OK"
