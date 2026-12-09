# 23 · 镜像 V4 发布（加入 vsync 垫片 · 消除 CarPlay 撕裂）

> 产物：`out/v4/`（U 盘刷机包，18 个文件）
> 版本：**V3.24.0.2026-12-09**
> 基底：V3 镜像（触摸/音频/图片卡片/版本号 均已修好）
> **内核、U-Boot、arkdata（面板时序）全部未改动**

---

## 一、V4 相对 V3 的全部变更（仅 5 处，逐文件实证）

用镜像解包后逐文件 md5 对比，差异**只有这 5 条**：

| # | 文件 | 变化 | 说明 |
|---|---|---|---|
| 1 | `usr/lib/vsyncshim.so` | **新增** 7,824 B | vsync 垫片，只要求 GLIBC_2.4 |
| 2 | `usr/bin/carplay.real` | **新增** 688,636 B | 原 carplay 二进制（改名备份，内容与 V3 的 carplay 完全一致）|
| 3 | `usr/bin/carplay` | **替换** 688,636 B → 945 B | 变为包装脚本（自愈式加载垫片）|
| 4 | `usr/lib/libMsnCommons.so` | **修改**（仅 8 字节）| 版本串 `V3.23.0`→`V3.24.0`、日期→`Dec 09 2026` |
| 5 | `etc/version` | 修改（追加一行）| `image: V3.24.0 build: ...` 便于命令行核对 |

文件总数：**969 → 971**（新增 2 个）。
**其余 966 个文件逐字节相同**（含 ts.conf、FactoryConfig.ini、启动器 rcc、内核、U-Boot、arkdata）。

---

## 二、明确「没有改」的东西（防刷挂的关键确认）

| 项 | 状态 |
|---|---|
| `zImage`（内核） | **未改**，与厂商原版一致（CRC32 `22f33290`）|
| `uboot.bin` / `Nboot.bin` / `Stepldr.bin` / `ARKSDLDR.bin` | **未改** |
| `uboot-env.bin` | **未改** |
| `arkdata.ini`（面板时序）| **未改**，仍是原厂 `CLKFreq=255000000` ÷5 = **34.07Hz** |
| `userdata.img` | **未改**（刷机会重置 /data）|
| `etc/ts.conf` | V3 已修（去 variance/dejitter），V4 沿用 |
| `msnprofile/FactoryConfig.ini` | V3 已修（`DisablePhoneLinkAudio=0`、`EnablePhoto=1`），V4 沿用 |
| 启动器资源包 `Launcher-Box-C212-*.rcc` | V3 已注入图片卡片图，V4 沿用 |
| `/etc/profile` | 未改（**无任何 LD_PRELOAD 全局导出**）|

---

## 三、垫片的安全设计（三道保险）

### ① 作用域隔离
只在 **carplay 一个进程**注入，通过包装脚本：
```sh
exec env LD_PRELOAD=/usr/lib/vsyncshim.so /usr/bin/carplay.real "$@"
```
**绝不写 `/etc/profile`**（上次变砖就是全局导出的不兼容垫片导致所有程序起不来）。

### ② 版本兼容（历史坑）
垫片在 `arm32v7/debian:buster-slim` 编译，符号要求 **全部 GLIBC_2.4**：
```
libdl.so.2 → GLIBC_2.4
libc.so.6  → GLIBC_2.4
```
（上次用 bookworm/glibc2.36 编的，`dlsym` 要求 GLIBC_2.34 → 盒子加载失败 → 整机卡 logo）

### ③ 运行时自愈（本版新增）
包装脚本**先试加载垫片**，失败就不带垫片运行：
```sh
if LD_PRELOAD="$SHIM" sh -c 'exit 0' 2>/dev/null; then USE_SHIM=1; fi
```
→ 即使垫片损坏/不兼容，**CarPlay 依然能起来**，不会黑屏。

### ④ 最坏情况不影响开机
`carplay` 是按需启动的子进程，**不在开机链路**（inittab/profile 都不启动它）。
即使它彻底起不来，盒子界面、热点、声音全部正常，可远程回滚。

---

## 四、构建期与验证期检查（全部通过）

**构建时（`tools/patch-v4.sh`）**
- 垫片放入 `usr/lib/`，检查不得要求高于 2.27 的 GLIBC
- 备份原二进制为 `carplay.real`
- 包装脚本 `sh -n` 语法检查
- `carplay.real` 非空、原文件存在

**构建后实测**
```
usr/lib/vsyncshim.so     7,824 B   GLIBC_2.4 (libdl/libc)   导出 arkapi_show_fb / ScreenStreamSetWidthHeight
usr/bin/carplay            945 B   POSIX shell script
usr/bin/carplay.real   688,636 B   ELF32 ARM EABI5
版本字段 V3.24.0 / Dec 09 2026
与 V3 差异：仅 5 条（见上表）
rootfs.img 大小 100,270,080 B（与 V3 相同）
```

**校验和**
```
rootfs.img  94c3876438b528882be99bcba8a54f08ad9840d240bfeef1eacf0d35187c4b51
```
全部 18 个文件见 `out/v4/SHA256SUMS`。

---

## 五、刷机步骤（务必按顺序）

1. U 盘：**单分区 FAT32、MBR**（不要 NTFS/exFAT 混排）
2. **先拷 `ARKSDLDR.bin`**，再拷 `out/v4/` 其余全部文件到根目录
3. **校验必须全部 OK**：
   ```bash
   cd /Volumes/你的U盘 && shasum -a 256 -c SHA256SUMS
   ```
4. U 盘插盒子 → **断电再上电**（本版固件检测到完整升级包会自动升级）
5. 刷写期间**绝不能断电**
6. **刷完后拔掉 U 盘**（否则下次上电可能又进升级流程）

---

## 六、刷后验证清单

| # | 检查项 | 预期 |
|---|---|---|
| 1 | 主界面 | 正常显示 |
| 2 | 设置→系统信息 | **V3.24.0.2026-12-09** |
| 3 | 图片卡片 | 有背景图 |
| 4 | CarPlay 左右快速滑动 | **无撕裂** |
| 5 | 触摸拖拽 | 跟手 |
| 6 | 声音 | 从车机出 |
| 7 | 蓝牙 | 需重新配对（/data 重置，正常）|

---

## 七、回滚

| 场景 | 操作 |
|---|---|
| 只想关掉垫片 | `rm /usr/lib/vsyncshim.so` → 重启 carplay（wrapper 自动透传）|
| 恢复原二进制 | `cp /usr/bin/carplay.real /usr/bin/carplay` |
| 完全不想要 V4 | 重新刷 V3 包（`out/v3/`）|
| 系统起不来 | 串口 U-Boot + U 盘刷机（见 [docs/22](22-uboot-usb-recovery.md)）|

---

## 八、已知取舍

- 垫片让每帧翻转最多多等 1 个刷新周期（34Hz 下约 29ms），换来撕裂消除；
  实测主观"跟手"未变差（用户已确认）
- **60fps 不可用**：双缓冲（`fb4` 仅 2 块 720p 缓冲）下必然撕裂，见 [docs/17](17-carplay-latency.md) 8.7
