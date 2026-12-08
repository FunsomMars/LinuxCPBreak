# 08 · 显示与互联（CarLink / 帧率 / 水波纹）

> 全部结论来自对本田 C213 固件（build 2025-11-22）的实际解析，标注了出处。
> 需要上机验证的部分单独标了"待验证"。

---

## 1. ICCOA CarLink：协议栈就在固件里

### 证据

| 组件 | 位置 | 说明 |
|---|---|---|
| `ECLink` | `/usr/bin/ECLink` | d-Bus 服务 `com.arkmicro.eclink`，内部调用 **`arkapi_open_carlink_fb` / `arkapi_close_carlink_fb`**——ARK 官方给 CarLink 用的帧缓冲接口 |
| 开关 | `MsnCoreApp::onUSBPhoneStatusChange()` | 内含函数级静态量 `IsEnableECLink`，即"USB 手机接入时判断是否走 ECLink" |
| 配置键 | `FactoryConfig.ini` schema | `EnableECLink` / `AutoStartCarLink` / `AndroidLinkType` / `IPhoneLinkType` / `MirroringLinkType` / `ECLinkUUID` |
| 其它协议 | — | `libhicar.so`（华为 HiCar，内含 WebRTC 回声消除）、`msncarlife`（百度 CarLife）、`mirrlink`（投屏） |

也就是说：**这不是"要不要支持"的问题，而是"开关有没有打开"的问题**。厂商在这套固件里同时装了 CarPlay / HiCar / CarLife / CarLink / 投屏。

### 当前状态

- rootfs 里的 `FactoryConfig.ini` 只有 `AutoStartCarLink=1`，**没有 `EnableECLink`** → 默认未启用。
- 包里那份 `msn_factory_configs/FactoryConfig.ini` 是 `AndroidLinkType=7`，
  rootfs 里那份是 `AndroidLinkType=3` —— 说明该值按车型/运营商配置而变，**枚举含义未知**。

### 怎么开（拿到 root 后）

```sh
# 1) 看 ECLink 有没有在跑
ps | grep -i eclink

# 2) 看它注册的 dbus 服务
dbus-send --system --dest=org.freedesktop.DBus --type=method_call \
  --print-reply / org.freedesktop.DBus.ListNames | grep -i eclink

# 3) 手动拉起，观察输出（这是最快的验证方式）
ECLink &

# 4) 改配置再重启界面
mount -o remount,rw /
sed -i '/^AutoStartCarLink/a EnableECLink=1' /msnprofile/FactoryConfig.ini
killall MsnCoreApp; . /etc/profile
```

**不要一上来就改 `AndroidLinkType`** —— 枚举未知，改错可能让互联菜单消失。
先只加 `EnableECLink=1`，观察界面和日志，再决定下一步。

> 前提：ICCOA CarLink 是**手机端发起、车机端响应**。OPPO 手机要在「Car+ 车机互联」里
> 手动添加设备；盒子这边只负责被连。手机侧不支持，盒子开了也没用。

---

## 2. 帧率：不是"像没有 60 帧"，是**就是 30 帧**

### 铁证

```sh
# /etc/profile
export CARPLAY_FPS=30
```

`/usr/bin/carplay` 会读这个环境变量，把它作为 **CarPlay accessory 声明的显示帧率**上报给 iPhone。
iPhone 按这个能力推流 —— 所以滑动手感必然是 30fps，**和面板刷新率无关**。

### 面板时序有三套预设

| 文件 | 分辨率 | Htotal | Vtotal | 像素时钟 |
|---|---|---|---|---|
| `msnprofile/arkdata.ini` | 1024×600 | 1184 | 626 | CLKDIV1=7 / CLKDIV2=1 |
| `msnprofile/arkdata/arkdata_1.ini` | 1920×720 | 2087 | 748 | 330 MHz, ÷1 ÷5 |
| `msnprofile/arkdata/arkdata_2.ini` | 1280×720 | 1430 | 740 | 330 MHz, ÷1 ÷6 |

实际生效哪一套，**要上机读**（ARK 的分频公式没有公开，我不硬算）：

```sh
cat /sys/class/graphics/fb0/modes        # 或
dmesg | grep -i -E 'lcd|lvds|clk'
```

### 改 60 帧的代价

`CARPLAY_FPS=60` 只是一行，但：

| 分辨率 | 像素率@30fps | 像素率@60fps | 倍数 |
|---|---|---|---|
| 1024×600 | ~22 Mpx/s | ~44 Mpx/s | 2× |
| 1280×720 | ~34 Mpx/s | ~68 Mpx/s | 2× |
| 1920×720 | ~51 Mpx/s | ~102 Mpx/s | 2× |

ARK1680 的 H.264 硬解是否吃得下 1920×720@60 未知。**如果吃不下，表现是"更卡 + 撕裂"**，
比现在更糟。所以建议：**先只提帧率看效果，不行再降分辨率**，一次只动一个变量。

---

## 3. "水波纹"：三种成因，先分诊再动手

`/etc/directfbrc` 里有两个值得注意的设置：

```
vsync-after          # 先翻转再等场同步 —— 容易撕裂
smooth-upscale       # 双线性缩放 —— 细密纹理上容易出摩尔纹
smooth-downscale
no-layers-clear
no-surface-clear
```

| 现象 | 最可能的原因 | 2 分钟验证法 | 对应开关 |
|---|---|---|---|
| 只在**渐变/专辑封面**上出现细密波纹 | H.264 低码率色带（banding） | 全屏显示一张纯灰渐变图；或换**有线** CarPlay 对比 | 提码率/换分辨率，非配置项 |
| **滑动时**出现横向错位条带 | 撕裂（vsync 时机不对） | 慢速滚动列表，看错位是否固定在屏幕某高度 | `vsync-after` → `vsync-before` |
| **整个画面**都有细微抖动/摩尔纹 | 面板时序或缩放不匹配 | 看盒子**自带 UI**（设置页）是否也有 | 去掉 `smooth-upscale`（若无需缩放） |
| 切换界面时出现一次性波纹动画 | UI 过渡特效 | 观察是否只在窗口出现瞬间 | `DisableWindowEffect=1` |

> `DisableWindowEffect` 是 `MsnCoreApp` 确实在读的配置键（schema 里存在）。
> 如果那个"水波纹"是界面切换的动效，加这一行就能关掉。

---

## 4. 建议顺序：先上机，再调参

**不要把没验证的显示参数塞进这次刷机。** 理由：

1. 现在的镜像已经逐文件校验过，唯一变量是"多了两个 shell 通道"——风险最低。
2. 显示参数（帧率/分辨率/vsync）需要**看效果再调**，一轮一轮试；
   上机改 `/etc/profile` 一行 + `killall MsnCoreApp` 就能生效，比重刷快得多。
3. 刷机有断电/拔盘的操作风险，能少刷一次就少刷一次。

所以：**先刷现在这版拿 root**，然后：

```sh
mount -o remount,rw /
sed -i 's/CARPLAY_FPS=30/CARPLAY_FPS=60/' /etc/profile
killall MsnCoreApp; . /etc/profile
# 观察 30 秒：更顺了？还是更卡/撕裂了？
```

不满意就改回 30，零成本。等确定了最佳参数，再决定要不要固化进镜像。
