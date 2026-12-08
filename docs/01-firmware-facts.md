# 01 · 固件事实清单

> 来源：同平台官方完整升级包（Volvo C211 版，2022-10）+ 逐层解开验证。
> 你的盒子是 **C213 / Honda**，平台相同（同 SoC、同内核、同 UBI 布局），差异在车型配置与 MCU。
> 所有结论都标注了是从哪个文件/字段得出的，不放没有出处的推测。

---

## 1. 引导与存储布局

U-Boot 环境变量（`uboot-env.bin`，在 mtd3，运行时可用 `fw_printenv/fw_setenv` 读写）：

```ini
baudrate=115200
bootdelay=0
loadaddr=0x1000000
bootfile=zImage
setbootargs=setenv bootargs console=ttyS0,115200n8 mem=180M earlyprintk=serial \
  ubi.mtd=6 root=ubi0:rootfs rootfstype=ubifs rootwait ro ${mtdparts} screen=${screen}
mtdparts=mtdparts=ark1680-nand:128k(S-Loader),512k(U-boot),512k(U-boot_back),
  256K(U-boot-Env),256K(arkdata),4m(kernel),106m(rootfs),6m(userdata),
  512K(bootlogo),3m(bootanimation),3m(reversingtrack),256K(Unicode)
bootcmd=run nandboot
updatereset=yes
backlight=30
screen=0
mmcdev=1
mmcboot=run setbootargs ; fatload mmc ${mmcdev} ${loadaddr} ${bootfile}; bootz ${loadaddr}
```

| mtd | 尺寸 | 名字 | 内容 |
|---|---|---|---|
| 0 | 128K | S-Loader | Stepldr（一级引导） |
| 1 | 512K | U-boot | U-Boot 主 |
| 2 | 512K | U-boot_back | U-Boot 备份 |
| 3 | 256K | U-boot-Env | 环境变量（可写） |
| 4 | 256K | arkdata | 屏幕/接口参数备份 |
| 5 | 4M | kernel | zImage |
| 6 | 106M | rootfs | UBI `ubi0:rootfs`（只读挂载） |
| 7 | 6M | userdata | UBI `ubi1_0` → `/data`（可写） |
| 8 | 512K | bootlogo | 开机 logo（JPEG） |
| 9 | 3M | bootanimation | 开机动画 |
| 10 | 3M | reversingtrack | 倒车轨迹线 |
| 11 | 256K | Unicode | 字库/编码表 |

注意 `mmcdev=1` + `fatload mmc` —— **U-Boot 支持从 SD 卡启动**，这是一条额外的救砖通道。

---

## 2. 内核

`zImage`：`Linux kernel ARM boot executable zImage (little-endian)`，版本字符串 `3.4.0`。
模块目录 `/lib/modules/3.4.0/`，含：

- USB：`musb_hdrc.ko`、`ark1680_musb.ko`、`gadget/g_ncm.ko`、`g_zero.ko`、`g_eap.ko`、`g_webcam.ko`
- 存储：`ark/sdmmc/ark_dw_mmc.ko`
- WiFi：`wlan_rtl8189fs / rtl8811cu / rtl8821cu / rtl8822cs / rtl8821cs`
- 显示：`galcore.ko`（Vivante GPU）、`itu656`、`memalloc`

`g_ncm.ko` + `switchotg.sh` 的存在说明：**盒子可以把 USB 口切成设备模式，伪装成一张 USB 网卡（usb0）**。

---

## 3. 根文件系统

镜像：`UBI#`，卷 `rootfs`，`dynamic` + `autoresize`，736 data PEB。

```
Min I/O 2048 | LEB 126976 | PEB 131072 | 738 PEB total
```

解出的树（`/`）：

```
bin/      busybox + 全套 applet（ash, mount, ifconfig, ip, insmod, devmem, fdisk, klogd…）
sbin/     init, getty, insmod, ifconfig, ip, flashcp…（busybox 链接）
usr/bin/  MsnCoreApp  carplay  carplaytest  adb  usbmuxd  openssl  wpa_supplicant
          amixer  aplay  change-arkdata  changelogo  ts_calibrate  unzip  tftp
usr/sbin/ telnetd  ftpd  tftpd  udhcpd  flashcp  flash_eraseall
          ubiattach  ubidetach  ubimkvol  fw_setenv  fw_printenv
usr/local/Qt4.7.4/   Qt 库 + plugins（界面框架）
usr/lib/  libMsnCommons.so（厂商公共库，未 strip）
msnprofile/  界面资源：多语言 qm、皮肤、分辨率配置、arkdata、开机 logo
etc/        见下
data/     空的挂载点（运行时挂 ubi1_0）
```

二进制特征（很重要，决定你怎么编译自己的程序）：

```
MsnCoreApp: ELF 32-bit LSB, ARM, EABI5, hard-float, interpreter /lib/ld-linux-armhf.so.3
            not stripped, with debug_info          ← 带符号，反查很方便
libc:       GNU C Library (Buildroot) 2.27
```

---

## 4. 启动脚本链

**`/etc/inittab`**
```
::sysinit:/etc/rc.d/rcS
#::respawn:/sbin/getty ttyS0 115200
::respawn:-/bin/sh
::shutdown:/bin/umount -a
```

`::respawn:-/bin/sh` = 在 `/dev/console` 上跑一个**登录 shell**。
`console=ttyS0` → `/dev/console` 就是 ttyS0。**这就是免密 root 的来源。**

**`/etc/rc.d/rcS`**（要点）
```sh
mount -t proc /proc; mount -t sysfs /sys
mount -t ramfs /tmp;  mount -t ramfs /media;  mount -t ramfs /var
/sbin/mdev -s
# 工厂复位 → 擦 userdata 重建
resetenv=$(fw_printenv factory_reset)
if [ ${resetenv##*=} -eq 1 ]; then
    flash_eraseall /dev/mtd7; ubiattach …; ubimkvol /dev/ubi1 -N userdata -m 6; fw_setenv factory_reset 0
fi
ubiattach /dev/ubi_ctrl -m 7
mount -o sync -t ubifs ubi1_0 /data        ← /data 可写、断电不丢
```

**`/etc/profile`**（登录 shell 执行；UI 在这里起来）
```sh
export CARPLAY_* = …        # CarPlay 栈的全部参数
export QWS_DISPLAY=directfb:…
source /msnprofile/msnexport
eval `dbus-launch --auto-syntax`
insmod /lib/modules/3.4.0/galcore.ko …
MsnCoreApp -qws&           ← Qt 界面
```

> 推论：界面是由**串口登录 shell** 间接拉起的。所以串口那根线既是 shell，也是 UI 的父进程。
> 在串口上 `killall MsnCoreApp` 会黑屏，重新执行 `/etc/profile` 或 `MsnCoreApp -qws &` 即可恢复。

---

## 5. 关键配置

**`/etc/passwd`**
```
root:x:0:0:root:/root:/bin/sh
Admin:x:0:0:root:/root:/bin/sh
ap71:x:500:0:Linux User,,,:/root:/bin/sh
```
root 有 MD5 口令（`/etc/shadow`），但**控制台不走 login**，所以口令无关紧要。
`Admin` 是 uid 0 的第二个 root 账户，`ap71` 是 uid 500、gid 0。

**`FactoryConfig.ini`**（车型配置，在 `msn_factory_configs/`）
```ini
FactoryPassword=8818
DeviceName=Ksmart
PairCode=0000
VehicleName="VOLVO"
AutoStartCarLink=1
EnableMirroring=1
```

**`MsnProductInfo.ini`**
```ini
ProductId=Ksmart_DSP
ResourceName=Box-C211        ← 你的应该是 Box-C213
McuType=16
BlueToothType=6
MSNEryPortName="/dev/ttyS2"
MCUPortName="/dev/ttyHS0"   ← MCU 走 high-speed UART
```

**网络**（无线 CarPlay 时）
```
wlan0 = 192.168.43.1/24
udhcpd 分配 192.168.43.20 - .254，lease 10 天
```
即：手机（或你）连上盒子的热点后，盒子是 `192.168.43.1`。

---

## 6. CarPlay / USB 身份

`/etc/profile` 里写死了外设描述符：

```
CARPLAY_VERNDOR_CODE=0x0525     (Netchip / Linux gadget 常用 VID)
CARPLAY_PRODUCT_CODE=0xa4a1
CARPLAY_SERIALNUMBER=0123456789ABCDEF
CARPLAY_OSINFO=linux3.4
CARPLAY_GUUID=e5f7a68d-7b0f-4305-984b-974f677a150b
```

所以盒子插到电脑上时，**理论上一块 USB 设备会以 0525:a4a1 出现**（CarPlay 外设角色；iPhone 是 host）。
你那台 Mac 上没看到，说明当时盒子没上电 / 口没接 / 或 musb 没切到 device。

---

## 7. 升级包是怎么被消费的

- `UpConfig`（30 B）只有两行：`NBOOT_UPDATE` / `UBOOT_UPDATE` → 是否顺带刷引导。
- `update`（85 B）是组件清单：
  ```
  uboot / bootlogo / kernel / filesystem / userdata / arkdata / reversingtrack / bootanimation
  ```
- rootfs 里**没有任何二进制引用 `UpConfig` 或 `rootfs.img`**（我 grep 过整个文件树），
  说明**升级动作发生在 bootloader 阶段（S-Loader / Nboot）**，不在 Linux 里。
- 也就是说：**刷机逻辑不受 Linux 侧签名约束**，这是阶段 4 可行的根本原因。
- 官方说明印证：U 盘 FAT32、**MBR 分区表**（不能 GPT）、建议 ≤8-32 GB、USB2.0；
  必须**先拷 `ARKSDLDR.bin`，再拷其余文件**；上电自动进入升级。

---

## 8. 未解 / 待验证

| 项 | 状态 |
|---|---|
| 你的 C213 是否同为 ARK1680（还是 ARK1688） | 待开盖确认 |
| C213 是否有 WiFi 模块（无线 CarPlay） | 待确认 |
| MCU 固件格式（`cb_carplay_upgrade.bin` 为 AES-ECB，16 字节块重复明显） | 暂不需要 |
| bootloader 是否校验 rootfs 的 CRC | 未知，用"先刷原厂包"来验证 |
