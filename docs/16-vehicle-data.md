# 16 · 车辆数据（CAN/MCU）能力盘点

> 来源：`libCanBus.so` 符号与字符串、`libCarReversing.so`、Qt 翻译库、FactoryConfig.ini。
> 方法：纯离线固件分析（未上车实测）。实测步骤见 §5。

---

## 1. 数据链路

```
原车 CAN 总线
   ↓  （盒子线束从原车主机/空调面板后取 CAN）
APM32 MCU（HONDA23 固件）
   ↓  /dev/ttyHS0（高速串口，自有二进制协议，带校验和）
CanBusAdapter（libCanBus.so 插件，进程 = MsnCoreApp）
   ↓  MsnEvent / QVariant
各个 UI 窗口（空调、车门、雷达、车况…）
```

**关键结论：数据不是盒子自己从 CAN 总线抓的，是 MCU 解析后转发给 SoC 的。**
所以「能拿到什么数据的完整集合」= MCU 固件决定的上限，我们只能通过抓 ttyHS0 协议枚举。

---

## 2. 固件框架支持的数据（完整清单）

### 2.1 车辆状态窗口 CarStatusWindow（控件名实证）

| 数据 | 证据（控件/字段名） |
|---|---|
| **四轮胎压 / TPMS** | `labTopLeftTyres` `labTopRightTyres` `labBottomLeftTyres` `labBottomRightTyres` `btnTPMS` |
| **实时车速** | `txtSpeed` `speedWidget` `SpeedValue` |
| **平均油耗 / 瞬时油耗** | `txtAvgConsumption` `txtInstConsumption` `labAvgConsumption` |
| **平均车速** | `txtAvgSpeed` |
| **续航里程（油量）** | `txtRange` `labRange` `labRangeCount` |
| **仪表亮度** | `txtLightValue` `sliderBackLight` `tabBackLight` |
| **电池状态**（EV/电车） | `labBatteryStatus` `txtMaxVoltage` `txtMinVoltage` `Cell temp max` `Cell vol max/min` `Number:` `Cell` `SOC %` |
| **地图温度** | `txtMapTemp` |
| **超速提醒设置** | `radioSpeed40/50/60/70/80` |

### 2.2 车辆设置 CarSetting / DashboardSetWindow

空调类（`setACEnable` `setTemperature` `setAirVolume` `setWindDirect` `setCirculationMode`
`setAutoModeEnable` `setDefrostingMode` `setPTCEnable`）：
- 空调开关、温度、风量、风向、内外循环、AUTO、除霜、PTC 加热

舒适类（翻译库实证）：
- 左右/后 **座椅加热**、**座椅通风**
- 车窗（前部/后部/全部）、中央门锁、驻车后视镜内折、倒车后视镜降低
- 日间行车灯、氛围灯（颜色/亮度/脚步/车顶/环境）、雨天自动行车灯
- 音响音量随速、报警速度
- 保养提醒（机油保养天数/里程、车况检查天数/距离）
- 车辆启停状态、拖车模式、车道保持辅助、变道转向灯、自适应车道导向、泊车制动

### 2.3 倒车/雷达 CarReversing（RadarDialog）

- **倒车雷达各级距离**（`Recv Radar Max Levels:`）
- **倒车轨迹动态线**（`track.png`，`CarTrackImgMaxAngle=40`）
- **四门开关状态图**：`car_door_fl/fr/rl/rr.png`
- **前视 / 右视（盲区）/ 全景**（`EnableRightView` `checkRightViewState`）
- 倒车检测、原车摄像头切换

### 2.4 支持的车型适配器（16 种，说明这套协议是通用的）

`DaoJun_Honda` `Raise_Honda` `Raise_Toyota` `Raise_Nissan` `Raise_GM` `Raise_GAC`
`Raise_Haval` `Raise_Jeep` `Raise_Renault` `Raise_Venucia` `Raise_Volkswagen`
`XBS_Mazda` `OdieBenz` `Huida_ZD` `LiHang_JMCE200N` `XinHang` `XinRi`

（我们这台本田用的是 Raise_Honda 或 DaoJun_Honda 分支）

### 2.5 额外发现：MCU 固件可升级

`can_xinhang.bin` / `can_xinhang_%1.bin` / `/tmp/can_version` / `onStartUpdateMcu`
→ 盒子支持**通过文件升级 MCU 固件**（这也意味着 MCU 行为了解后可以改）

---

## 3. 现在这台盒子「实际」能给什么（判断）

| 数据 | 状态 |
|---|---|
| 空调状态（温度/风量/风向/循环…） | ✅ 已显示（用户确认）|
| 车门开关（四门） | ✅ 已显示（用户确认）|
| 倒车雷达 / 轨迹 | 大概率有（行车有倒车影像）|
| 方向盘按键（SWC） | ✅ 有（`processSWCKey`）|
| ACC 状态 | ✅ 有（`processCarSignalProtocol Acc on/off`，GPIO 检测）|
| 车速 / 油耗 / 续航 / 胎压 | **未知——取决于本田 CAN 是否提供 + MCU 是否转发** |

⚠️ 本田雅阁 10.5 的 AC/车门数据是通过「空调面板后 CAN」取得的，车速/油耗通常在**仪表 CAN**上，
盒子是否接了仪表 CAN 决定这些数据有没有。**必须实测。**

---

## 4. 能做什么新功能（这是重点）

按实现难度和趣味性排序：

### A. 自定义车况卡片/仪表（纯 UI，风险最低）
用现有数据做一个「车况」卡片：
- 四门开关 + 后备箱 + 引擎盖 状态图
- 空调状态一览（温度/风量/内外循环）
- 车速大字号显示（如果车速数据存在）
- 倒车雷达距离条

实现：Qt 卡片插件（参考 `libLauncher-Box.so` 的卡片机制），或先做独立程序全屏显示。

### B. 事件驱动的自动化（很有用）
监听 MsnEvent（ACC/倒车/车门/车速），触发自定义动作：
- **倒车自动降音量 / 切后视**
- **下车自动关空调 / 折叠后视镜**
- **车速超阈值提醒**（已有 radioSpeed 设置项，可做成语音/弹窗）
- **主驾门开 + 未熄火 → 提示**
- 停车超过 N 分钟 → 自动截图记录车位（已有摄像头）

### C. 行车数据记录（黑匣子）
把 ttyHS0 的原始协议**全部录下来**存到 U 盘/内部存储：
- 事后可分析：每次行程的车速曲线、油耗、空调使用
- 结合时间戳做「行程报告」
- 数据脱敏后可做长期车辆健康趋势（电池电压、胎压慢漏）

### D. 与家里/手机联动
盒子有 WiFi，可跑 MQTT/HTTP 客户端：
- 到家自动上报车辆状态（油量/胎压/门窗未关提醒）
- 手机 App/网页实时看车况
- 离家前远程查胎压（车在楼下时）

### E. 反向控制（进阶，要谨慎）
MCU 协议里写方向是有的（`writeCanBusData` `makeCanBusProtocol`）：
- 理论上能发空调/车窗/门锁命令
- **风险高**：写错可能触发原车异常 → 必须在空载/静止下逐步验证
- 建议只做「读」，写留给最后

### F. 数据可视化创作
- 复古机械仪表风格 / 赛道风格 HUD
- 车速 + 转速（如果有）+ 档位 的拟真仪表
- 可做屏保：停车时显示车辆姿态/门状态

---

## 5. 落地第一步：抓 MCU 协议（**已找到内置开关**）

**重大发现**：`libCanBus.so` 里有 `/data/mcudebug_flag` —— 创建这个文件，CanBus 适配器
自动开启协议捕获（`CanBusAdapter::setCaptureEnable(true)` + `ProtocolUtils::setDebugMode`），
**不需要 LD_PRELOAD、不需要改任何系统文件、删文件即关闭**。

已有调试输出示例（说明协议是结构化的）：
```
CanBusAdapter: ...
Recv AirConditioner states: ...
Recv Radar Max Levels: ...
Cell temp max : ...   Cell vol max : ...   Number : ...
```

### 抓取步骤（下次上车时做，全程只读、可回滚）
```
touch /data/mcudebug_flag
# 重启 MsnCoreApp 或重启盒子，让开关生效
# 操作车辆：开空调/关门/挂倒挡/行驶
# 收集输出（stdout→串口，或日志文件）
rm /data/mcudebug_flag     # 关闭
```

然后我按协议解析出「地址-字段-编码」表，就能写自定义程序读所有数据。

---

## 6. 风险边界

| 动作 | 风险 | 许可 |
|---|---|---|
| 读协议（捕获取数据） | 极低 | ✅ 随便做 |
| 显示数据（自定义 UI） | 低 | ✅ |
| 事件驱动动作（音量/后视） | 中（可能干扰原车） | ⚠️ 逐项验证 |
| 写 CAN（控制空调/车窗/门锁） | 高 | ❌ 最后做，且需空载验证 |
| 升级 MCU 固件 | 高（刷坏 MCU = 盒子彻底废） | ❌ 不做 |
