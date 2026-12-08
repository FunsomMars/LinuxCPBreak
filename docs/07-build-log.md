# 07 · 构建与校验记录

> 这份文档记录"为什么可以相信 `out/usb/` 里的东西"，以及过程中拦下的**四个**会导致失败（甚至变砖）的坑。
> 每一坑都是先发现、再修复、再验证，不是推测。

---

## 1. 输入

| 项目 | 值 |
|---|---|
| 文件 | `22款10.5代雅阁英仕派10.25寸屏-17型.rar`（68 MB，RAR5） |
| 固件版本 | `version: 3537a4a commit: 2024-06-19 build: 2025-11-22 15:40:44 boardtype: msn5g` |
| 产品标识 | `ProductId=Box-C213` / `ResourceName=Box-C212` / `HomeIconLabel="HONDA"` |
| rootfs.img | 99,876,864 B，`UBI#`，卷 `rootfs`，762 PEB |
| sha256(原厂) | `c0bff3ab3f7d5e191bc44b8fd4d43559924da5697bafee6cb1fe878244f1cb4f` |

平台确认（与 C211/Volvo 包对比）：`ark1680-nand`、Linux 3.4.0、
`console=ttyS0,115200n8`、`inittab → ::respawn:-/bin/sh`、
UBI `page 2048 / LEB 126976 / PEB 131072 / dynamic + autoresize`。

---

## 2. 坑一：解包会丢掉全部可执行位（会直接造砖）

第一次构建时自检拦截：

```
可执行文件数: 0
!! 可执行位丢失，拒绝继续（这就是会变砖的树）
```

两层原因：

1. `ubi_reader` 的 `_set_file_perms()` 是**先 `os.chown()` 再 `os.chmod()`**。
   macOS 上非 root 无法 chown 到 `0:0`，异常后 `chmod` 被整段跳过 → 只剩 umask 默认 644。
2. 即使在 Linux 容器里以 root 运行，`ubi_reader` **默认也不恢复权限** ——
   必须显式加 `-k / --keep-permissions`（`extract_files(perms=False)` 是默认值）。

**处理**：全程在容器里以 root 执行、加 `-k`、解包后**断言可执行文件数 > 200**，不达标直接中止。

---

## 3. 坑二：rcS 没挂 devpts（telnet 连上没反应）

`/etc/rc.d/rcS` 只挂了 proc/sysfs/ramfs，`/dev/pts` 目录存在但从未挂载。
telnetd 分配 pty 需要它，不挂的典型表现是"能建立 TCP 连接，但立刻断"。

**处理**：钩子里先 `mount -t devpts devpts /dev/pts`。

---

## 4. 坑三：压缩算法不匹配（最隐蔽，必砖）

第一版重建用 `-x zlib`，镜像 90.8 MB，看起来一切正常、逐文件比对也全对。
但从镜像里解出每个数据节点的 `compr_type` 后：

| 镜像 | 压缩类型 |
|---|---|
| **原厂** | **LZO**（36567 个数据节点） |
| 第一版重建 | zlib（37332 个） |

如果内核的 UBIFS 只带 LZO 解压（原厂用 LZO 说明必然支持 LZO，但不保证带 zlib），
**挂载会直接失败 → 黑屏，且逐文件比对完全发现不了这个问题**。

**处理**：改用 `-x lzo` 重建，复核后分布为 `36685 LZO / 2993 none`，与原厂
`36567 LZO / 2993 none` 基本一致；体积也从 90.8 MB 变回 100.1 MB（原厂 99.9 MB）。
**体积接近原厂本身就是压缩方式正确的旁证。**

---

## 5. 坑四：钩子阻塞 + 竞态（会导致通道失效）

第一版钩子直接 `shellsrv 2323`（前台 server 循环）→ profile 卡死在该行，
后面的 `ftpd` 和 `/data/rooted.txt` 永远执行不到。真机上界面不受影响（`MsnCoreApp` 在此之前
已用 `&` 拉起），但通道 3 和"成功标记"是死的 —— 而成功标记正是我们判断"刷机是否生效"的依据。

把服务整体放进 `( ... ) &` 之后又暴露第二个问题：父 shell 立刻继续执行，子 shell 还没建
`/dev/null`，导致后面几行的 `2>/dev/null` 重定向失败。

**处理**：设备节点/挂载等**前置动作放在父 shell 顺序执行**，只有服务进程放进后台子 shell。

---

## 6. 本地模拟验证（← 回答"能不能先模拟"）

ARK1680 没有公开的模拟器，**无法模拟到"看见画面"**。但可以在 QEMU 用户态 + chroot 下
把**即将刷进去的那份 rootfs** 真跑起来。实测结果：

```
--- 执行钩子 ---
hook rc=0                      # 无报错

--- 通道 2 (2323) ---
/ # echo CH2_OK; echo PATH=$PATH
CH2_OK
PATH=/bin:/sbin:/usr/bin:/usr/sbin     # 环境正确继承

--- 通道 1 (23) ---
/ # echo CH1_OK
CH1_OK

--- 成功标记 ---
Mon Nov 30 08:55:25 UTC 2026           # /data/rooted.txt 已写入
```

也就是说：**这个镜像里的钩子确实会跑、两个 shell 通道确实能通、标记确实会写**。
剩下无法本地验证的只有一件事 —— **bootloader 会不会接受这个 U 盘并完成烧写**。
这一点只有上车才知道。

---

## 7. 构建参数（最终版）

```bash
# 解包（必须 -k，必须 root）
ubireader_extract_files -k -o /work /pkg/rootfs.img

# 重打包（几何参数 + 压缩方式都从原镜像实测）
chown -R 0:0 "$ROOT"
mkfs.ubifs -x lzo -m 2048 -e 126976 -c 848 -r "$ROOT" -o rootfs.ubifs
ubinize -o rootfs.img -m 2048 -p 131072 -s 2048 ubinize.cfg
#   ubinize.cfg: mode=ubi / vol_id=0 / vol_type=dynamic / vol_name=rootfs / vol_flags=autoresize
```

`-c 848` = 106 MB 分区 ÷ 128 KB PEB；配合 `autoresize`，首次挂载自动撑满。

---

## 8. 校验结果

### 8.1 逐文件比对（原厂 vs 重建，均 root + `-k` 解包）

```
96c96,97
< 777 3310 ./etc/profile
---
> 777 4092 ./etc/profile
> 755 3310 ./etc/profile.orig
579a581
> 755 473004 ./usr/bin/shellsrv
```

**除这三处，其余 2208 个条目的路径、大小、权限完全一致。**

### 8.2 体积与压缩

| | 原厂 | 重建 |
|---|---|---|
| 大小 | 99,876,864 B | 100,139,008 B（+262 KB） |
| 块数 | 762 | 764 |
| 压缩分布 | 36567 LZO / 2993 none | 36685 LZO / 2993 none |

### 8.3 产物

| 文件 | sha256 |
|---|---|
| `out/usb/rootfs.img` | `114c667611baa204a69a9b85c90241f25496354f52439b4139ec2d22b9f26d84` |

---

## 9. 仍然无法本地验证的两件事

1. **bootloader 是否接受这个 U 盘**（`UpConfig`/`update` 的解析逻辑在引导器里，没有文档）。
2. **真实面板的刷新率/时序**（要上机读 `fb0/modes`）。

这两件都不影响"镜像本身是好的"，只影响"能不能刷进去"和"显示参数怎么调"。
