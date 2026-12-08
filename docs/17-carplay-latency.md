# 17 · CarPlay 触控延迟（不跟手）优化方案

> 症状：滑动列表不跟手，总慢半拍。
> 方法：固件反汇编 + 链接依赖分析 + 实测数据（34.07Hz / CPU 72% idle）。

---

## 1. 延迟链路拆解

```
① 手指触摸 → 触摸屏 IC（GT9xx/ark1680_ts，~100Hz 采样）
        ↓ /dev/input/event0
② tslib 滤波（/etc/ts.conf）          ← ★ 头号嫌疑，见 §2
        ↓
③ MsnCoreApp TouchScreenReadThread
        ↓ IPC
④ carplay 进程：TouchEvent → HID 报告
        ↓ USB（iAP2）
⑤ iPhone：收到触摸 → 渲染 → H.264 编码
        ↓ USB bulk
⑥ 盒子：HX170 硬件解码（IRQ 24）
        ↓ DMA 直写 framebuffer（arkapi_set_fb_addr，零拷贝）
⑦ carplay_direct_display → arkapi_show_fb（**不等 vsync**，实测反汇编确认）
        ↓
⑧ LVDS 面板扫描输出（34.07Hz，一帧 29.35ms）
```

**已排除的怀疑项（反汇编证实）**：
- ❌ 解码后没有额外的全帧 memcpy（`PushFrame` 里的 memcpy 只拷压缩码流）
- ❌ 显示前不等 vsync（`carplay_direct_display` 只有 mutex + show_fb）
- ❌ 首帧后的 20ms usleep 只执行一次（`[r4,#0xb0]` 标志位，首帧专用）

---

## 2. ★ 头号发现：tslib 触摸滤波在拖慢触摸

`/etc/ts.conf`（实际生效配置）：

```
module_raw input
module pthres pmin=1
module variance delta=30      ← 变化量小于 30 的点被当噪声丢弃
module dejitter delta=100     ← 位移小于 100 的点被当"抖动"丢弃
module linear
```

**`MsnCoreApp` 链接了 `libts-0.0.so.0`（objdump NEEDED 实证）**——所以这套滤波
作用在**每一个**发给 CarPlay 的触摸点上。

含义（1920 宽的屏）：
- **dejitter delta=100**：手指移动 < 100 单位 = **屏幕宽度的 5.2%** 时，坐标不更新
  → 慢速拖动时 UI 迟迟不动，一旦超过阈值突然跳一下 = **"慢半拍 + 不跟手"的典型表现**
- **variance delta=30**：小幅连续移动被判为噪声抑制，进一步增加滞后

这解释了为什么**只有拖拽/滑动难受**，点击却是准的（点击位移超过阈值）。

### 修法
```
# /etc/ts.conf 改为
module_raw input
module pthres pmin=1
module linear
```
（删掉 variance / dejitter 两行）

- 现代电容屏（GT9xx）坐标本身很干净，不需要这两级滤波
- **iOS 侧自己还有触摸平滑**，盒子这层属于重复滤波
- 若删掉后出现零星抖动，可退回中间值：`variance delta=5` + `dejitter delta=10`

**风险**：低。只影响触摸坐标，改回原内容立即恢复；`/etc` 在 rootfs（需 remount rw）。
**收益预估**：这是最可能直接解决"不跟手"的一项。

---

## 3. 第二梯队：帧率与刷新率错配

| 项 | 现状 | 影响 |
|---|---|---|
| `CARPLAY_FPS` | **30** | 手机侧编码上限 30fps → 一帧最多停留 33ms 才被替换 |
| 面板刷新率 | **34.07Hz**（29.35ms/帧） | 帧到达后平均等 15ms、最坏 29ms 才显示 |
| 配拍 | 30fps 内容 / 34.07Hz 面板 = 13:15 | **不规则重复**，主观"卡顿" |

**优化组合**（有取舍）：

| 方案 | 配置 | 收益 | 代价 |
|---|---|---|---|
| A. 只提流帧率 | `CARPLAY_FPS=40` | 编码侧积压减少，触摸响应更快 | 面板 34Hz 跟不上，可能出现重复帧撕裂 |
| B. 流+面板同步提到 40Hz | `CARPLAY_FPS=40` + mtd4 改 40Hz | 配拍规律化，主观最顺 | 已有回滚方案，未知区间需验证 |
| C. 面板精确 30Hz | mtd4 → 44.775MHz | 30fps 内容 1:1 完美 | 触摸延迟不变（面板 33ms/帧） |
| D. 不动 | — | — | — |

**注意**：单纯提刷新率**不会**降低触摸延迟（触摸延迟主要在①②③⑤）。对"跟手"帮助最大的是 §2。

---

## 4. 第三梯队：单核 CPU 争抢

实测滚动时 CPU idle 72%，但 **总在 1 个核上**，任何线程抖动都会变成画面抖动。

| 项 | 现状 | 可做 |
|---|---|---|
| 软件 AEC | `CARPLAY_SW_AEC=1` | WebRTC AEC 在 700MHz 单核上是重负载。**若通话无回声问题，设 0 可释放 CPU**（风险：通话回声） |
| 进程优先级 | 默认 nice 0 | `renice -5 carplay`（运行时，不持久化）减少调度抖动 |
| 音频缓冲 | `CARPLAY_AEC_DELAY=50` | 与延迟相关，非视频路径 |

---

## 5. 需要顺带核对的一项：触摸坐标映射

`send_single_touchscreen_x_y_2_carplay` 负责坐标转换。
若触摸设备分辨率与 CarPlay 虚拟屏不一致（例如触摸 1024×600 映射到 1920×720），
会出现"手指在这儿、光标在那儿"或拖拽比例不对——**另一种"不跟手"**。

核对方法：在 CarPlay 里缓慢从屏幕左上拖到右下，看光标是否与手指同步、是否到达角落。
如果不同步 → 是映射问题，不是延迟问题。

---

## 6. 建议实施顺序（实测驱动）

```
第 1 步（最高优先，最可能治本）
  备份 /etc/ts.conf → 删 variance/dejitter 两行 → 重启 → 上车拖拽对比

第 2 步
  若仍不够：CARPLAY_FPS 30→40，同时把面板提到 40Hz（方案 B）
  （详细数学与回滚见 docs/15）

第 3 步
  若仍有抖动感：CARPLAY_SW_AEC=0 试一次（注意测试通话回声）
  + 运行时 renice

第 4 步
  核对触摸坐标映射（§5）
```

**每步只动一个变量，上车实测后再下一步。**

---

## 7. 诚实的预期管理

CarPlay 有线连接的**固有**端到端延迟约 100–150ms（手机渲染 + 编码 + 解码 + 显示）。
优化的目标不是"零延迟"，而是**消除叠加在固有延迟之上的额外滞后**（tslib 滤波、配拍抖动、CPU 争抢）。

如果加载完 §2 后"跟手"明显改善 → 说明滤波就是元凶。
如果几乎无变化 → 说明延迟主要在手机侧/USB 链路，那就转向 §3 的刷新率与配拍优化。
