# 22 · U-Boot + U 盘救援（内核分区损坏）

> 2026-12-08 实战：刷机后卡 logo，串口显示 `Compressed data violation -- System halted`。
> 最终通过 U-Boot 从 U 盘重写内核分区救回，全程未拆机。

---

## 一、故障现象与定位

**现象**：开机卡 logo，无 WiFi、无 CarPlay。

**串口日志关键行**：
```
NAND read: device 0 offset 0x1a0000, size 0x31ae28
 3255848 bytes read: OK
Starting kernel ...
Uncompressing Linux...
Compressed data violation
 -- System halted
```

→ **内核分区（mtd5 @ 0x1a0000）内容损坏**，解压失败。
不是 rootfs 问题（rootfs 若坏，内核会正常解压但挂载失败）。

**根因**：U 盘上的 `zImage` 在拷贝过程中损坏（**文件大小一致、内容不同**），
被原样刷进了内核分区。用 `shasum -a 256 -c SHA256SUMS` 一查就现形：
```
./zImage: FAILED     ← 其他 15 个文件全部 OK
```

---

## 二、U-Boot 能力探测（重要结论）

| 命令 | 结果 |
|---|---|
| `nand read/write/erase` | ✅ 可用 |
| `usb start` / `fatload` / `fatls` | ✅ **可用**（但有前提，见下）|
| `mmc` / `mmcinfo` | ✅ 存在，但 ARK_MMC0/MMC1 均为 **0 容量**（板子无 SD 卡槽/无卡）|
| `update` | 会打印 `Cmd>` 然后立即返回，**不接受参数**，不是刷机入口 |
| `loady` / `loadx` / `kermit` | ❌ **不存在**（串口 YMODEM 方案不可用）|
| `ums` / `dfu` / `tftp` | ❌ 不存在 |
| `usbboot` | 存在，但需厂商 PC 端工具 |

**结论**：可用数据源只有 **USB 存储** 和 **MMC**（本板无卡）→ 只能靠 U 盘。

---

## 三、★ 关键前提：U 盘必须是「单分区 FAT32」

第一次失败时 U 盘是 **64GB、MBR、两个分区（FAT32 + NTFS）**，U-Boot 报：

```
scanning bus for storage devices... Device NOT ready
 Request Sense returned 02 3A 00          ← NOT READY / MEDIUM NOT PRESENT
1 Storage Device(s) found
usb storage → Capacity: not available
fatls usb 0:1 → ** Bad device size - usb 0 **
```

**重新分成单分区 FAT32 后立刻正常**：
```
1 Storage Device(s) found
usb storage → Capacity: 60000.0 MB = 58.5 GB (122880000 x 512)
fatls usb 0:1 → 正常列出所有文件
```

**要求**：
- **单分区**、MBR 分区表、FAT32（U-Boot 不认 exFAT/NTFS）
- macOS 重做：`diskutil eraseDisk MS-DOS FLASH MBR /dev/diskN`
- 64GB 也能读（实测 58.5GB 可用，32KB 簇）
- **`ARKSDLDR.bin` 先拷**，再拷其余文件（[厂商文档要求](https://www.zeczec.com/projects/oganesson-1-hud/updates/11303?scope=public)）
- macOS 会生成一堆 `._*` 伴生文件，无害

---

## 四、救援流程（已实测，约 3 分钟）

### 1. 进 U-Boot
断电 → 上电瞬间**连按空格**（每秒 3-4 下，持续约 2 秒）→ 出现 `>` 提示符。
（按早了会在 S-Loader 阶段被踢成反复重启，断电重来略微延后即可）

### 2. 加载并校验内核到 RAM
```
usb stop
usb start
usb storage
fatls usb 0:1
fatload usb 0:1 0x1000000 zImage
crc32 0x1000000 0x31ae28
```
`crc32` 必须与本地一致（本次为 `22f33290`），**不一致就不要往下写**。

### 3. 擦除并写入内核分区
```
nand erase 0x1a0000 0x400000
nand write 0x1000000 0x1a0000 0x31ae28
nand read  0x2000000 0x1a0000 0x31ae28
crc32 0x2000000 0x31ae28
```
回读 CRC 必须与写入前一致 → 确认 NAND 里字节正确。

### 4. 启动（**必须带 bootargs**）
```
run setbootargs
bootnand
```

> ⚠️ **裸 `bootnand` 不行**：它不含 `run setbootargs`，
> bootargs 为空 → 内核静默启动、串口无输出、找不到 rootfs。
> 正确做法是 `run setbootargs` 后再 `bootnand`，或直接 `run nandboot`。

---

## 五、关键参数备忘

| 分区 | 偏移 | 大小 |
|---|---|---|
| kernel (mtd5) | `0x1a0000` | `0x400000`（4MB）|
| 内核文件 | `zImage` | `0x31ae28`（3,255,848 字节）|
| CRC32 | — | `22f33290`（与厂商原版一致）|

写 rootfs（96MB）时内存只有 64MB，需分块：
```
fatload usb 0:1 <addr> rootfs.img <bytes> <pos>
```
（`fatload` 支持 `[bytes [pos]]` 参数；本次未用到，rootfs 是好的）

---

## 六、下次刷机的强制检查清单

1. **先跑校验**，不过就不要刷：
   ```bash
   cd /Volumes/U盘 && shasum -a 256 -c SHA256SUMS
   ```
2. U 盘**单分区 FAT32**（不要 NTFS/exFAT 混排）
3. `ARKSDLDR.bin` 先拷，其余后拷
4. **准备串口**（CP2102 + 3 针座），刷机全程接上——出问题能立刻看到死在哪一步
5. 刷写期间不断电

---

## 七、本次教训

| # | 教训 |
|---|---|
| 1 | **镜像和脚本都没问题，是 U 盘拷贝坏了**——`zImage` 大小一致但内容不同，只有 SHA256 能发现 |
| 2 | 双分区（含 NTFS）会让 U-Boot 认不出存储介质，报的却是 `NOT READY`，误导性很强 |
| 3 | U-Boot 的 `help` 列表里 **没有串口传输命令**，所以 U 盘是唯一外部数据源，必须确保它能读 |
| 4 | `bootnand` ≠ `run nandboot`，缺 bootargs 时内核"看起来启动了"其实完全静默 |
| 5 | 串口是唯一可靠的诊断通道：**卡 logo 时先接串口看死在哪一步**，不要猜 |
