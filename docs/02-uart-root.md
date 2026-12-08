# 02 · 串口拿 root（阶段 1）

> 目标：15 分钟内拿到 `#` 提示符。
> 原理：`/etc/inittab` 在 `ttyS0`（= `/dev/console`，bootargs 指定）上 respawn 了一个**登录 shell**，
> 且没有 getty/login 拦着。所以串口接上、上电，落到提示符就是 root。

---

## 1. 准备

| 东西 | 说明 |
|---|---|
| USB-TTL 模块 | **必须 3.3V 电平**。CH340 / CP2102 / FT232 都行。很多模块有 3.3V/5V 跳线，**拨到 3.3V** |
| 线 | 杜邦线母头，或测试钩（SOIC 夹），或直接焊 |
| 软件 | macOS：`screen /dev/tty.usbserial-* 115200`；或 `minicom`、`picocom` |
| 可选 | 万用表（找 GND）、放大镜 |

⚠️ **只接三根：GND、TX、RX。不要接 VCC（3.3V/5V）**。盒子自己有电，外供电可能倒灌。

---

## 2. 找 UART 引脚

板上通常有一组 **3~4 个未焊接的圆孔/焊盘**，丝印可能是：

```
DEBUG  /  UART0  /  UART1  /  CON  /  J1  /  TP1~TP4
GND  TX  RX  (3V3)
```

找不到丝印时，按这个顺序找：

1. **GND**：万用表蜂鸣档，一表笔对 USB 外壳/屏蔽罩，另一表笔扫焊盘，通的就是 GND（通常 1~2 个）。
2. **TX**（盒子→你）：上电瞬间用万用表电压档测，**会从 0V 跳到 ~3.3V 并抖动**的那个就是。
   更可靠的办法：先把 USB-TTL 的 RX 接到候选脚上，`screen` 打开，上电看有没有乱码/日志出来。
3. **RX**（你→盒子）：剩下的那个。这时**不要**急着接，先只接 GND + TX 看日志，确认能收到再说。

**避坑**：
- 板上还有一路 **MCU 的 UART**（`/dev/ttyHS0`，高速串口，接车身 MCU）。**别接那一路**，
  接错轻则无输出，重则干扰 MCU 通讯导致仪表报错。
- 认准主控附近（ARK1680 芯片旁边）的那组，一般是 4 个孔一排。

---

## 3. 接线上电

```
USB-TTL GND  ──── 盒子 GND
USB-TTL RX   ──── 盒子 TX      (交叉)
USB-TTL TX   ──── 盒子 RX      (交叉)
USB-TTL VCC  ──── 悬空
```

打开串口：

```bash
ls /dev/tty.usb*                     # 找到设备名
screen /dev/tty.usbserial-1420 115200 8N1
```

macOS 上退出 `screen`：`Ctrl-A` 然后 `K`，再按 `y`。

然后给盒子上电（或按复位）。正常你会看到 S-Loader → U-Boot → 内核日志一路刷过去，
最后停在一个 `#` 提示符（界面同时在车机屏幕上正常显示）。

---

## 4. 首次进入：先别急着改东西

```sh
# 1) 我是谁、跑在哪
id
uname -a
cat /proc/cmdline
cat /etc/version
cat /proc/mtd
cat /proc/partitions

# 2) 应用状态
ps
ps | grep -E 'MsnCoreApp|carplay|usbmuxd'

# 3) 存储挂载
mount
df -h
ls -l /data

# 4) 备份关键配置（放 /data，断电不丢）
mkdir -p /data/backup
cp -a /etc /data/backup/etc.orig
cp -a /msnprofile /data/backup/msnprofile.orig
fw_printenv > /data/backup/uboot-env.txt
cat /proc/mtd > /data/backup/mtd.txt

# 5) 记下 UBI 几何，重打包时要用
cat /proc/mtd          # 看 rootfs 分区大小
ubinfo -a              # 如果存在
```

**如果只看到日志、没有提示符**：按一下回车。还是没有，`Ctrl-C` 打断（有时 UI 抢了终端），
或者输入 `exit` 让 init 重新 respawn 一个 shell。

**如果提示符出来的同时屏幕没画面**：说明你抢在了 profile 之前，执行一次：

```sh
. /etc/profile
```

界面就会起来（`MsnCoreApp -qws &` 在 profile 末尾）。

---

## 5. 网络化（阶段 2：以后免拆机）

盒子启动时已经把 USB 切到 otg 并 `ifconfig usb0 up`（`/etc/switchotg.sh`），
`g_ncm.ko` 也已加载——所以盒子本身就能当一张 USB 网卡。

### 5.1 走 USB（需要盒子 USB 口接到电脑）

```sh
ifconfig usb0 192.168.42.2 netmask 255.255.255.0 up
/usr/sbin/telnetd -l /bin/sh
```

电脑侧：
- **Linux**：会自动出现 `usb0`/`enx*`，配 `192.168.42.1/24`，`telnet 192.168.42.2` 直接进。
- **macOS**：大概率认不出这个 gadget（VID:PID `0525:a4a1`，没有通用 NCM 驱动）。
  所以要么用 Linux 机器/树莓派，要么走 WiFi（下面）。

### 5.2 走 WiFi（如果有无线 CarPlay）

盒子会开热点，自己是 `192.168.43.1`，DHCP 发 `192.168.43.20+`。
用笔记本连上那个热点（SSID 通常带 `Ksmart` / `CarPlay`，配对码 `0000`），然后：

```sh
# 在盒子上（串口里）执行
telnetd -l /bin/sh
# 顺带把 ftp 也开了，方便传文件
/usr/sbin/ftpd -w /data &
```

笔记本上 `telnet 192.168.43.1` 即可。

> ⚠️ 注意：把 `telnetd` 常开等于在车里开了个免密 root 后门。建议只在调试时开，
> 或者绑定 `usb0` 而不是 `wlan0`，且**不要**让它跟车机网络桥接。

---

## 6. 持久化（关键一步）

`/` 是 `rootwait ro` 挂载的，但 **UBIFS 支持重新挂载为读写**，改完就是永久的。

```sh
mount -o remount,rw /
cp /etc/profile /etc/profile.orig          # 备份一次

cat >> /etc/profile <<'EOF'

# ---- custom autostart (added by me) ----
[ -x /data/autostart.sh ] && /data/autostart.sh &
EOF

sync
mount -o remount,ro /
```

`/data` 是独立分区（mtd7，6 MB，`mount -o sync`），**放这里的文件断电不丢**，且不占 rootfs。
把你的守护进程、脚本、二进制都放 `/data`，用 `/data/autostart.sh` 统一拉起：

```sh
cat > /data/autostart.sh <<'EOF'
#!/bin/sh
# 只跑一次，避免 respawn 的 shell 重复拉起
[ -e /tmp/.autostart.lock ] && exit 0
touch /tmp/.autostart.lock

# 网络（按需）
# ifconfig usb0 192.168.42.2 netmask 255.255.255.0 up
# /usr/sbin/telnetd -l /bin/sh

# 你的程序
# /data/myapp >> /data/myapp.log 2>&1 &
EOF
chmod +x /data/autostart.sh
```

> 为什么加锁：`::respawn` 会在 shell 退出时重启它，`/etc/profile` 会被反复执行。

---

## 7. 回滚

```sh
mount -o remount,rw /
cp /etc/profile.orig /etc/profile
sync; mount -o remount,ro /
reboot
```

如果改坏了导致起不来：串口还在，S-Loader 阶段也能进（U-Boot `bootdelay=0`，但你可以
在串口里开机瞬间按住某个键……不一定好使）。**最稳的救砖是阶段 4 的 U 盘刷机**。

---

## 8. 常见问题

| 现象 | 原因 / 处理 |
|---|---|
| 串口全无输出 | TX/RX 接反、没共地、波特率不对、接到了 MCU 那路 |
| 一堆乱码 | 波特率错（试 57600 / 921600），或电平是 1.8V（需要电平转换） |
| 有日志无提示符 | 回车；`Ctrl-C`；或 shell 已被 UI 占用——执行 `. /etc/profile` |
| 提示符是 `$` 不是 `#` | 你落在了非 root 的 shell（`su` 或看 `id`） |
| 输入没回显 | 串口软件的 local echo 问题，或 shell 在跑前台程序（Ctrl-C） |
| 屏幕黑但串口正常 | UI 没起来：`. /etc/profile` 或 `MsnCoreApp -qws &` |
