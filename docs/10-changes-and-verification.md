# 10 · 变更清单与最终验证

> 结论：**升级包只动了 1 个文件（`rootfs.img`），其中只动了 1 个配置文件 + 新增 1 个二进制。**
> 其余 16 个文件与原厂包逐字节一致。以下每条都有可复现的校验结果。

---

## 1. 变更清单（相对厂商原厂包）

### 1.1 包级别：17 个文件，只有 1 个不同

| 文件 | 状态 | 说明 |
|---|---|---|
| **`rootfs.img`** | **已修改** | 唯一变更的镜像（99,876,864 → 100,139,008 B） |
| `ARKSDLDR.bin` | 未改 | 逐字节一致 |
| `Nboot.bin` | 未改 | 逐字节一致 |
| `Stepldr.bin` | 未改 | 逐字节一致 |
| `uboot.bin` | 未改 | 逐字节一致 |
| `uboot-env.bin` | 未改 | 逐字节一致 |
| `zImage` | 未改 | 逐字节一致 |
| `userdata.img` | 未改 | 逐字节一致 |
| `UpConfig` | 未改 | 逐字节一致 |
| `update` | 未改 | 逐字节一致 |
| `arkdata.ini` | 未改 | 逐字节一致 |
| `bootlogo` | 未改 | 逐字节一致 |
| `reversingtrack` | 未改 | 逐字节一致 |
| `msn_factory_configs/`（4 个文件） | 未改 | 逐字节一致 |

> 实测：`与原厂包逐字节一致: 16 个；有差异: 1 个 -> ['rootfs.img']`

**引导器一个字节都没动** —— 这是"刷坏也能救"的前提。

### 1.2 镜像内部：3 个条目变化（其余 966 个文件全等）

| 路径 | 状态 | 大小 | 说明 |
|---|---|---|---|
| `/etc/profile` | **修改** | 3310 → 4092 B（+782） | 末尾追加 20 行钩子 |
| `/etc/profile.orig` | **新增** | 3310 B | 原厂 profile 的字节级备份，sha256 = `133200d6…d75dd9`（与原厂完全一致） |
| `/usr/bin/shellsrv` | **新增** | 473,004 B | 静态 ARM 程序，TCP + pty shell |

### 1.3 追加到 `/etc/profile` 的全部内容

```sh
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
```

**没有删除或修改原文件的任何一行**，纯追加。

---

## 2. 最终验证结果

| 检查项 | 方法 | 结果 |
|---|---|---|
| 文件完整性 | 全树 SHA-256 逐文件比对 | 969 → 971 个文件，**只有上述 3 处差异** |
| 符号链接 | 1133 个逐个比对 | **零差异** |
| UBIFS 节点 CRC | 解包时统计告警/错误 | 原厂 0 条 / 新版 **0 条** |
| UBI 头 | 原始字节解析 | magic `UBI#`、`vid_hdr_offset=2048`、`data_offset=4096`，与原厂一致 |
| UBI 几何 | ubi_reader | page 2048 / LEB 126976 / PEB 131072，与原厂一致 |
| 卷属性 | ubi_reader | `rootfs` / `dynamic` / `autoresize` |
| **压缩算法** | 逐节点 `compr_type` | **LZO**（36685 个），原厂 LZO（36567 个）→ 匹配 |
| 容量 | 与 106 MB 分区比较 | 100,139,008 B = 764/848 PEB，**余量充足** |
| 脚本语法 | 用盒子自带 busybox ash | `/etc/profile` 与 `profile.orig` **均通过 `sh -n`** |
| 运行时行为 | QEMU + chroot 实跑钩子 | 两个通道均拿到 root shell，`/data/rooted.txt` 正常写入 |

---

## 3. 没有动的东西（重要）

- **引导器**：`ARKSDLDR.bin` / `Stepldr.bin` / `Nboot.bin` / `uboot.bin` / `uboot-env.bin`
- **内核**：`zImage`
- **用户数据**：`userdata.img`
- **车型配置**：`arkdata.ini`、`msn_factory_configs/*`
- **升级配方**：`UpConfig`、`update`
- **UI / CarPlay 栈 / MCU**：完全没碰

所以：界面、CarPlay、MCU 行为、屏幕时序都和原厂完全一致，唯一多出来的是三个网络服务和一个标记文件。

---

## 4. U 盘现状（已就绪）

| 项目 | 值 |
|---|---|
| 卷 | `/Volumes/FATBU`（`/dev/disk4s1`） |
| 分区表 | **MBR** ✅ |
| 文件系统 | **FAT32** ✅（第一分区） |
| 逻辑扇区 | 512 B ✅ |
| 根目录文件 | 17 个，与本地包**逐字节一致**（已全量 SHA-256 校验） |
| `rootfs.img` sha256 | `114c667611baa204a69a9b85c90241f25496354f52439b4139ec2d22b9f26d84` |
| 已清理 | macOS 的 `._*` 扩展属性文件、`.fseventsd` |

`System Volume Information`、`.Spotlight-V100` 是系统目录，加载器按文件名查找，不受影响。

---

## 5. 上车步骤

1. **完全断电**（熄火锁车等 1–2 分钟，不是待机）。
2. U 盘插到**盒子的 CarPlay USB 口**。
3. 上电 / ACC ON。
4. 等 **2–3 分钟**，中途不要拔盘、不要断电。
5. 出现"升级成功"或回到正常界面后，**先拔 U 盘，再重启**。

> 你已经用原厂包成功刷过一次，说明这条流程、这个 U 盘口、这个加载器都是通的。
> 这次唯一的变量是 `rootfs.img` 的内容。

---

## 6. 怎么判断成功

连热点 `carplay_wifi` / `88888888`，然后：

```bash
nc 192.168.43.1 2323        # 通道 2（推荐）
telnet 192.168.43.1         # 通道 1
```

进去后第一件事：

```sh
cat /data/rooted.txt        # 有今天的日期 = 新固件确实在跑
ls -l /usr/bin/shellsrv     # 存在
```

---

## 7. 万一失败

| 现象 | 处理 |
|---|---|
| 屏幕正常但 23/2323 都不通 | 镜像没生效（可能加载器跳过了）→ 重刷一次 |
| 黑屏 / 卡在 logo | 插**原厂包 U 盘**重刷（引导器没动，必能救回） |
| 界面正常、标记文件在 | 成功，只是服务没起来 → 可后续排查 |

回滚命令（拿到 shell 后）：

```sh
mount -o remount,rw /
cp /etc/profile.orig /etc/profile
rm -f /usr/bin/shellsrv
sync; reboot
```
