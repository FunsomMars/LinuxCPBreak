# 24 · 熄火后屏幕熄灭时间不稳定（分析 + 诊断方案）

> 现象：装盒子后，熄火时屏幕**有时立刻灭，有时要好几分钟才灭**。
> 状态：**已定位排查方向，诊断工具已备好，待上车运行**。

---

## 一、电源链路（已探明）

```
熄火 (ACC OFF)
   ↓  ① 车机线束 / ACC 信号
APM32 MCU（HONDA23 固件）
   ↓  ② ttyHS0 串口协议通知 SoC
MsnCoreApp
   ↓  ③ onPowerOff()：removeAppStates / backAllAppWindow / 发 MsnEvent
SoC 拉 GPIO62（= 模块球 C3，3 针座"孔3"那根线）
   ↓  ④
MCU 切断欧姆龙 G8K 继电器 → 整机断电 → 屏幕灭
```

**关键证据**（本项目早期实测）：
- 3 针座"孔3"接的是球 C3（UART0_RXD/GPIO62 复用），**向它发数据会立刻断电**
- 说明该线就是 **SoC → MCU 的"可以断电了"信号**
- MCU 固件里也有 `uart%d notify mcu update`、`arkdata`、继电器控制等逻辑

---

## 二、两种可能的病因

| 假设 | 机制 | 对应现象 |
|---|---|---|
| **A. 应用清理慢** | ③ 卡住（等 CarPlay 断开/音频排空/NAND sync），GPIO62 迟迟不被拉高 | 熄火后 SoC 仍存活数分钟，屏幕停在盒子画面 |
| **B. MCU 兜底超时** | MCU 在 ACC OFF 后有自己的延时/超时（比如等不到 SoC 信号就等 N 分钟强制断电）| 同上，但根因在 MCU 固件 |
| C. ACC 事件漏收 | ② 没收到，SoC 完全不知道要关机 | 只有 MCU 兜底超时才灭 |

三者共同点：**屏幕亮着的这几分钟里，SoC 很可能还活着**。

---

## 三、决定性诊断：心跳日志

**判读逻辑**：
```
熄火后心跳持续数分钟 → SoC 没断 → 假设 A/B/C 之一（应用或 MCU 拖时间）
熄火后心跳立刻中断   → SoC 已断电 → 屏幕问题在"显示归属"而非电源
```

**工具**：`tools/powerlog-armhf`（静态 ARM 二进制，454 KB）
每 2 秒往 `/data/powerlog.txt` 追加一行并 fsync：
```
<unix时间> <uptime秒> <时:分:秒> g5=0 g62=1 ...
```
断电后文件保留，下次开机读取即可。

**为什么同时记录 GPIO**：ACC 检测用的是 GPIO（`CarSignalsWatch` 走 sysfs GPIO + epoll）。
若有某个引脚在熄火瞬间翻转，就能直接认出 **ACC 信号线**，为后续写"强制断电看门狗"提供依据。

---

## 四、上车执行步骤（约 5 分钟）

1. 连盒子：`nc 192.168.43.1 2323`
2. 传入工具（Mac 侧 `python3 tools/tftpd.py 6969 tools`）：
   ```sh
   tftp -g -r powerlog-armhf -l /tmp/powerlog 192.168.43.21 6969
   chmod +x /tmp/powerlog
   ```
3. 先看一眼有哪些 GPIO 被导出（识别 ACC 线）：
   ```sh
   ls /sys/class/gpio/
   for g in /sys/class/gpio/gpio*/; do echo -n "$g "; cat $g/direction 2>/dev/null; cat $g/value 2>/dev/null; done
   ```
4. 启动记录器（后台，间隔 2 秒）：
   ```sh
   rm -f /data/powerlog.txt
   (/tmp/powerlog /data/powerlog.txt 2 &) 
   ```
5. **正常开车 → 熄火 → 观察屏幕多久灭** → 再上电
6. 把 `/data/powerlog.txt` 取回：
   ```sh
   tftp -p -l /data/powerlog.txt -r powerlog.txt 192.168.43.21 6969
   ```

---

## 五、根据结果的软件优化方向

| 诊断结论 | 可行优化 | 风险 |
|---|---|---|
| **SoC 熄火后仍活数分钟**（应用清理慢）| 写一个**独立看门狗进程**：检测到 ACC OFF 后等待 N 秒，若应用还没发断电信号，就直接拉 GPIO62 强制断电 | 中（需要确认 GPIO62 的 sysfs 操作方式与电平极性）|
| **同上，但根因是 CarPlay 会话拆除** | 在 ACC OFF 时先**关背光/切回原车画面**，让用户视觉上"已熄屏"，清理慢慢做 | 低（只改显示，不动电源）|
| **MCU 兜底超时**（SoC 侧动作正常）| 只能在 MCU 固件里改（厂商掌握），或反过来用看门狗抢在 MCU 之前断电 | 高 |
| **ACC 事件漏收** | 提高 ACC 检测可靠性（GPIO 中断 + 轮询双保险） | 中 |

**优先做"低风险可视化"那一条**：熄火瞬间先关背光/切回原车，即使断电慢，用户也不会看到屏幕亮着。

---

## 六、状态

- [x] 电源链路已探明（SoC → GPIO62 → MCU → 继电器）
- [x] 诊断工具已编译（`tools/powerlog-armhf`，静态、无依赖）
- [x] 诊断步骤与判读表已写
- [ ] **待上车实测**（需要一次正常熄火场景 + 一次复现"几分钟才灭"的场景）
