# 26 · 车辆数据研究（进行中）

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
