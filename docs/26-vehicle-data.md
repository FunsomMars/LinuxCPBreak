# 26 · 车辆数据研究（进行中）

> ⚠️ **本文已过时（保留作历史记录）**。后续实测已解出 MCU 串口协议，请以
> [27-mcu-protocol.md](27-mcu-protocol.md) 为准。
> 文中“空调数据不走 MCU 串口”“MCU 只上报车门 + 空调”“建议走外接硬件”等判断
> 均已被推翻或不再采用：2026-12-22 的实车日志已在 MCU 串口上收到雷达、车门、空调帧。
>
> 仍成立的只有：SoC 本身没有 CAN 控制器（无 `can0` / SocketCAN），车辆数据入口是 `ttyHS0`。

> 目标：搞清这个盒子能从车上读到哪些数据，能不能为我们自己所用。
> 状态：**协议已破译到子命令级，采集工具已备好，待上车采集完整信号表**

---

## 一、已确认的结论

### 1. 数据链路

```
车辆 CAN ──► APM32 MCU（固件 HONDA23 0112 BT172）
                │  ttyHS0 串口
                ▼
          MsnCoreApp
                │
          libMcuCenter 的 MCUAdapter 系列（BoxP100 / BoxP500 / HUD …）
                │
          AirConditionDlg（空调）/ 车门位图 / MsnEvent 派发
```

**关键更正**：车辆协议**不在 `libCanBus`**，而在 **`libMcuCenter`** 的 `MCUAdapter` 里。
（`libCanBus` 是通用多品牌库，这盒子没用到它处理 MCU 帧。）

盒子**没有** CAN 设备节点（无 can0 / SocketCAN），也**没有** DBus 车辆服务。
唯一的车辆数据入口就是 `ttyHS0`。

### 2. 帧格式（已实测确认）

```
FA | 00 | cmd | sub | len | payload[len] | chk | AF
总长 = len + 7
```

### 3. 子命令表（静态分析 + 实测）

| cmd/sub | 含义 | 证据 |
|---|---|---|
| `0x16/0x1F` | 触摸坐标 | 用户触摸时高频出现 |
| `0x16/0x30` | **车门状态** | 开门→`...30 01 01`，关门→`...30 01 00`，时间完全吻合 |
| `0x13/0x32` | MCU 版本号 ASCII | 载荷 `HONDA23 0112 BT172` |
| `0x13/0x20` | 启动握手（5 字节）| 开机瞬间连发 30+ 帧 |
| `0x16/0x12` | 未知（4 字节 `01 04 0F 00`）| 周期性 |
| `0x13/0x13` | 未知（1 字节 `08`）| 周期性 |
| `0x16/0x80~0x94` | 车辆设置项（TX）| 与 FactoryConfig 的 `SettingItemTypes` 对应 |
| `0x16/0xA0、0xA1、0x98、0x9A` | 其它设置（TX）| 开机时各一次 |

**静态分析得到的分支语义**（`MCUAdapter` 基类）

| sub | 处理函数 |
|---|---|
| `0x20` | `processSWCKey`（方向盘按键）|
| `0x21` | **8 位状态位图**（拆 bit0~bit7）|
| `0x22` / `0x23` / `0x33` | 派发 MsnEvent（带 QByteArray）|
| `0x24` | **`AirConditionDlg::setAirConditionEnable`（空调开关）** |
| `0x29` | 派发事件 + 启动定时器 |
| `0x30` | 执行 `system()` 命令 |
| `0xD1` | 位图（位数更多）|

---

## 二、采集工具（已备好，2026-12-12）

**吸取教训**：上一版垫片拦了 `open/read/write` 等系统调用，导致应用出现
"demo software" 水印 + 触摸失灵（已完全恢复）。
新版**只拦一个 C++ 函数**，不碰任何系统调用。

| 文件 | 作用 |
|---|---|
| `tools/mculog.c` → `tools/mculog-armhf.so`（7,604 B）| 只拦 `MCUAdapter::onParentRecvMcuProtocol`，把每帧写入 `/tmp/mcu.log` |
| `tools/msncoreapp-mculog-wrapper.sh` | 把 `MsnCoreApp` 换成包装脚本，只对该进程注入；加载失败自动透传 |
| `tools/install-mculog.sh` | 安装（含预检、备份、语法检查、回滚提示）|
| `tools/parse_mcu_log.py` | 离线解析日志：按帧还原 + 统计子命令 + 时间序列 |

---

## 三、下次上车执行步骤

```sh
# 1) Mac 连盒子热点，传文件
tftp -g -r mculog-armhf.so -l /tmp/mculog.so <MacIP> 6969
tftp -g -r msncoreapp-mculog-wrapper.sh -l /tmp/wrap.sh <MacIP> 6969

# 2) 安装（自动预检 + 备份 + 重启提示）
sh /tmp/install.sh /tmp/mculog.so /tmp/wrap.sh

# 3) 重启
reboot
```

**重启后操作（不用严格计时，正常用即可）**：
开门关门各一次、开空调、调温度、调风量、开大灯、打转向灯、按双闪、挂挡、松手刹。

**采集完**：

```sh
tftp -p -l /tmp/mcu.log -r mcu.log <MacIP> 6969
python3 parse_mcu_log.py mcu.log
```

**回滚**：

```sh
cp /usr/bin/MsnCoreApp.real /usr/bin/MsnCoreApp
rm -f /usr/lib/mculog.so
reboot
```

---

## 四、安全须知（血泪）

| 规则 | 原因 |
|---|---|
| **绝不拦 open/read/write** | 会破坏授权校验 → 出现 "demo software" 水印 + 触摸失灵 |
| **一次只验证一个假设** | 多个垫片叠加时无法定位问题 |
| **装完先确认 UI 正常** | 再决定是否继续采集 |
| **随时可回滚** | `MsnCoreApp.real` 备份 + `rm /usr/lib/mculog.so` |

---

## 五、2026-12-13 上车实测：注入方案彻底否决

### 1. 关键发现：任何注入都会触发 "demo software"

| 实验 | 垫片类型 | 结果 |
|---|---|---|
| 第一次 | 拦 `open/read/write` + 各类钩子 | 屏幕右下角出现 **demo software**，触摸失灵 |
| 第二次 | **只拦一个函数** `MCUAdapter::onParentRecvMcuProtocol` | 开机正常，**开门后再次出现 demo software** |
| 对照 | **不装任何垫片**，开门 | **完全正常，水印不出现** |

**结论**：只要对 `MsnCoreApp` 设置 `LD_PRELOAD`，就会被授权/完整性校验检测到并进入降级状态
（demo software 水印 + 触摸失效）。**与钩子多少无关，与"注入了"有关。**

→ **"往主程序注入垫片"这条路彻底否决。**

### 2. 其它软件路径的排查结果

| 方案 | 结论 |
|---|---|
| 读应用写的状态文件 | ❌ 应用只写 `/tmp/mcu_version`（MCU 固件版本），无车辆状态文件 |
| 厂商调试标志 `/data/mcudebug_flag`、`/data/mcudebug_flag_msn` | **实测建了没产生任何日志文件**（应为只输出到 console/串口，我们读不到）|
| 第二个进程直接读 `/dev/ttyHS0` | ❌ 串口独占，会抢走应用的字节 |
| DBus 车辆服务 | ❌ 只有 `com.masnuo.carlife` / `com.arkmicro.carplay`（投影用）|
| SocketCAN / CAN 设备节点 | ❌ 内核没有 CAN 支持 |

### 3. MCU 身份信息（顺带拿到）

```
/tmp/mcu_version     : HONDA23 0112 BT172   （MCU 固件）
/tmp/msn_mcu_version : V5.0.7               （MCU 协议版本）
/tmp/msn_mcu_uuid    : D578ED15             （MCU UUID）
```
对应帧：`FA 08 13 32 06 "V5.0.7"`、`FA 07 13 33 04 D5 78 ED 15`

### 4. 还剩的两条路

| 方案 | 风险 | 说明 |
|---|---|---|
| **串口 MITM**（把 `/dev/ttyHS0` 换成 pty，跑代理转发+记录）| **高** | 能拿到全部 MCU 收发，甚至能主动发命令；但代理一旦异常，**触摸和 ACC 关机检测都会失效**（可能导致熄火不断电、电瓶亏电）|
| **外接 CAN/OBD 适配器**（硬件）| 低 | 最稳，能拿到全部车辆 CAN 信号，且不影响盒子原功能 |

**建议**：要真正做车辆数据应用，走硬件 CAN 方案；盒子自身的 MCU 通道不建议动。

---

## 六、当前状态（2026-12-13）

- `MsnCoreApp` 已还原为原版（663,860 B），无任何垫片
- `/usr/lib/mculog.so`、`/data/mcudebug_flag*` 均已删除
- 屏幕、触摸、CarPlay/CarLife 全部正常
- V6 镜像（V3.26.0）：CarPlay + CarLife 均有 vsync 同步，`dithering=1`

---

## 七、空调/车门弹窗的数据来源与可获取信号清单（静态分析）

### 1. 完整链路

```
车辆 CAN
   │
   ▼
APM32 MCU（固件 HONDA23 0112）—— 负责读 CAN、解析成"状态帧"
   │  ttyHS0  115200 8N1
   ▼
MsnCoreApp
   │
   ├─ libMcuCenter：MCUAdapter 系列（帧解析、分发）
   │      ├─ sub 0x24 → AirConditionDlg::setAirConditionEnable()
   │      ├─ sub 0x21 / 0xD1 → QBitArray 位图 → 车门/灯光状态
   │      └─ sub 0x22/0x23/0x33 → MsnEvent 派发
   │
   └─ libMsnCommons：AirConditionDlg（空调弹窗）、车门图形
```

**结论**：盒子**自己不读 CAN**，它只是 MCU 的"显示端"。

### 2. 空调弹窗用到的字段（`AirConditionDlg` 的全部接口）

| setter | 含义 |
|---|---|
| `setAirConditionEnable` / `setACEnable` | 空调总开关 / AC 开关 |
| `setTemperature(float,float)` / `setTemperature(QString,QString)` | **左右温度**（双区）|
| `setTemperatureRange(float,float)` | 温度范围 |
| `setAirVolume(unsigned char)` | 风量档位 |
| `setWindDirect(unsigned char)` / `setWindDirectEx` / `..._right` | **左右风向** |
| `setAutoModeEnable(bool)` | 自动模式 |
| `setCirculationMode(unsigned char)` | 内/外循环 |
| `setDefrostingMode()` | 除霜 |
| `setPTCEnable(bool)` / `setPTCModeVisible` | PTC 加热 |

### 3. 车门弹窗

`sub 0x21` / `0xD1` 是**位图**：把 payload 的一个字节拆成 bit0~bit7，打包成 QBitArray 再派发事件。
实测车门帧：`FA 00 16 30 01 01`（开门）/ `... 01 00`（关门）。

### 4. 盒子里"存在"的车辆信号清单（来自 UI 字符串，说明协议支持）

| 类别 | 信号 |
|---|---|
| 车门/车窗 | 单个车门、全部车门、全部车窗、前部/后部/驾驶员侧车窗、后备箱 |
| 空调 | 见上表（开关/双区温度/风量/双区风向/自动/循环/除霜/PTC）|
| 灯光 | 大灯照明距离调节、动态大灯跟随、变道转向灯、转向前视、车内/车门环境照明 |
| 底盘/行驶 | 手刹、车速（数字显示）、本次里程、行驶里程、档位（Gear Position）|
| 安全 | 驾驶员未系安全带、胎压监测（直接式）、胎压设置 |
| 保养 | 机油保养天数/里程、复位保养周期 |
| 新能源 | 电池状态、电池组状态、单体电池状态、电池号 |
| 提示语 | 空调/制动/启停"需要发动机运行"等状态提示 |

> 注意：这些是**协议/UI 支持**的项；具体这台雅阁实际发出哪些，取决于 MCU 固件。

### 5. 我们能不能拿到？——可行性对照

| 方案 | 可行性 | 风险 | 说明 |
|---|---|---|---|
| **注入 MsnCoreApp 钩协议函数** | ❌ 不可行 | — | 会触发授权降级（demo software + 触摸失灵），与钩子多少无关 |
| **串口 MITM**（pty 桥接）| ⚠️ 可行 | **高** | 能拿到全部收发；桥接异常会导致触摸失效、ACC 关机检测失效 |
| **硬件抓 UART**（USB-TTL 只接 MCU 的 TX + GND）| ✅ 可行 | **低** | 纯被动监听，不影响原链路；需要拆开盒子接线 |
| **外接 OBD/CAN 适配器** | ✅ 可行 | 低 | 标准方案，能拿到全部 CAN 原始信号（车速/转速/门/灯…）|

**最终建议**：想长期用车辆数据，走 **OBD/CAN 硬件**；想在盒子上"顺便读"，用 **UART 被动抓包**（不接线到 TX 就不会干扰）。
两条都不需要再碰盒子的软件授权链路。

---

## 八、2026-12-13 实测：注入方案最终可行（关键修正）

### 1. 之前失败的真实原因（两个，都不是"检测"）

| 症状 | 真实原因 |
|---|---|
| 触摸失灵（无水印）| `dlsym(RTLD_NEXT, ...)` 找不到真实函数 → **帧被丢弃**。`libMcuCenter` 由 `libLinkLibs.so` 在运行时加载，处于**局部作用域**（RTLD_LOCAL），RTLD_NEXT 看不到 |
| demo software 水印 | 每帧 `open/write/close` 写日志，**I/O 开销拖慢协议处理** |

**关键证据**：加载一个**空 .so**（不钩任何函数）时，开/关门完全正常 → **注入本身不被检测**。

### 2. 可行方案（已实测通过）

`tools/mculog3.c` → `mculog3.so`：

- 真实函数解析：`RTLD_NEXT` → **`dlopen("libMcuCenter.so", RTLD_NOW|RTLD_NOLOAD)` 兜底** → 再不行用全路径 `RTLD_GLOBAL`
- 防自递归检查
- 日志 fd **只打开一次**，每帧一次 `write`，十六进制手工编码

实测结果：**开/关门正常、触摸正常、弹窗正常、日志正常记录**（开机 38 帧）。

### 3. 已确认的车辆信号

| 信号 | 帧 | 编码 |
|---|---|---|
| **四个车门 + 后备箱** | `0x16/0x30`，len=1 | **位图**：bit0 驾驶、bit1 副驾、bit2 左后、bit3 右后、bit5 后备箱；`00`=全关 |
| 触摸 | `0x16/0x1F`，len=4 | 坐标/事件 |
| MCU 固件 | `0x13/0x32`，len=18 | ASCII `HONDA23 0112 BT172` |
| MCU 协议版本 | `0x13/0x32`，len=6 | ASCII `V5.0.7` |
| MCU UUID | `0x13/0x33`，len=4 | `D5 78 ED 15` |
| 周期状态 | `0x13/0x13`，len=1 | `08` |
| 未知扫掠流 | `0x13/0x20`，len=5 | 成串出现、数值连续扫掠（疑似面板扫描/触摸原始数据）|

### 4. 仍未解决：空调状态从哪来

实测：空调弹窗**会盖在 CarPlay 上**（说明是盒子自己渲染），且显示**真实车辆状态**。
但用户操作物理空调面板时，**MCU 串口上没有任何对应帧**。

→ 结论：空调数据**不走 MCU 串口**，另有通道（可能是 OEM 主机的 LVDS 边带/其它链路）。
  由于需要反复人工操作车辆才能定位，**暂缓**。

### 5. 下次想继续时的工具（已就绪）

```sh
# 安装（一次性）
sh install-mculog.sh /tmp/mculog.so /tmp/wrap.sh   # 用 mculog3.so
reboot
# 采集：正常用车即可，日志在 /tmp/mcu.log
# 解析：python3 parse_mcu_log.py mcu.log
# 恢复：cp /usr/bin/MsnCoreApp.real /usr/bin/MsnCoreApp && rm /usr/lib/mculog.so && reboot
```

**注意**：日志上限 200000 行；/tmp 是内存盘，长时间采集要留意大小。

---

## 九、公开资料对照：这些帧从哪来（2026-12-13）

### 1. 本田的空调数据本来就不在普通 CAN 上

公开逆向项目的结论一致：本田的**空调/HVAC 状态走"空调面板 ↔ 主机"之间的专用串行总线**，不是通用 CAN。

| 项目 | 内容 |
|---|---|
| [pastudan/honda-reveng](https://github.com/pastudan/honda-reveng) | 用逻辑分析仪抓 **Climate System ↔ Main Dash LCD** 之间的数据，结论是"几个字节直接控制七段数码管显示" |
| [Xelaan/honda-box](https://github.com/Xelaan/honda-box) | 给 FYT 车机做的本田原车音频/空调伴生应用，气候数据由**适配器**上报（fan/温度/风向），分 BSJ/XBS、LZ/HZ 两套 profile |
| [Snow4DV/civic-adapter-platformio](https://github.com/Snow4DV/civic-adapter-platformio) | 思域八代空调适配器，社区已逆向出协议 |
| [chrisuthe 笔记](https://github-wiki-see.page/m/chrisuthe/7870-Projects/wiki/5-Climate-Data-Codes) | 说明解码盒子的分工：盒子做 CAN 侧转换，上层拿盒子串口协议 |

**这解释了我们为什么抓不到空调**：它不在车上那路 CAN 里，而在原车私有总线上。

### 2. 对应到这台盒子

| 现象 | 解释 |
|---|---|
| 车门/后备箱有帧（`0x16/0x30` 位图）| MCU 从车身域读到了门状态，转给 SoC |
| 灯光/档位无帧 | MCU 没有转发（固件里没做，或该车型不支持）|
| 空调有弹窗但无帧 | 空调状态在原车私有总线上；盒子可能通过**另一条链路**拿到，或者 `0x13/0x20` 那串"扫掠流"就是该总线的透传 |

**待验证的假设**：`0x13/0x20`（len=5，成串出现、数值连续变化）很可能就是
**原车私有总线（空调/音频面板）的原始字节透传**，而不是触摸扫描。
若成立，解析它就能拿到空调状态 —— 需要对照本田总线协议（上面的公开项目有部分成果）。

### 3. 下一步（都不需要你反复操作车辆）

| 方案 | 说明 |
|---|---|
| **拿到 MCU 固件并反汇编** | 盒子的 MCU 升级文件由厂商通过 U 盘提供（`auto_upgrade.txt` + `mcu_update.bin` 等）。拿到后可直接看它解析/转发哪些数据，最权威 |
| **对照公开的本田总线协议解析 `0x13/0x20`** | 拿已有日志做离线分析，不需要用车 |
| **逻辑分析仪抓原车私有总线** | 公开项目走的路，需要拆机接线 |

### 4. 目前可确定的能力

- ✅ **车门 + 后备箱**（位图，已完全解码）
- ✅ 触摸、MCU 身份信息
- ❓ 空调（假设在 `0x13/0x20` 透传流里，待解析）
- ❌ 灯光、档位、手刹（未观察到）

---

## 十、主动查询实验（2026-12-13 晚）

### 实验

用 `tools/mcutx`（只写、不改串口参数）**原样重放**应用开机时发过的帧：

```
发送: FA 00 13 59 02 01 00 B3 AF
```

### 结果：MCU 确实回应，但只是重新上报身份

```
FA 00 13 32 12 "HONDA23 0112 BT172"   MCU 固件
FA 00 16 12 04 01 04 0F 00            配置
FA 00 13 30 01 01                     状态
FA 00 13 13 01 08                     状态
```

→ `0x13/0x59` 是**"应用就绪/握手"**类命令，MCU 收到后重发身份与状态块。
**即使主动询问，也没有任何空调/灯光/档位数据。**

### 结论

空调数据**不在 MCU 这条链路上**，MCU 也没有对应的查询接口。

### 未尝试的最后一个方向（零风险）

盒子 SoC 有 `i2c-0/1/2` 三个 I2C 总线。很多 LVDS 视频链路（FPD-Link/APIX）
自带 **I2C 边带通道**，原车主机可能通过它传车辆状态给盒子。

下一步可以**只读扫描 I2C 总线**（不写、不改配置），看是否有设备在周期性传输状态数据。
风险极低（纯读），但需要先写一个 ARM 的 i2c 读取工具。
