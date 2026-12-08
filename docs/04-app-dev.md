# 04 · 交叉编译与自启动（阶段 3）

> 目标：编译出能在盒子上跑的程序，并让它开机自启。
> 目标 ABI（从固件里实测）：

```
ELF 32-bit LSB, ARM, EABI5, hard-float
interpreter: /lib/ld-linux-armhf.so.3
glibc:       GNU C Library (Buildroot) 2.27
kernel:      3.4.0
CPU:         ARMv7 + VFP（ARK1680，Cortex-A7 级）
```

---

## 1. 最省事的方案：静态链接

盒子上的 glibc 是 **2.27**（2018 年）。你在 Mac 上编出来的动态链接程序几乎必然
`GLIBC_2.34 not found`。两个办法：

| 方案 | 优点 | 缺点 |
|---|---|---|
| **静态链接**（推荐） | 不依赖盒子任何库，扔进去就跑 | 体积大（几 MB），不能用 Qt/DirectFB |
| 匹配的 sysroot | 能用盒子上的库 | 要拿到 2.27 的 toolchain，麻烦 |

先做静态的，够用再考虑别的。

---

## 2. 编译环境（docker，一条命令）

```bash
mkdir -p ~/carplay/src && cd ~/carplay/src
cat > hello.c <<'EOF'
#include <stdio.h>
#include <unistd.h>
int main(void){
    for(int i=0;i<3;i++){ printf("hello from carplay box: %d\n", i); sleep(1); }
    return 0;
}
EOF

docker run --rm --platform linux/amd64 -v "$PWD:/src" -w /src arm32v7/debian:buster \
  bash -c 'apt-get update -qq && apt-get install -y -qq gcc-arm-linux-gnueabihf >/dev/null && \
           arm-linux-gnueabihf-gcc -O2 -static -o hello hello.c'

file hello
# 期望：ELF 32-bit LSB executable, ARM, EABI5, statically linked
```

> 想用 C++ 就加 `g++-arm-linux-gnueabihf`，同样 `-static`。
> 想用 musl（更小）：`apt install musl-tools` 之后用 `arm-linux-gnueabihf-musl-gcc`（需要配 sysroot），
> 或者直接用 `zig cc -target arm-linux-musleabihf`（如果你装了 zig）。

---

## 3. 传到盒子上

三种都行，看你现在有什么通道：

```sh
# A. 串口 + base64（最原始但一定可用）
base64 -i hello | pbcopy      # Mac 上复制
# 盒子里：
echo '<粘贴>' | base64 -d > /data/hello && chmod +x /data/hello

# B. ftpd（盒子开 /data 下的 ftp）
/usr/sbin/ftpd -w /data &
# Mac: ftp 192.168.42.2  (或 192.168.43.1)   anonymous 登录，put hello

# C. 如果盒子能挂 U 盘
mkdir -p /mnt/usb && mount /dev/sda1 /mnt/usb && cp /mnt/usb/hello /data/
```

跑起来：

```sh
/data/hello
```

---

## 4. 自启动（可靠写法）

`/etc/profile` 会被 **反复执行**（`::respawn` 的 shell 重启时），所以必须加锁：

**`/data/autostart.sh`**
```sh
#!/bin/sh
# 防重复：respawn 的 shell 会多次触发 profile
[ -e /tmp/.autostart.done ] && exit 0
touch /tmp/.autostart.done

# 等系统就绪（可选）
sleep 3

# 你的程序
/data/myapp >> /tmp/myapp.log 2>&1 &
```

**`/etc/profile` 末尾**（只加一行）：
```sh
[ -x /data/autostart.sh ] && /data/autostart.sh &
```

日志写 `/tmp`（ramfs，内存文件系统），**不要写 `/data`**——NAND 有寿命，别拿来当日志盘。

---

## 5. 能做什么 / 不能做什么

**容易做的**

- 后台守护进程：网络服务、定时任务、状态采集
- 读写 `/dev/ttyHS0` 与 MCU 通信（协议需要自己抓包逆向，`/usr/bin/MsnCoreApp` 未 strip，有符号可参考）
- 蓝牙控制（`blueware`、`btmgmt`、`hcitool` 之类可能在 busybox 里）
- 录音/放音（`arecord` / `aplay` 已存在，ALSA 已配好）
- 文件服务、OTA、日志上传（有 WiFi 时）
- 用 `devmem` 直接读写寄存器（`/dev/mem`，root 可用）——做实验很方便

**不容易做的**

- **给 UI 加控件**：界面是 Qt 4.7.4 + DirectFB，要交叉编译整套 Qt，成本高
- **替换 CarPlay 协议栈**：不要碰（MFi 认证，法律风险）
- **改 MCU 行为**：MCU 固件 AES 加密，且管车身，风险高

---

## 6. 调试技巧

```sh
# 看进程树 / 线程
ps -ef; cat /proc/<pid>/status

# 看谁在占串口
ls -l /proc/*/fd 2>/dev/null | grep ttyHS0

# 抓 MCU 通讯（如果盒子有 strace 就更好；没有可以用 cat 直接读）
cat /dev/ttyHS0 | hexdump -C

# 直接看寄存器/内存
devmem 0x00000000 32

# 让 UI 重启（改完东西不用重启整机）
killall MsnCoreApp; . /etc/profile
```

---

## 7. 一个最小但有用的例子：把盒子变成可远程调试的节点

`/data/autostart.sh`：
```sh
#!/bin/sh
[ -e /tmp/.done ] && exit 0
touch /tmp/.done
sleep 3
ifconfig usb0 192.168.42.2 netmask 255.255.255.0 up 2>/dev/null
/usr/sbin/telnetd -l /bin/sh
```
配合 `/etc/profile` 里那一行，以后每次上车通电，笔记本插上就能 `telnet 192.168.42.2`。
（记得这是**免密 root**，别把盒子接到不可信网络。）
