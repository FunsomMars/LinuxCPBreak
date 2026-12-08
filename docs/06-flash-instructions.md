# 06 · 刷机操作单（本田 22 款 10.5 代雅阁/英仕派 10.25" · Box-C213）

> 目标：**不拆机**，一次 U 盘刷入，之后连上盒子热点就能拿到 root shell。
> 已构建并校验完成，文件在 `out/usb/`。

---

## 0. 这个镜像改了什么

只改了 `rootfs.img`，并且只改了 `/etc/profile` 末尾 + 新增一个二进制：

```
/etc/profile          末尾追加一段（原文完整保留，另存为 /etc/profile.orig）
/usr/bin/shellsrv     新增，473 KB 静态 ARM 程序，原始 TCP + pty shell
```

其余 2209 个文件的大小/权限/内容与原厂镜像**逐条比对一致**（见 `docs/07-build-log.md`）。

追加的内容做四件事：

| 动作 | 作用 |
|---|---|
| 补 `/dev/null`、`/dev/zero` | mdev 已建则跳过，缺了自愈 |
| `mount -t devpts devpts /dev/pts` | rcS 原本没挂，不挂 telnetd 拿不到 pty（会直接失败） |
| 补 `/dev/ptmx` | 没有它 telnetd/shellsrv 都拿不到 pty（实测表现为 connection reset） |
| `telnetd -l /bin/sh` | 通道 1：`telnet 192.168.43.1:23`，免登录 root |
| `shellsrv 2323` | 通道 2：`nc 192.168.43.1 2323`，不依赖 busybox 编译选项 |
| `ftpd -w /data` | 通道 3：ftp 往 `/data` 传文件 |
| `ifconfig usb0 192.168.42.2` | 备用：USB 网卡通道 |
| `date > /data/rooted.txt` | 刷机成功标记，用来确认新固件真的生效了 |

**没动**：UI、CarPlay 栈、MCU、引导器、`arkdata.ini`、车型配置。屏幕显示和原来完全一样。

---

## 1. 网络参数（来自固件 `/etc/hostapd/hostapd.conf`）

```
SSID       : carplay_wifi
密码       : 88888888
加密       : WPA2-PSK (CCMP)
盒子 IP    : 192.168.43.1
DHCP 范围  : 192.168.43.20 ~ .254
```

> 这是厂商写死的值，不是每台随机生成——所以你笔记本可以直接连。

---

## 2. 做 U 盘（关键要求）

| 要求 | 说明 |
|---|---|
| 容量 | **≤ 32 GB，USB 2.0** 最稳（官方说很挑盘） |
| 文件系统 | FAT32 |
| 分区表 | **MBR**，不能 GPT |
| 文件位置 | 全部在**根目录**，不能套文件夹 |

```bash
# 1) 找到 U 盘（务必确认盘符！）
diskutil list

# 2) 格式化成 FAT32 + MBR
diskutil eraseDisk MS-DOS "CARPLAY" MBR /dev/disk4

# 3) 先拷引导器（厂商明确要求先拷 ARKSDLDR.bin）
cp out/usb/ARKSDLDR.bin /Volumes/CARPLAY/

# 4) 再拷其余全部
cp -R out/usb/. /Volumes/CARPLAY/

# 5) 校验
shasum -a 256 /Volumes/CARPLAY/rootfs.img
#   应为 114c667611baa204a69a9b85c90241f25496354f52439b4139ec2d22b9f26d84

sync
diskutil eject /dev/disk4
```

**同时准备第二个 U 盘放原厂包**（`fw/honda/…` 目录，原样拷贝），万一要回滚。

---

## 3. 车上操作

1. **完全断电**（熄火、锁车、等 1~2 分钟，让盒子真正掉电——不是待机）。
2. U 盘插到**盒子的 CarPlay USB 口**（就是平时插手机那根线）。
3. 上电 / ACC ON。
4. 屏幕可能出现升级提示（"有新文件，是否升级"，倒计时自动确认；也可能什么都不显示直接刷）。
5. 等 **2~3 分钟**，中途**不要拔 U 盘、不要断电**。
6. 出现"升级成功"或回到正常界面后，**先拔 U 盘，再重启**。

> 反复刷的风险：厂商文档明确说刷完要先拔盘再重启，否则会再刷一遍。第二遍本身无害，但没必要。

---

## 4. 验证（在车里，用笔记本或手机）

### 4.1 连热点

```
SSID: carplay_wifi   密码: 88888888
```

笔记本连上后应拿到 `192.168.43.x`。

### 4.2 拿 shell

```bash
# 先试通道 2（最稳，原始 TCP）
nc 192.168.43.1 2323
# 出现提示符后：
id        # 期望 uid=0(root)
```

```bash
# 通道 1
telnet 192.168.43.1
```

连上后先确认刷机真的生效：

```sh
cat /data/rooted.txt        # 有今天的日期 = 新固件已运行
ls -l /usr/bin/shellsrv     # 存在
ps | grep -E 'telnetd|shellsrv|ftpd'
```

### 4.3 传文件

```bash
# 盒子上（如果是第一个连上的 shell，ftp 已经在跑）
# Mac 上：
ftp 192.168.43.1     # 匿名登录，直接 put
```

---

## 5. 如果连不上

| 现象 | 原因 / 处理 |
|---|---|
| 热点搜不到 | 盒子没上电 / 无线 CarPlay 未启用；用手机确认日常能连上 |
| 能连热点，23 和 2323 都不通 | 固件没刷进去（还是旧系统）→ 看 `docs/07` 排查，重刷 |
| 2323 通但 23 不通 | 正常，busybox telnetd 的 `-l` 未必编译进去了；用 2323 即可 |
| 屏幕黑 / 不启动 | rootfs 刷坏了 → 插**原厂包 U 盘**重刷（bootloader 不受影响） |
| 界面正常但没网 | 我们的钩子没执行（profile 被覆盖？）→ 检查 `/data/rooted.txt` |

---

## 6. 安全提醒

刷完后这台车就是一个**免密 root 的 Linux 主机**：

- 热点密码是公开的固定值（`88888888`），附近的人理论上能连上。
- 建议后续把附件的 `telnetd` 去掉，只保留 `shellsrv` 绑定到 `usb0`，或者给 shell 加一层密码。
- **不要**把盒子接到不可信网络，也不要在车里做端口转发。

这些都可以在拿到 shell 后随时调整 —— 因为现在你能改 `/etc/profile` 了（`mount -o remount,rw /`）。

---

## 7. 回滚

```sh
mount -o remount,rw /
cp /etc/profile.orig /etc/profile
rm -f /usr/bin/shellsrv
sync
reboot
```

或者直接插原厂包 U 盘重刷（更彻底，推荐）。
