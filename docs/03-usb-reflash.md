# 03 · UBI 重打包 + U 盘刷机 + 救砖（阶段 4）

> 目的：把 `telnetd`、你的程序、改过的 UI 直接烧进系统，做到**免拆机、恢复出厂也在**。
> 前提：拿到你自己那个 **Box-C213 / 本田** 的完整升级包（含 `rootfs.img` 的那一堆文件）。
> 没有原厂包就别做这一步——不同车型的 `arkdata.ini`（屏幕时序）和 MCU 配置不能混。

---

## 0. 先理解风险模型

```
S-Loader(mtd0) → Nboot → U-Boot(mtd1/2) → kernel(mtd5) → rootfs(ubi0, mtd6)
```

- **唯一会真正变砖的是刷坏 mtd0~mtd2（S-Loader / U-Boot）**，那需要 JTAG / 拆焊。
- rootfs / kernel 刷坏：bootloader 还活着，插 U 盘能重刷；串口也还能进 S-Loader。
- 所以铁律：

> **只替换 `rootfs.img`（必要时再换 `zImage`），`ARKSDLDR.bin` / `Stepldr.bin` / `Nboot.bin` /
> `uboot.bin` / `uboot-env.bin` 一律原样保留，字节都不要动。**

---

## 1. 先跑一遍"原厂包"（dry run，强烈建议）

在你动手改任何东西之前，先拿**原封不动的原厂包**刷一次。这验证三件事：

1. 你的 U 盘被识别（这一步最容易失败，官方说很挑盘）；
2. 升级流程走得通、能看到进度；
3. 万一后面刷坏了，你知道"原厂包能救回来"。

如果原厂包都刷不进去，**就别做后面的事**。

---

## 2. 解包

```bash
cd ~/Desktop/carplay
mkdir -p fw && cd fw
# 把卖家给的 rar/zip 解到这里，应该能看到：
#   ARKSDLDR.bin Nboot.bin Stepldr.bin uboot.bin uboot-env.bin
#   zImage rootfs.img userdata.img UpConfig update arkdata.ini
#   bootlogo reversingtrack bootanimation msn_factory_configs/

../tools/ubiextract.sh rootfs.img rootfs_tree
```

`ubiextract.sh` 用 docker + `ubi_reader`，输出会告诉你 UBI 几何参数（**记下来**，
重打包必须完全一致）。

---

## 3. 改 rootfs

进入 `rootfs_tree/`，按需改：

**① 加一个自己的启动钩子（最小改动，推荐）**

```bash
# 追加到 etc/profile 末尾（原文件先备份）
printf '\n# custom\n[ -x /data/autostart.sh ] && /data/autostart.sh &\n' >> rootfs_tree/etc/profile
```

**② 直接开 telnetd（免拆机调试口）**

```bash
cat >> rootfs_tree/etc/profile <<'EOF'
ifconfig usb0 192.168.42.2 netmask 255.255.255.0 up 2>/dev/null
/usr/sbin/telnetd -l /bin/sh 2>/dev/null
EOF
```

**③ 放自己的二进制**

```bash
cp myapp rootfs_tree/usr/bin/myapp && chmod 755 rootfs_tree/usr/bin/myapp
```

**④ 改工厂密码 / 车型名（可选）**

```bash
sed -i '' 's/^FactoryPassword=.*/FactoryPassword=1234/' \
  rootfs_tree/msnprofile/FactoryConfig.ini
```

> 注意：`/etc/profile` 里 `MsnCoreApp -qws&` 是最后一行，往后面追加不会影响 UI 启动。

---

## 4. 重打包

```bash
../tools/ubirepack.sh rootfs_tree rootfs-new.img
```

它做的事（参数是从你的镜像里实测出来的，别改）：

```bash
mkfs.ubifs -x zlib -m 2048 -e 126976 -c 736 -r rootfs_tree -o /tmp/rootfs.ubifs
ubinize -o rootfs-new.img -m 2048 -p 131072 -s 2048 ubinize.cfg
# ubinize.cfg:
#   [ubifs]
#   mode=ubi
#   vol_id=0
#   vol_type=dynamic
#   vol_name=rootfs
#   vol_flags=autoresize
```

校验：

```bash
ubireader_display_info rootfs-new.img
# 必须看到：Min I/O 2048 / LEB 126976 / PEB 131072 / Volume Name:rootfs / flags autoresize
```

`autoresize` 很关键：镜像比分区小时，首次挂载会自动撑满 106 MB。

---

## 5. 做 U 盘

| 要求 | 说明 |
|---|---|
| 容量 | ≤ 32 GB（官方建议 2~8 GB，**USB 2.0** 的盘最稳） |
| 文件系统 | FAT32 |
| 分区表 | **MBR**，不能 GPT（用 `diskutil` 时选 `MS-DOS (FAT)` + `Master Boot Record`） |
| 拷贝顺序 | **先拷 `ARKSDLDR.bin`，再拷其余全部文件到根目录** |
| 目录结构 | 所有文件都在根目录，`msn_factory_configs/` 这个文件夹也一起拷 |

```bash
# macOS 上格式化（diskutil list 找到你的盘，注意别选错盘！）
diskutil eraseDisk MS-DOS "CARPLAY" MBR /dev/disk4

# 先拷引导器，再拷其余
cp ARKSDLDR.bin /Volumes/CARPLAY/
cp -R ./* /Volumes/CARPLAY/
# 最后用新镜像覆盖
cp rootfs-new.img /Volumes/CARPLAY/rootfs.img
sync
diskutil eject /dev/disk4
```

---

## 6. 刷机

1. 车机断电（熄火），U 盘插到**盒子的 CarPlay USB 口**（不是车上的 USB）。
2. 上电 / ACC ON。
3. 屏幕会出现升级提示（"有新文件，是否升级"，倒计时自动确认），
   版本号会在左边显示数字（比如 2、3 = 文件个数）。
4. 进度条约 **2 分钟**。**中途绝对不要拔 U 盘、不要断电**。
5. 提示"升级成功"后，**先拔 U 盘，再重启**（官方文档明确要求先拔再重启，否则会重刷）。

---

## 7. 救砖

| 症状 | 处理 |
|---|---|
| 屏幕黑、串口有 U-Boot 日志 | U 盘重刷原厂包 |
| 串口有 S-Loader 日志但起不来 | 同上；S-Loader 会优先找 U 盘 |
| 串口全无输出 | 检查供电/接线；试图从 SD 卡启动（`u-boot` 里有 `mmcboot`） |
| U-Boot 也坏了 | 需要 ARK 的 USB/JTAG 烧录方式（找方案商），基本等于报废 |

**从 U-Boot 手动救**（串口里，开机瞬间打断 `bootdelay=0` 不太容易，但可以试 `Ctrl-C` / 连按空格）：

```
ark1680> mmc rescan
ark1680> fatload mmc 1 0x1000000 zImage
ark1680> bootz 0x1000000
```

或直接进 U 盘刷机流程（把 U 盘插上再上电即可）。

---

## 8. 刷完检查清单

```sh
# 串口或 telnet
cat /proc/cmdline              # 应该还是 ubi.mtd=6 root=ubi0:rootfs
cat /etc/version               # 你的改动不影响这里
ls -l /data                    # userdata 还在
ps | grep MsnCoreApp           # 界面进程在
dmesg | tail -30               # 没有 ubifs 报错
```

如果 `MsnCoreApp` 起不来但 shell 正常：说明你改的 profile 有语法错误，`sh -n /etc/profile` 查一下，
或者 `cp /etc/profile.orig /etc/profile`（如果你在 rootfs 里留了备份）。

---

## 9. 另一种更省事的做法

如果你已经完成了阶段 1/2（串口 + 持久化），**其实可以完全不刷机**：
直接在串口里 `mount -o remount,rw /` 改 `/etc/profile`，改动一样是永久的。
刷机的价值在于：**恢复出厂设置后仍然保留**、以及换一台同款盒子可以直接复制。

---

## 10. 关于 `UpConfig` / `update`

原厂包里：

```
UpConfig:  NBOOT_UPDATE
           UBOOT_UPDATE
update:    uboot / bootlogo / kernel / filesystem / userdata / arkdata / reversingtrack / bootanimation
```

**不要为了"只刷 rootfs"去改这两个文件**——bootloader 的解析逻辑未知，
少一个文件可能导致它反复重试甚至进入异常状态。稳妥做法是：**所有文件都放，只把
`rootfs.img` 换成你改过的那个**。引导器文件跟盒子里现有的完全一致，刷一遍等于原样覆盖。
