# 车机 CarPlay 盒子（Box-C213 / KSmart 系）改造笔记

> 目标：在这台加装盒子上拿到完整权限，并能长期跑自己写的程序。
> 结论：**这不需要"破解"，固件本身就没上锁**——缺的只是一条能进去的通道。

**当前状态（2026-12-06）：✅ 已恢复 + 带完整 root**
- 事故（LD_PRELOAD 不兼容 .so 写进 profile）已通过「U-Boot 空格窗口 + 擦 userdata + WiFi 清理」三段式解决，全程未拆串口 RX
- 现有能力：`nc 192.168.43.1 2323` root shell、串口 TX 看日志、tftp 上传、热点
- 硬件全档案：docs/14（含 ball map、球 C3 三层身份、userdata 擦除救援法）

---

## TL;DR

| 项目 | 结论 |
|---|---|
| 主控 | **开阳电子 ARK1680 系列**（车规 ARM SoC），不是 Allwinner / Rockchip |
| 系统 | Linux **3.4.0** + BusyBox + Qt 4.7.4 / DirectFB，glibc 2.27（Buildroot） |
| 存储 | NAND，**UBI / UBIFS** 分区（rootfs 106 MB、userdata 6 MB） |
| 固件保护 | **无签名、无加密**。`rootfs.img` 是明文 UBI 镜像 |
| 现有后门 | `/etc/inittab` 里 `::respawn:-/bin/sh`，控制台 = `ttyS0` @115200 → **免密 root** |
| 车控 | 独立 MCU（你机器上 `HONDA23 0112 BT172`），走 `/dev/ttyHS0` |
| 蓝牙 | FSC-BT825B（Feasycom 模块，串口 AT/透传） |
| WiFi | 有（`wlan0` = 192.168.43.1，`udhcpd` 发 43.20-254，无线 CarPlay 用） |
| CarPlay 栈 | `usbmuxd` + `carplay` + `MsnCoreApp`（Qt 界面，未 strip、带 debug_info） |

**三条路，按性价比排序：**

| # | 路径 | 需要什么 | 得到什么 | 风险 |
|---|---|---|---|---|
| **A** | UART 串口 `ttyS0` | 拆机 + 3.3V USB-TTL | **免密 root shell**，立刻 | 极低 |
| **B** | USB 升级包重刷 | 原厂升级包 + U 盘 | 持久化自定义 rootfs，免拆机 | 中（刷坏靠 A 救） |
| **C** | 网络 | 先有 A（或 B） | telnet / ftp 远程 shell | 低 |

推荐顺序：**A → C（持久化）→ 按需 B**。A 做完基本就"通关"了，B 只是让你以后不用拆机、且能改得更彻底。

---

## 1. 这台盒子是什么

你截图里的 `Box-C213 V3.20.00.1121 / Linux_3.4.0 / BT825B / HONDA23 0112 BT172`
是典型的**国产 Linux 车机加装模块**（KSmart / ISmart / Kremersino / Retrofix 等同源公模），
同一套固件被贴牌卖给 Volvo、Honda、VW、Audi、Mercedes 等，差别只在**车型配置 + MCU 固件**。

关键点：**主控是开阳电子 ARK 系列**，证据在固件里写着：

```
mtdparts=mtdparts=ark1680-nand:128k(S-Loader),512k(U-boot),512k(U-boot_back),
  256K(U-boot-Env),256K(arkdata),4m(kernel),106m(rootfs),6m(userdata),
  512K(bootlogo),3m(bootanimation),3m(reversingtrack),256K(Unicode)
bootargs=console=ttyS0,115200n8 mem=180M earlyprintk=serial ubi.mtd=6 \
  root=ubi0:rootfs rootfstype=ubifs rootwait ro
updatereset=yes
bootdelay=0
```

- `ark1680-nand`、驱动 `ark1680_musb.ko`、触摸 `ark1680_ts` → 主控 **ARK1680**
- `console=ttyS0,115200n8` + `earlyprintk=serial` → **调试串口就是 ttyS0，115200**
- `rootwait ro` → 平时只读挂载，但 UBIFS 支持 `remount,rw`，**这就是持久化的入口**

---

## 2. 证据链：我实际拆了什么

我拿到并解析了同平台的官方完整升级包（Volvo C211 版，来自
[KSmartBox 仓库](https://github.com/mattiaskagstrom/KSmartBox)），包内结构：

```
ARKSDLDR.bin      16 KB    SD/NAND 引导器（"ARK169 2Gb ... arksdload"）
Nboot.bin        2.8 KB    二级引导
Stepldr.bin       24 KB    S-Loader（mtd0）
uboot.bin        376 KB    U-Boot（mtd1）
uboot-env.bin      4 KB    U-Boot 环境 ← bootargs / 分区表都在这里
zImage            3.1 MB   Linux 3.4.0 ARM zImage
rootfs.img         96 MB   UBI 镜像（卷名 rootfs，dynamic + autoresize）
userdata.img      1.9 MB   UBI 镜像（可写数据区）
arkdata.ini       7.6 KB   屏幕时序/接口配置（RGB、LVDS、分辨率）
msn_factory_configs/       产品型号、工厂密码、车型名
UpConfig            30 B   "NBOOT_UPDATE / UBOOT_UPDATE"
update              85 B   要刷的组件清单
bootlogo / reversingtrack / bootanimation
```

`rootfs.img` 的文件头是 `55 42 49 23` = `UBI#`，**没有任何加密层**。
UBI 参数（从镜像里读出来的，重打包必须一致）：

```
page (min I/O) = 2048
LEB size       = 126976
PEB size       = 131072
total PEBs     = 738  (2 layout + 736 data)
volume         = "rootfs", dynamic, autoresize
```

解开后的 rootfs 里，直接就能看到"后门"：

**`/etc/inittab`**
```
::sysinit:/etc/rc.d/rcS
#::respawn:/sbin/getty ttyS0 115200
::respawn:-/bin/sh          ← 免密 root shell，跑在 /dev/console (= ttyS0)
::shutdown:/bin/umount -a
```

**`/etc/profile`**（登录 shell 会执行，UI 就是这里拉起来的）
```sh
...
source /msnprofile/msnexport
eval `dbus-launch --auto-syntax`
insmod /lib/modules/3.4.0/galcore.ko ...
MsnCoreApp -qws&            ← 界面进程
```

**`msn_factory_configs/FactoryConfig.ini`**
```ini
FactoryPassword=8818        ← 界面里"工厂模式/高级设置"的密码
DeviceName=Ksmart
PairCode=0000
VehicleName="VOLVO"
```

所以启动链是：

```
Stepldr(mtd0) → Nboot → U-Boot(mtd1) → zImage(mtd5)
   → rootfs(ubi0, mtd6) → busybox init → /etc/inittab
   → rcS 挂 /data、/proc、/sys
   → respawn 登录 shell (/dev/console = ttyS0)
   → /etc/profile → MsnCoreApp -qws (Qt 界面)
```

**注意**：那个登录 shell 就是控制台本身。也就是说 —— **串口接上去，你会直接落在 `#` 提示符**，
同时界面照常在屏幕上跑。不需要密码、不需要漏洞、不需要按什么组合键。

---

## 3. 关于你现在用 USB 连电脑这件事

我在你这台 Mac 上扫了 USB 树（`ioreg -p IOUSB` / `system_profiler SPUSBDataType`），
**没有任何来自盒子的设备**，只有你的扩展坞（VIA Hub + 读卡器 + Realtek RTL8153 网卡）。
串口设备也只有系统自带的两个 Bluetooth 端口。

原因基本可以确定：盒子的 USB 口在正常工作时是 **host 模式**（它要去当 iPhone 的 CarPlay 外设宿主），
而且 `switchotg.sh` 只在开机时把 musb 切到 `otg` 并 `ifconfig usb0 up`。
你在 Mac 上看到的应该是 0525:a4a1（CarPlay 外设 ID），但前提是：盒子已上电、且那个口真的接到了 Mac。

所以：**USB 线不是进入盒子的通道**，别在这上面花时间。真要用 USB，得先用 A 改 rootfs 把
`g_ncm` / `usb0` + `telnetd` 打开才行（见 `docs/02`）。

---

## 4. 执行顺序

### 阶段 0 —— 5 分钟确认平台（可选但建议）
拆开盒子，看主控丝印是否 `ARK1680` / `ARK1688`，并确认板上有 3~4 个未焊接的排针/测试点
（通常丝印 `GND / TX / RX / 3V3` 或 `DEBUG`、`UART0`）。拍照留存。

### 阶段 1 —— 串口拿 root
→ 见 **[docs/02-uart-root.md](docs/02-uart-root.md)**
需要：3.3V USB-TTL（CH340/CP2102 都行，**一定选 3.3V，别用 5V**）、杜邦线/测试钩、镊子。
115200 8N1，GND 必须共地，TX/RX 交叉。上电就能看到 U-Boot 和内核日志，最后落在 `#`。

### 阶段 2 —— 网络化 + 持久化（免拆机）
在 shell 里执行（详见 docs/02）：

```sh
ifconfig usb0 192.168.42.2 netmask 255.255.255.0 up
/usr/sbin/telnetd -l /bin/sh          # 或者用 ftpd 传文件
mount -o remount,rw /
cp /etc/profile /etc/profile.orig
echo '[ -x /data/autostart.sh ] && /data/autostart.sh &' >> /etc/profile
sync
```

`/data` 是独立可写 UBIFS 分区，**断电不丢**。以后你的程序放 `/data`，开机自动跑。

### 阶段 3 —— 写自己的程序
→ 见 **[docs/04-app-dev.md](docs/04-app-dev.md)**
目标 ABI：`ELF 32-bit ARM EABI5, hard-float`（`ld-linux-armhf.so.3`），glibc 2.27。
**最省事：静态链接**（musl 或 `-static`），扔进 `/data`，不依赖盒子里的库。

### 阶段 4 —— （可选）重刷整机固件
→ 见 **[docs/03-usb-reflash.md](docs/03-usb-reflash.md)**
把 `telnetd`、你的程序、甚至改过的 UI 直接烧进 rootfs，以后换车/恢复出厂也还在。
需要本田 C213 的原厂升级包（找卖家要，或从同款盒子提取）。

---

## 5. 风险与红线

- **刷机有风险**，但可救：`roots.img` 刷坏时，bootloader 仍在，插 U 盘可重刷；UART 也还在。
  真正的砖只有一种——**刷坏 bootloader（S-Loader/U-Boot）**。所以：**永远不要替换 `ARKSDLDR.bin`
  / `Stepldr.bin` / `Nboot.bin` / `uboot.bin`**，只换 `rootfs.img`（必要时再加 `zImage`）。
- **别动 MCU 固件**（那个 `cb_carplay_upgrade.bin` 是 AES 加密的，且管车身控制，刷坏要上车拆仪表）。
- **别碰 Apple MFi 认证链**（盒子里的认证芯片、`carplay` 协议栈）。跑自己的程序不需要动它，
  克隆/绕过 MFi 是另一回事（法律风险高），本项目不涉及。
- 只读分区的 `remount,rw` 会写 NAND，偶尔改没关系；别写大量日志，NAND 寿命有限。

---

## 6. 目录说明

```
README.md                  ← 你在这里
docs/01-firmware-facts.md   固件事实清单（分区表、env、文件树、关键配置）
docs/02-uart-root.md        串口拿 root 的详细步骤 + 首次进入的命令清单
docs/03-usb-reflash.md      UBI 重打包 + U 盘刷机 + 救砖
docs/04-app-dev.md          交叉编译与自启动
docs/05-no-dismantle.md     盒子已装车 / 不想拆机时的方案与车上接线注意
docs/06-flash-instructions.md   ★ 现成的刷机操作单（本田 C213，已构建好镜像）
docs/07-build-log.md        构建与逐文件校验记录（含两个会翻车的坑）
docs/08-display-and-carlink.md  CarLink 开关 / 30fps 真相 / 水波纹分诊
docs/09-bench-setup.md      要不要买开发板 / 桌面测试台怎么搭
docs/10-changes-and-verification.md  ★ 变更清单 + 最终验证结果
docs/13-safety-protocol.md  操作红线（事故复盘）
docs/14-hardware-reference.md  ★ 单板硬件配置总录（拆机实测）
docs/15-40hz-research.md      刷新率方案研究（40Hz/30Hz 数学与风险）
docs/16-vehicle-data.md       ★ 车辆数据（CAN/MCU）能力盘点 + 能做什么
docs/17-carplay-latency.md    ★ 触控延迟（不跟手）优化方案
docs/18-known-issues.md       ★ 已知问题与修复（含音频默认值 bug）
docs/19-release-v2.md         ★ 镜像 V2 发布（触摸延迟+音频默认值，含刷机与验证）
docs/20-next-session-plan.md  ★ 下次上机调试方案（卡片背景+版本号，套件在 out/fix-kit/）
docs/21-rcc-lessons.md        ★ Qt rcc 资源包踩坑记录（哈希排序/名字扩展名）
docs/22-uboot-usb-recovery.md ★ U-Boot + U 盘救援（内核分区损坏，含完整命令）
docs/23-release-v4.md         ★ 镜像 V4 发布（vsync 垫片消除撕裂，逐文件变更清单）
tools/vsyncshim.c            去掉撕裂的 vsync 垫片（含兼容 glibc 2.27 的编译方法）
tools/build_image.sh        解包→打补丁→重打包（容器内 root 执行，带自检）
tools/patch-honda-debug.sh  植入 telnetd / shellsrv / ftpd 的补丁
tools/shellsrv.c            兜底 shell 服务端（静态 ARM，已实测）
tools/ubiextract.sh         从 rootfs.img 解出文件树（docker + ubi_reader）
tools/ubirepack.sh          把文件树重打包成可刷的 rootfs.img（已验证参数）
reference/c211-volvo/       我从官方包里摘出来的关键小文件（对照用）
```

---

## 7. 需要你确认的

1. **能拆吗？** 有没有 3.3V USB-TTL？没有的话先买（十几块，CH340 就行）。
2. 你的盒子是**有线 CarPlay 还是无线**？（决定阶段 2 能不能走 WiFi 这条路）
3. 能不能找卖家要到 **Box-C213 / 本田 的"系统升级包"**（就是那个含 `rootfs.img` 的 rar/zip）？
   要到的话，阶段 4 就能做出完全定制、免拆机的固件。
4. 车型年款？——影响 MCU 侧，不影响上面所有步骤。

---

## 7.5 媒体文件格式速查（U 盘）

> 这些规则是**实测**得出的，不是猜的。图片部分尤其重要：**扫描器列表里有 PNG，但固件没有 PNG 插件。**

### 图片

| 格式 | 可用 | 说明 |
|---|---|---|
| **JPG / JPEG** | ✅ | `libqjpeg.so` |
| **BMP** | ✅ **无损** | Qt 内建；做画质测试优先用它 |
| **GIF** | ✅ | `libqgif.so` |
| **ICO** | ✅ | `libqico.so` |
| **PNG** | ❌ **不支持** | `/usr/local/Qt4.7.4/plugins/imageformats/` 里没有 `libqpng.so` |

- 扩展名**大小写都行**（实测 `photo_like_640.jpg` 小写正常显示）
- 文件名格式不限，不需要特殊命名

### 音乐

扫描器接受：`MP2 MP3 WMA M4A FLAC APE OGG AC3 AAC WAV AMR RA AU MMF`

实际播放器是 `/usr/bin/mplayer`（内置 FFmpeg + `libmfc` 硬件解码），实测支持
**MP3 / AAC(M4A) / FLAC / WAV / OGG-Vorbis / Opus / WMA / APE / Musepack / TTA**。

**推荐**：`.mp3` `.flac` `.m4a` `.wav` `.ogg`
（`RA`/`AMR`/`MMF`/`AU` 虽在扫描列表里，但 FFmpeg 支持有限，不建议用）

### 视频

扫描器接受：`AVI MP4 MPG M4V MKV 3GP ASF MOV MPEG VOB TS WMV RM RMVB DIVX FLV OGM DAT`

播放器（同上，FFmpeg + 硬件解码）实际支持：**H.264 / HEVC / VP8**，
容器 **MP4 / MKV / AVI / MOV / TS / Ogg / ASF**。

**推荐**：`.mp4`（H.264）`.mkv` `.avi` `.mov`
（`RMVB` 是 RealVideo，FFmpeg 支持不完整，不建议）

### 一条硬规则

**U 盘刷机包的文件名必须小写**（`zImage`、`rootfs.img`、`update`、`ARKSDLDR.bin`），
引导器按小写名字查找；而**媒体文件的扩展名大小写无所谓**。两者别混。

---

## 8. 仓库约定（Git）

**只提交代码、文档、文本配置。** 镜像包与二进制不入库，可用脚本重新生成。

### 入库
```
docs/            全部文档
tools/*.py .sh .c    全部脚本与源码
reference/       参考用的系统文件（文本）
testimg/*.png    显示诊断测试图（体积小）
wallpaper/*.jpg  壁纸成品
gpio_pinout.png  引脚图
```

### 不入库（.gitignore）
| 类型 | 路径 / 后缀 | 重新获取方式 |
|---|---|---|
| 镜像包与构建产物 | `out/`、`fw/`、`*.img` | `tools/build_image.sh` 从原厂包重打包 |
| Qt 资源包 / 共享库 | `*.rcc`、`*.so` | `tools/rcc_inject.py`、`tools/build_card_rcc.py` 生成 |
| ARM 可执行文件 | `tools/shellsrv`、`vsync*`、`pantest` | 由同名 `.c` 编译 |
| fd/磁盘原始转储 | `*.raw`、`*.log` | 设备上重新抓 |
| 板子照片、截图 | `crops/` | 现场拍照 |
| 壁纸 PNG / 卡片图 | `*.png`（`crops/cards/gen/`）| `tools/gen_wallpaper.py`、`tools/gen_card_art.py` |

### 重新生成被忽略的关键产物
```bash
# 壁纸（1920x720 星空）
tools/.venv-ubi/bin/python tools/gen_wallpaper.py

# 图片卡片背景图（需要先从 rootfs.img 解出 C212 rcc）
tools/.venv-ubi/bin/python tools/gen_card_art.py --rcc <C212.rcc 路径>

# 可刷镜像（首次会自动构建本地构建镜像，之后约 7 秒）
tools/build_image.sh out/usb out/v2 tools/patch-v2.sh
```

### 版本与回退
- 镜像版本号来自 `tools/VERSION`（必须 7 字符：`3.23.0` → 显示 `V3.23.0`）
- 构建日期自动写入（系统信息里显示为 `V3.23.0.YYYY-MM-DD`）
- 关键节点打 tag：`git tag -a v3.23.0-dev`；回退：`git checkout <tag>`
