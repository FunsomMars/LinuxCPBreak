# 14 · 硬件配置总录（拆机实测）

> 信息来源：实机拆解照片、固件逐层解析、串口实测、寄存器/中断测量。
> 每条都标注了出处。推测项单独标注。
> 板子现状：**卡开机 logo**（详见 §9 事故记录），待恢复。

---

## 1. 整机身份

| 项 | 值 | 出处 |
|---|---|---|
| 产品 | 本田 22 款 10.5 代雅阁/英仕派 10.25 寸屏 后装 CarPlay 盒子 | 用户 |
| 载板丝印 | `CZH_10.5ACCORD_CP_V0.6` | 照片 |
| 核心模块丝印 | `MSN_CORE_1668 REV07-20220805` | 照片 |
| 固件产品标识 | `ProductId=Box-C213` / `ResourceName=Box-C212` | MsnProductInfo.ini |
| 固件版本 | `V3.22.1.2025-11-21`（崩溃日志）/ `build 2025-11-22` | 串口日志 |
| 硬件信息 | `03-0010-06-00-00-00-00-00` | 用户截图 |
| 主控品牌 | ARK 开阳电子（Geany 为其商标/系列名） | 固件+芯片丝印 |

**架构**：核心模块（SoC+DDR+WiFi+NAND 控制器，金色半孔边沿）+ 载板（电源、CAN、互联、接口）。SoC↔载板全部信号经模块边沿半孔。

---

## 2. 计算（核心模块内）

| 项 | 值 | 出处 |
|---|---|---|
| SoC | ARK1668/1680 家族，ARMv7 **单核**，BogoMIPS 457（700MHz 级） | `/proc/cpuinfo` |
| 调频 | **无 cpufreq**（固定频率，不可调） | sysfs |
| DDR3 | 三星 `DDR3_128MX16`（2Gb=256MB 粒子）；Linux 实际 176MB（bootargs `mem=180M`） | S-Loader 字符串 + free |
| NAND | **Spansion S34ML01G200TF100**（1Gb=128MB，TSOP-48，**在载板背面**） | 照片+U-Boot |
| NAND 参数 | 128KB 块 / 2KB 页 / ECC 13bit | S-Loader 日志 |
| 视频解码 | **HX170**（Hantro 硬解，IRQ 24），规格约 1080p@30 | 中断表 |
| GPU | Vivante `galcore`（2D） | all.sh |
| WiFi | **RTL8821CU**（核心模块上，11ac 双频能力） | `/tmp/wlan.ko` 链接 |

---

## 3. 显示链路

| 项 | 值 | 出处 |
|---|---|---|
| 面板 | 原车 10.25 寸 LVDS，**1920×720** | fb0/modes |
| fb0 | 32bpp，stride 7680（UI 层） | sysfs |
| fb4 | 1920×1440 = **1920×720 双缓冲**（CarPlay 层），32bpp | sysfs+fd |
| **实测刷新率** | **34.07 Hz**（间隔 29.35ms，抖动 sd=0.01ms，硬件锁相） | FBIO_WAITFORVSYNC |
| 时序参数（生效） | `CLKSource=2(DDS) CLKFreq=255MHz CLKDIV1=5 CLKDIV2=1`，Htotal 1990 × Vtotal 750 → 理论 34.17Hz | mtd4 实测 |
| 时序存储 | **mtd4（arkdata 分区）**，rootfs 里的 ini 只是模板 | dd dump |
| 60Hz 实验 | 89.55MHz → 实测 59.69Hz 但**闪屏**（面板像素时钟上限约 54-90MHz 区间内不够） | 实验 docs/12 |
| 屏幕来源 | 盒子抓原车主机视频信号+叠加+**自己生成时序**重新驱动屏幕（后装转接方案） | 用户确认+内核线程证据 |

---

## 4. 电源架构（拆解确认）

| 部件 | 型号/角色 | 位置 |
|---|---|---|
| 主电源继电器 | **欧姆龙 G8K-2F-Y（5VDC）**——整机电源闩锁 | 载板，模块下方 |
| 电源管理 MCU | **GEEHY APM32**（Cortex-M，STM32 级；丝印曾误读为 Geany APN2） | 载板左下 |
| MCU 固件 | `HONDA23 0112 BT172` | /tmp |
| 12V 输入 | 车主线束 → 大白色座子 → DC-DC（4R7 电感多路降压） | 照片 |
| 电容 | 470µF/25V（主滤波）等 | 照片 |

**MCU（APM32）职责**：电源管理（驱动继电器）、ACC/点火检测、CAN 桥接（车速/门/雷达等车辆数据）、按键/IR。与 SoC 通讯走 `/dev/ttyHS0`（高速串口）。

> **"发数据就复位"之谜的最终解释**：3 针座 pad B 的走线通向 APM32 域。
> 我们发的每个字节 = MCU 收到乱码 → MCU 切断继电器电源 = SoC 断电重启。
> 连 S-Loader 阶段都复位（断电与 SoC 软件状态无关）、空闲无害、全部吻合。

---

## 5. 无线

| 项 | 值 | 出处 |
|---|---|---|
| WiFi 芯片 | RTL8821CU（核心模块上） | 驱动 |
| 热点 | `carplay_be47`（后缀随机器） | hostapd |
| 热点参数 | **5GHz ch36 / 20MHz / 11n（未开 VHT）/ WPA2-PSK / TKIP+CCMP** | /tmp/hostapd.conf |
| 密码 | `88888888`（全型号写死） | hostapd.conf |
| 盒子 IP | 192.168.43.1，DHCP .20-.254 | udhcpd.conf |
| BT 模块 | **FSC-BT966 V1.3**（Feasycom，载板上，自带固件栈） | 照片 |
| BT 栈进程 | `blueware /etc/blueware-bw123.properties` | ps |
| BT 链路 | SoC `/dev/ttyS2`（`MSNEryPortName`） | 配置 |
| 天线 | WiFi：核心模块引出黑线；BT：BT966 旁黑线馈线（模块无板载天线） | 照片 |

---

## 6. 载板接口/焊盘地图（探针结论）

| 位置 | 形态 | 实测结论 |
|---|---|---|
| 大白色座子 | 主线束（电源/CAN/音频/LVDS） | — |
| 顶部 2 个白色 XH 座 | 外接线束（其一红条标记） | 非卡槽 |
| 右侧蓝色件 | `Chinalight 12SC63` 光模块（原车屏信号路径） | — |
| **3 针调试座**（模块下边缘，从左到右 = 孔1/孔2/孔3） | 白框过孔 | **孔1 = TX 孔 = 球 C4 UART0_TXD（出启动日志）✅；孔2 = GND ✅；孔3 = "K3 孔" = 球 C3（UART0_RXD/GPIO62 双功能球），本板复用为 GPIO62 = 通向 APM32 的电源控制线，UART RX 功能未启用——接上后回车无反应（用户实测），发数据会触发断电 ❌** |
| 4 针座（右边缘） | 白框过孔 | **第 3 针（灰线）= APM32 域，驱动即断电复位**（用户实测确认）❌；其余针回车无反应 |
| **模块边沿 4 个光秃半孔**（金边左端，安装孔右侧） | 半孔无走线 | **走线通向 APM32** = SoC↔MCU 接口组（串口对+电源控制）→ MCU 域，勿驱动 |
| 载板 4 孔白框（GEEHY 旁） | 过孔 | 同上四信号的落地焊盘 = **MCU ISP 烧录口**（工厂用） |
| USB 口（CarPlay） | host 模式 | 升级 U 盘也插这里（但升级由 app 触发） |
| USB OTG 能力 | **2× musb OTG 控制器 + g_ncm/g_zero gadget 已随系统加载**；switchotg.sh 每次开机设 mode=otg。musb-hdrc.1 = 内部 WiFi 模块（host）；musb-hdrc.0 = 外部口 | all.sh/switchotg.sh |
| USB Device 切换 | 需 shell 写 mode 节点（`echo device > .../musb-hdrc.0/mode`）——**恢复后可用 g_ncm 变成 USB 网卡（macOS 原生支持 NCM）= 比热点更稳的有线 root 通道**；工厂下载模式（IROM/strap）为卖家专有 | 实验结论 |
| "FV" 小白座 | 模具代号，功能未确认（触摸穿透/摄像头/IR 候选） | 未查 |
| BT966 旁黑线 | BT 天线馈线（模块无板载天线） | — |

**核心结论（最终版，实测+ball map 双重确认）：**
- pad A = 球 C4 = UART0_TXD（控制台输出）✅
- **pad B = 球 C3 = UART0_RXD/GPIO62 双功能球，本板设计复用为 GPIO62 = 通向 APM32 的电源控制线**
  （"关机完成/请求断电"类信号）。发数据 = GPIO 电平抖动 = 断电请求脉冲 → 继电器断电 → 复位。
- **控制台 RX 功能被设计层挪用，从未存在**——控制台只有半边（TX）。恢复 RX 需改 SoC pinmux（软件），
  而改软件需要已失去的 shell。串口输入路正式封档。
- spam 实验 35 次/秒的"复位" = 每字节一个断电脉冲，与继电器+ROM 重启周期完全吻合。
- 早期"发数据=触发 UART 下载模式"假说作废（Boot from UART 需要 strap 进入，非自动轮询）。

### 球 C3 的三层身份（统一理论，最终版）

```
阶段1 IROM/S-Loader（上电 0-4s）: C3 = UART RX（Boot from UART 监听口）
      → 数据 = 下载请求 → 下载模式 → 中止 → 复位（解释 spam 35次/秒复位循环，
        每轮 28ms 死在 SpareSize 行 = DDR 训练之前）
阶段2 Linux 运行期: BSP pinmux 把 C3 配成 GPIO62 = 关机信号线（通向 APM32，
      熄火时 SoC 拉线通知 MCU 切继电器断电）→ 数据 = 断电脉冲；无回显（RX 未启用）
阶段3 关机时刻: SoC 拉线 → APM32 断电
```

**战略含义：板子原生支持 "Boot from UART" 串口刷机，3 针座理论上就是刷机通道；
卡点从"硬件"变成"协议"（ARK SDK/工厂工具内）。向卖家索取该工具/协议后可自行刷机。**
恢复后还可用 devmem 把 C3 临时切回 UART RX（获得控制台输入），用完切回 GPIO62（保留关机信号）。

### 官方框图补充（arkmicro.com.cn ARK1668）

- **UART x6**：控制台/BT(ttyS2)/MCU(ttyHS0)/GPS 等——RX 在未引出的某个 UART 上
- **SD/MMC x3**：卡槽为选配（`Card is not in the slot` 即查此）；SD 总线在模块半孔上
- **SPI (Boot)**：IROM 支持 SPI NOR 启动（本板未贴 SPI flash；IROM 启动顺序中 SPI 可能优先于 NAND → 高级自救路线）
- **USB2.0 Host/Device**：Device 模式存在 → **工厂治具刷机的原理**（bootrom 级 USB 下载）
- **JTAG (DeBug)**：内嵌 JTAG 引脚——终极调试通道，需确认模块是否引出到半孔 + 工具支持
- **W.Dog**：片上硬件看门狗；**Mail Box**：与 ARK7116 视频处理器配合
- 本板 `ark7116 recognize failed`：CVBS 输入处理芯片未贴/未识别，不影响 CarPlay

---

## 7. 软件/存储布局

```
Linux 3.4.0 (msn5g) + busybox + Qt 4.7.4/DirectFB
mtd: 0 S-Loader | 1 U-boot | 2 U-boot备份 | 3 Env | 4 arkdata | 5 kernel
     6 rootfs(106M,UBI) | 7 userdata(6M) | 8 bootlogo | 9 bootanimation
     10 reversingtrack | 11 Unicode
UBI 几何: page 2048 / LEB 126976 / PEB 131072
rootfs 卷: dynamic + autoresize；压缩 LZO
```

关键进程（健康状态）：`MsnCoreApp -qws`（Qt UI）、`carplay`（写 fb4）、`hostapd`/`udhcpd`（热点）、`blueware`（BT）、`mdnsd`、`usbmuxd`。
启动链：`/etc/profile` 末尾 `MsnCoreApp -qws&`；`/etc/inittab` 有 `::respawn:-/bin/sh`（控制台免密 root）。

热点管理员是 MsnCoreApp——**app 死 = 热点消失**（本次事故中验证）。

---

## 8. 实测性能数据（滚动负载采样）

| 指标 | 值 |
|---|---|
| CPU 占用（滚动 15s） | user 13.8% / sys 5.1% / softirq 8.7% / **idle 72.4%** |
| 解码器中断 | ~16/s（滚动时） |
| display 中断 | ~34/s |
| memcpy 吞吐 | 112.5 MB/s（read+write，5.53MB 帧） |
| memset 吞吐 | 886.9 MB/s（write only） |
| 无线 RTT | ~5ms（5GHz 20MHz） |

**结论：CPU 不是瓶颈；30fps 是设计选择+带宽/面板约束。**

---

## 9. 事故与恢复记录（已解决 ✅）

**事故**：`export LD_PRELOAD=/data/vsyncshim.so`（用 glibc 2.36 工具链编译的 .so，与盒子 glibc 2.27 不兼容）
写入 /etc/profile → 所有动态链接命令启动即失败 → app/hostapd/telnetd 全灭 → 卡 logo、热点消失、完全失联。

**最终解法（三段式，全部已验证）**：
1. **U-Boot 空格窗口**：U-Boot 阶段连发空格可拦停 autoboot 拿到 `=>` 提示符
   （空格只在 U-Boot 阶段发，避开 S-Loader 的下载轮询和 Linux 的 GPIO62）
2. **擦 userdata 分区**：`nand erase 0x6FA0000 0x600000`
   （mtd7 = /data，偏移由启动日志逐段核算交叉验证；rcS 自带挂载失败→自动重格式化兜底）
   → /data 清空 → vsyncshim.so 消失 → LD_PRELOAD 指向缺失文件 → **加载器忽略**（`: ignored.`）→ 应用正常运行
3. **WiFi 回来后正式清理**：shellsrv/telnetd 复活 → 远程 remount rw + sed 删除 profile 死行 → 重启 → 环境彻底干净

**验收（2026-12-06）**：grep LD_PRELOAD 无输出 / CARPLAY_FPS=30 / ld.so 警告消失 /
MsnCoreApp+carplay+telnetd+shellsrv 全部在线 / 恢复耗时 25 秒。

**新资产：userdata 擦除救援法**——以后任何"往 /data 写坏文件导致起不来"的事故，
都可以用「抢 => + nand erase 0x6FA0000 0x600000 + bootnand」自救，**不需要串口 RX**。
但注意：它只对"坏文件在 /data"的事故有效；profile/rootfs 本身的修复仍需 shell 或重刷。

**保留的能力**：root 访问（telnetd 23 / shellsrv 2323，热点内）、串口 TX 看日志、
tftp 上传工具、控制台 TX（孔1）。

---

## 10. 待办（恢复后）

1. 装回车内，确认 Wi-Fi/CarPlay 正常
2. 重做显示实验（40Hz/45Hz 阶梯，或接受 34Hz）——全部**运行时**改，不再动持久化
3. 抓 MCU 协议（ttyHS0 LD_PRELOAD 旁路，用正确工具链编译或 raw syscall）
4. 试 `EnableECLink=1`（亿连）找卖家要 ICCOA 固件
5. MCU 数据有趣功能（车速 HUD、行程记录、空调联动）

---

## 存储空间（RAM / ROM）速查

### RAM（DDR3）
| 项 | 值 |
|---|---|
| 颗粒 | 三星 `DDR3_128MX16`（2Gb = **256MB**）|
| 内核可见 | **176MB**（bootargs `mem=180M`，其余留给硬件/保留区）|
| 用途 | 系统 + Qt UI + 解码缓冲；`/tmp` 是 tmpfs（占 RAM，重启清空）|

### ROM（NAND Flash）
| 项 | 值 |
|---|---|
| 颗粒 | Spansion `S34ML01G200TF100`（1Gb = **128MB**，TSOP-48，载板背面）|
| 参数 | 128KB 块 / 2KB 页 / ECC 13bit |

**分区表（mtdparts，合计约 124.4MB）**

| mtd | 大小 | 名称 | 说明 |
|---|---|---|---|
| 0 | 128K | S-Loader | 一级引导 |
| 1 | 512K | U-boot | |
| 2 | 512K | U-boot_back | 备份 |
| 3 | 256K | U-boot-Env | 环境变量（可写）|
| 4 | 256K | arkdata | 屏幕/接口参数 |
| 5 | 4M | kernel | zImage |
| 6 | **106M** | rootfs | UBI 卷 `rootfs`，autoresize，**只读挂载** |
| 7 | **6M** | userdata | UBI 卷 `ubi1_0` → `/data`，可写 |
| 8 | 512K | bootlogo | |
| 9 | 3M | bootanimation | |
| 10 | 3M | reversingtrack | 倒车轨迹 |
| 11 | 256K | Unicode | 字库 |

### 实际可用空间（实测）
| 挂载点 | 容量 | 说明 |
|---|---|---|
| `/`（rootfs）| 106MiB 分区，内容 92.3MiB → **约 13.5MiB 空闲** | 默认只读，`mount -o remount,rw /` 后可写 |
| `/data` | **仅 2.9MiB**（6MiB 分区经 UBI 开销/坏块预留后）| 可写，放配置/日志 |
| `/tmp` | tmpfs（占 RAM，重启清空）| **临时大文件应该放这里** |

### ⚠️ 踩过的坑：/data 太小
传 1.2MB 的资源包时出现 `tftp: write error`——因为 `/data` 只有 2.9MB，
再放一份备份就满了。

**正确做法**
1. **下载/暂存一律放 `/tmp`**（RAM 盘，不占 NAND）
2. 目标文件直接写 `/msnprofile/resources/`（rootfs，13.5MB 空间足够）
3. 备份可选：`/data` 只留一份，或干脆不留（原版可从 `out/usb/rootfs.img` 提取）
