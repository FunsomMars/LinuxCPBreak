# 25 · CarLife / OPPO 互联（无线）通道分析与优化

> 触发：用户用 CarLife 通道连 OPPO 手机（手机热点模式无线连接），
> 歌曲界面同样有水波纹，且**歌曲偶尔顿一下**（短促、自动恢复）。

---

## 一、这条通道和 CarPlay 是两套独立实现

| 项目 | CarPlay | CarLife / OPPO 互联 |
|---|---|---|
| 进程 | `/usr/bin/carplay` | **`/usr/bin/msncarlife`**（独立进程，528,460 B）|
| 显示库 | libScreenStream → arkapi_show_fb | **直接调 `arkapi_show_fb`**（链接 libarkcmn）|
| 解码 | libmfc / HX170 | libmfc（`MFCDecode`）|
| 分辨率 | 1920×720 | **1920×720**（用户确认；与面板 1:1，**无缩放**）|

**关键发现**：`msncarlife` 虽然导入了 `arkapi_wait_for_vsync`，
但**翻页前没有调用它** —— 与早期 CarPlay 完全同样的问题。
而当时的 vsync 垫片**只注入给 carplay 进程**，所以 CarLife 一直没被覆盖。

### 处理

给 `msncarlife` 加同样的包装脚本（垫片注入 + 加载失败自动透传）：

```
/usr/bin/msncarlife      623 B   包装脚本
/usr/bin/msncarlife.real 528,460 B  原程序
```

- 设备端即时安装：`tools/install-carlife-shim.sh`
- 镜像持久化：`tools/patch-v4.sh` 已加入该步骤（V6 起自带）

---

## 二、水波纹的结论（与 CarPlay 同源）

CarLife 也是 **1920×720 原生分辨率**，所以波纹**不是缩放造成的**，
而是**视频编码在平滑渐变上的量化痕迹**（CarLife/OPPO互联 的码率通常低于有线 CarPlay）。

显示链路侧已做到位（`dithering=1`，18bit 面板的物理上限），
编码侧盒子无法干预 → **这部分属于该方案的固有上限**。

vsync 垫片能解决的是**翻页不同步导致的撕裂/错位**，对纯压缩痕迹无效。

---

## 三、"歌曲偶尔顿一下" 的排查方向

现象特征：短促、自动恢复 → 典型的**无线链路瞬断/丢包**，不是解码能力问题。

### ~~首要怀疑：AP + STA 共用单天线~~（已排除，2026-12-12）

**用户实测：OPPO Car+ 通过 CarLife 连上后，手机 WiFi 列表里搜不到车机自己的热点。**
→ 盒子在"手机热点模式"下会**关掉自身 AP，纯 STA 运行**，不存在 AP+STA 并发。

（这也意味着：调试通道 `192.168.43.1` 在该模式下会消失，需改用手机热点网段里的盒子 IP。）

### 修正后的怀疑方向

盒子用的是 **RTL8821CU（1×1 单天线）**，而系统同时：

1. 自己开热点（hostapd，5GHz ch36，我们的调试通道也在上面）
2. 连接手机热点（STA，用于 OPPO 互联）

**单天线做 AP+STA 并发时，射频要分时复用**：吞吐减半、延迟抖动，
再叠加我们的调试流量，就会出现"偶尔一顿"。

另外应用里能看到两套地址配置：
```
ifconfig wlan0 192.168.43.1     ← 自身热点
ifconfig wlan0 192.168.2.1      ← 另一种模式
```
若手机热点也用 `192.168.43.x`（部分安卓/OPPO 默认网段），还会**子网冲突**导致路由抖动。

### 诊断脚本

`tools/carlife-diag.sh`（在车上跑一次即可）：

```sh
sh carlife-diag.sh
```

输出：wlan0 地址、`/proc/net/wireless` 链路质量、路由表、hostapd 是否在跑、
ARP 对端、内核无线日志（deauth/disconnect/beacon）、中断。

### 判读

| 现象 | 结论 | 措施 |
|---|---|---|
| hostapd 在跑 + STA 已连接 | 单天线 AP+STA 并发 | 投屏时关掉自身热点（`killall hostapd`），但会失去调试通道 |
| 手机热点与自身热点同网段 | 子网冲突 | 改自身热点网段或投屏时不启用 |
| dmesg 有 deauth/disconnect | 链路重连 | 换信道 / 靠近手机 / 关闭 2.4G 干扰源 |
| 链路质量(dBm) 差、rate 低 | 信号弱 | 调整手机位置 |

---

## 四、下次上车执行清单

1. 装 CarLife 垫片（或直接刷 V6）
2. 打开 OPPO 互联 → 观察撕裂是否消失
3. 跑 `tools/carlife-diag.sh`，记录 hostapd 是否与 STA 并存、有无 deauth
4. 若确认 AP+STA 并发：投屏时临时 `killall hostapd` 再试用（注意会断开调试通道）
