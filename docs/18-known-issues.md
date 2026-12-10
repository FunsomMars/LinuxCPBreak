# 18 · 已知问题与修复（持续记录）

---

## 问题 1：CarPlay 声音只在手机扬声器，工厂模式里「disable phone link audio」默认勾选

**现象**
设置 → 工厂模式 → 手机互联设置 → `disable phone link audio` 默认处于勾选状态。
CarPlay 连接后，音频无法选为 CarPlay 音源，声音只能从手机扬声器发出。
必须手动取消勾选才正常。

**根因（已定位）**

| 项 | 值 |
|---|---|
| 配置键 | `DisablePhoneLinkAudio`（MsnCoreApp 中确认） |
| 语义 | `1` = 禁用手机互联音频（勾选）；`0` = 正常由盒子出声 |
| 默认行为 | **键不存在时按 1 处理** → 因此默认勾选 |
| 运行时配置 | `/data/msncfg/FactoryConfig.ini`（由 `MsnFirstInit` 从模板复制） |
| 模板 | `/msnprofile/FactoryConfig.ini` —— **根本不含这个键** |

所以只要 `/data` 被清空（刷机、或本次事故救援时 `nand erase` userdata），
就会回到模板 → 无键 → 默认禁用 → 声音留在手机。
手动取消勾选只写进 `/data`，**下次擦数据/刷机又回来**。

**修复**
把 `DisablePhoneLinkAudio=0` 显式写进**模板**（和运行时配置）。
脚本：[tools/fix-audio-default.sh](../tools/fix-audio-default.sh)

```sh
# 在盒子 shell 里
sh /data/fix-audio-default.sh
# 重启生效
```

脚本行为：备份 → 模板有键则改值、无键则追加 → 同步运行时配置 → `sync`。
只追加/替换一行，不删改任何现有内容。

**长期修复**
重建 `out/usb/rootfs.img` 时同样把该键写入模板，此后出厂即正确。
（原厂包仍在 `fw/honda/22款10.5代雅阁英仕派10.25寸屏-17型号定制APP/`，
可用 `tools/build_image.sh` 重新打包。）

**同类风险**
任何「键不存在时取默认值」的配置项，在 `/data` 被清空后都会回到厂商默认。
本次事故用 `nand erase` 清过 userdata，因此这类问题可能不止一个。
**建议**：恢复后逐项核对工厂设置页的每一项是否与用户预期一致。

---

## 问题 2：CarPlay 滑动不跟手（慢半拍）

见 [docs/17-carplay-latency.md](17-carplay-latency.md)。
头号嫌疑是 `/etc/ts.conf` 的 `variance delta=30` + `dejitter delta=100` 触摸滤波。

---

## 问题 3：CarPlay 专辑封面等渐变区域有"水波纹"

- 静止时图案固定不动，切歌才变 → **空间性伪影**（不是时间性闪烁）
- 已排除：`CARPLAY_NS_LEVEL`（那是麦克风降噪，与视频无关）
- 待验证：抓 fb4 原始帧，判断伪影在帧缓冲里（→ 流/缩放问题）还是只在屏幕上（→ 面板）
- 工具已就绪：`cat /dev/fb4` + tftp 上传 + `fb2png` 转换

---

## 问题 4：亿连（ECLink）卡片缺图标/背景

- 激活被 `CarbitECSDK::LicenseManager` 拦住（需卖家授权，不做破解）
- 卡片资源缺失（`libSetting.so` 标签表只有 CarLife/Android Auto/HiCar 等条目）
- 状态：搁置

---

## 问题 5：功能卡片里没有「图片查看」

**排查结论**

| 检查项 | 结果 |
|---|---|
| `libPhoto.so` 是否存在 | ✅ 存在（63KB），提供 `ImageViewerPlugin : MsnPlugin` + `createMainWindow` |
| 依赖是否齐全 | ✅ 全部满足（Qt4.7.4 在 `/usr/local/Qt4.7.4/lib`）|
| 卡片图标是否存在 | ✅ `launcher` 资源里有 `phote_di_n.png` / `phote_di_h.png`（**厂商把 photo 拼成 phote**）|
| 启动器是否认识该图标名 | ✅ `libLauncher-Box.so` 里有 `phote_di_` 字符串 |
| `libMsnCommons.so` 应用注册 | ✅ 注册了 `Photo` |
| 启动器如何决定显示 | 通过 `MsnApplication::getTag(AppTagId, QVariant)` 查询开关 |
| 配置键 | `EnablePhoto`（MsnCoreApp 中确认，与 `EnableMusic` / `EnableVideo` 并列）|
| 当前配置 | **没有 `EnablePhoto` 键 → 默认关闭 → 卡片不显示** |

**修复**
在 `/msnprofile/FactoryConfig.ini` 的 `[General]` 段加 `EnablePhoto=1`，重启生效。

```sh
mount -o remount,rw /
cp /msnprofile/FactoryConfig.ini /msnprofile/FactoryConfig.ini.pre-photo
sed -i 's/^AutoStartCarLink=1/AutoStartCarLink=1\nEnablePhoto=1/' /msnprofile/FactoryConfig.ini
sync
reboot
```

**注意**：图片应用资源包只有 `Photo-1024x600.rcc` / `Photo-800x480.rcc`，
没有 1920×720 版本。启动器按 `getMostSimilarSRCCode()` 选最接近的分辨率**放大显示**，
所以界面可能有轻微模糊，但功能可用。

**已执行状态**：2026-12-07 20:5x 已加 `EnablePhoto=1` 并重启，待目视确认卡片是否出现。


---

## 更正：图片应用**支持 PNG**（此前结论错误）

**曾经的错误判断**：看到 `/usr/local/Qt4.7.4/plugins/imageformats/` 下只有
`libqjpeg.so` / `libqgif.so` / `libqico.so`，没有 `libqpng.so`，就断定"PNG 不支持"。

**实际情况（objdump NEEDED + 符号实证）**：
```
libQtGui.so.4  NEEDED  libpng15.so.15
libQtGui.so.4  导入    png_create_read_struct / png_get_IHDR / png_get_image_width …
```
说明这套 Qt 4.7.4 是用 `-qt-libpng` 编译的，**PNG 处理器内建在 libQtGui 里**，
不是插件形式。所以 **PNG 可以正常打开**。

**用户实测确认**：同一张图的 `.jpg` 和 `.png` 两个版本都能在车机上正常打开。

**教训**：判断"某格式是否支持"不能只看插件目录——Qt 的图片处理器既可以做成
插件（`plugins/imageformats/*.so`），也可以静态编进 `libQtGui`。
正确做法是查 `libQtGui` 的 NEEDED 与导入符号（或直接在设备上试）。

`tools/png2jpg.sh` 因此**不再必要**，保留仅为可选的批量转换工具（例如减小文件体积）。


### 最终结论（2026-12-08 已修复）

**真正原因有两个，叠加在一起：**

1. **资源名漏了扩展名**——注入时写成 `phote_di_n`，而原版资源名是 `phote_di_n.png`，
   哈希与查找键都不匹配，资源在包里却永远找不到。
2. **破坏了子节点有序性**——Qt 对同一目录的子节点做二分查找，
   原版严格按 `qt_hash(name)` 升序；我把新节点追加到末尾，
   顺序破坏后连**原本正常**的蓝牙/前视/右视卡片也丢了图（"越加越坏"）。

**修复后实测**：图片卡片正常显示，其余卡片不受影响。

详见 [docs/21-rcc-lessons.md](21-rcc-lessons.md)。工具：`tools/rcc_add.py`（含哈希排序与自检）。

---

## 问题 3 补充：水波纹的排查进展（2026-12-08）

**用户补充的关键现象**：**只有纯色背景能看出来**，其余有内容的页面不明显。

这个现象**基本排除"视频压缩噪声"**（压缩噪声在有纹理处更明显），
指向**显示链路本身**（面板位深/抖动、LVDS、扫描时序）。

**已确认的数据**：
- 面板 1920×720，32bpp，stride 7680，刷新 34.07Hz（原厂）
- 流库收到的目标分辨率：`ScreenStreamSetWidthHeight(ctx, 1920, 720)` = 面板原生，**无放大**
- `arkdata` 启动日志：`dithering:0`（抖动关闭）

**排查受阻的一点**：读 `/dev/fb4` 得到的是**垃圾数据**——
`arkapi_set_fb_addr` 把显示层指向了解码器的 `/dev/mem` 外部缓冲，
画面不在 fb 的 smem 里，所以无法用 `cat /dev/fb>4` 抓到 CarPlay 画面。

**下一步（用盒子自己的 UI 渲染做对照，绕开 CarPlay）**：
把壁纸换成纯色 PNG（`/data/msncfg/user_wallpaper.png` + `Setting.config` 的 `Wallpaper=`），
重启后观察主界面背景的纯色区域：
- **纯色也有波纹** → 显示链路问题（面板/LVDS/抖动），与 CarPlay 无关
- **纯色干净** → 回到 CarPlay 流的方向再查

（该测试已配置好但**尚未观察**；且 U 盘留在机器上导致开机走了升级流程，
`/data` 可能被重置，测试需重新配置。）

---

## 问题 3 · 水波纹：已定位并修复主要部分（2026-12-10）

### 决定性实验

用**壁纸**（UI 自己渲染，绕开 CarPlay 和图片应用）显示一张"上半纯色 / 下半缓渐变"的测试图：

| 区域 | 现象 |
|---|---|
| 上半纯色 | 干净 |
| **下半缓渐变** | **明显色带/阶梯 + 波浪纹** |

→ 证明显示链路存在**量化（位深不足）**问题，与 CarPlay 无关。
也解释了用户"只有纯色背景能看出来"的观察：iOS 音乐页的所谓"纯色"其实是极淡的渐变。

### 根因

面板是 18bit 级（6bit/通道），而**抖动（dithering）是关闭的**：

```
U-Boot 启动日志：dithering:0
arkdata.ini    ：没有 dithering 键 → 默认 0
```

### 修复

`arkdata.ini` 的 `[DISPLAY_INTERFACE]` 段增加：
```
dithering=1
```
（U-Boot 支持该键，取值 0/1，开机时写入显示控制器）

**实测结果**：渐变区的色带/阶梯**明显减少/消失**。

### 排除项（已用数据证明）

| 假设 | 结论 |
|---|---|
| 流分辨率低被放大 | ❌ 解析 AVCC 里的 SPS：**1920×720**，`crop=(0,0,0,0)`，**4:4:4**，High profile L4.0 —— 与面板 1:1，无缩放 |
| 视频层对比度被抬高 | ❌ `videoContrast/Brightness/Saturation` 全为中性默认 |
| 图片应用读不到 U 盘 | 另有原因（索引库 0 条），但 USB 挂载本身正常 |

### 残留

打开抖动后，CarPlay 歌曲页仍有**轻微**波纹。
由于已确认无缩放，这部分属于 **H.264 在平滑渐变上的量化/去块痕迹**（编码器侧，盒子无法控制）。

### 诊断工具（本次新增）

垫片 `vsyncshim.c` 增加了两个诊断钩子（结果只写 /tmp，几 KB）：
- `ScreenStreamSetWidthHeight` → 记录流目标分辨率
- `ScreenStreamSetAVCC` → dump AVCC extradata（含 SPS，可解出真实编码分辨率）
- `PushFrame` → dump 前 3 帧码流

下次想确认编码参数，直接 `cat /tmp/avcc.hex` 解析即可，无需重新部署。

---

## 问题 6：图片/音乐/视频应用读不到 U 盘文件（关键：扩展名必须大写）

### 现象

U 盘挂载正常（`/dev/sda1 → /media/udisk/p1`，盒子能看到文件），
但图片应用里**是空的**，索引库 `/data/msncfg/ImageFileList.sqlite` **0 条记录**。

### 根因（反汇编实证）

`MsnCoreApp` 的 `MediaFileScanner::getFilterPattern(MediaFileType)` 用一组**大写**扩展名
拼成正则，交给 `QRegExp` 去匹配 `QFileInfo::suffix()`：

```
正则形如:  JPG$|BMP$|JPEG$|PNG$|GIF$        （分隔符 "$|"，末尾追加 "$"）
音乐: MP2 MP3 WMA M4A FLAC APE OGG AC3 AAC WAV AMR RA AU MMF
视频: AVI MP4 MPG M4V MKV 3GP ASF MOV MPEG VOB TS WMV RM RMVB DIVX FLV OGM DAT
```

`QRegExp` **默认区分大小写**，且模式带 `$` 锚点 → 扩展名必须**全大写且完全匹配**。

所以 `photo.png`（小写）→ `suffix()="png"` ≠ `PNG` → **被过滤掉**。

### ★ 更正（2026-12-10 晚）：真正的原因是「不支持 PNG」，与大小写无关

运行时埋点（拦截 `open/opendir/readdir64_r/QRegExp`）实测：

```
readdir64_r(/media/udisk/p1) -> 1_flat_blue.png        ← 目录项读到了
（之后没有任何 stat / 正则匹配 → 直接被丢弃，未入索引）
```

而把其中一张图复制成 `photo_like_640.jpg`（内容其实是 PNG）后，**只有它出现在图片应用里**。
再查 Qt 插件目录：

```
/usr/local/Qt4.7.4/plugins/imageformats/
    libqgif.so   libqico.so   libqjpeg.so       ← 没有 libqpng.so
```

**这个固件根本没打包 PNG 解码插件**，所以 `.png` 一律无法显示；
Qt 内建支持的只有 BMP / PNM / XPM / XBM，插件提供 JPEG / GIF / ICO。

### 规则（更正版，以此为准）

| 格式 | 是否可用 | 依据 |
|---|---|---|
| **JPG / JPEG** | ✅ | `libqjpeg.so` |
| **GIF** | ✅ | `libqgif.so` |
| **ICO** | ✅ | `libqico.so` |
| **BMP** | ✅ 且**无损** | Qt 内建 |
| **PNG** | ❌ **不支持** | 缺 `libqpng.so` |

→ 给这个车机准备图片：**用 JPG 或 BMP**；做无损对比测试用 **BMP**。
→ 大小写**不影响**（`photo_like_640.jpg` 就是小写，正常显示）。

### （已作废）旧结论：扩展名必须大写


| 用途 | 扩展名写法 |
|---|---|
| **U 盘里的媒体文件**（图片/音乐/视频）| **必须大写**：`.PNG` `.JPG` `.JPEG` `.BMP` `.GIF` / `.MP3` `.FLAC` … / `.MP4` `.MKV` … |
| **U 盘刷机包**（`zImage` `rootfs.img` `update` `ARKSDLDR.bin` …）| **必须小写**（引导器按小写文件名查找）|

两者规则相反，容易混，注意区分。

### 另一个坑：vfat 改大小写是空操作

vfat 大小写不敏感，"把 `a.png` 改名成 `A.PNG`" 会返回成功但**名字不变**。
必须先改成临时名，再改成目标名：

```sh
mv a.png tmp_a
mv tmp_a A.PNG
```

### 生成素材时的约定

以后为 U 盘生成的测试图/音频/视频，**直接用大写扩展名命名**，不要再事后改名。

### 问题 6 续：运行期诊断方案（待上车执行）

大写扩展名改完后仍然列不出，说明还有别的条件。已排除/确认的：

| 检查 | 结论 |
|---|---|
| U 盘挂载 | 正常：`/dev/sda1 → /media/udisk/p1`（vfat, rw）|
| 盒子能看到文件 | 正常（`ls` 有文件）|
| 扫描器是否递归子目录 | **会递归**（`scannerFiles` 内部自调用一次）|
| 扩展名正则 | 由大写格式串拼成（`JPG$|BMP$|...`），大小写敏感性尚未 100% 确认 |
| 工厂开关 | FactoryConfig 里没有媒体扫描开关 |
| mdev/rcS 挂载脚本 | 没有；U 盘由应用自己挂载 |

**结论**：必须看运行期它到底打开了哪些目录/文件。为此备好了只读日志垫片。

#### 工具（已编译，均只要求 GLIBC_2.4）

| 文件 | 作用 |
|---|---|
| `tools/msnlog.c` → `tools/msnlog-armhf.so`（7,952 B）| 拦截 `open/opendir/access/stat/lstat`，只记录含 `/media`、`/udisk`、`/msncfg` 的路径到 `/tmp/msnlog.txt` |
| `tools/msncoreapp-wrapper.sh` | 把 `MsnCoreApp` 换成包装脚本（原程序改名 `MsnCoreApp.real`），只对该进程注入垫片；**垫片加载失败会自动透传** |

#### 上车部署步骤

```sh
# 1) 装垫片与包装脚本（rootfs 需临时可写）
mount -o remount,rw /
# tftp 传两个文件到 /tmp 后：
cp /tmp/msnlog.so       /usr/lib/msnlog.so && chmod 755 /usr/lib/msnlog.so
cp /tmp/MsnCoreApp      /usr/bin/MsnCoreApp.real   # 先备份原程序（若不存在）
cp /tmp/msncoreapp-wrapper.sh /usr/bin/MsnCoreApp && chmod 755 /usr/bin/MsnCoreApp
sync

# 2) 预检（必须通过）
LD_PRELOAD=/usr/lib/msnlog.so sh -c 'exit 0' && echo OK

# 3) 重启，然后插 U 盘、打开图片卡片
rm -f /tmp/msnlog.txt

# 4) 取回日志
cat /tmp/msnlog.txt        # 或 tftp 拉回
```

#### 判读

| 日志表现 | 结论 |
|---|---|
| 只出现 `opendir(/media/udisk/p1)` 但没有对具体文件的 `stat/open` | 扫描器读到了目录但把文件全过滤掉了 → 看过滤条件（扩展名/大小/类型）|
| 出现 `opendir(/media/udisk)` 而没有进 `p1` | 扫描根路径不对 → 需要把分区挂到扫描根 |
| 完全没有 `/media` 相关记录 | 扫描任务压根没被触发（挂载事件/线程问题）|
| 有 `open(...PNG)` 但 DB 仍 0 行 | 数据库写入失败（/data 空间或权限）|

#### 回滚

```sh
cp /usr/bin/MsnCoreApp.real /usr/bin/MsnCoreApp
rm -f /usr/lib/msnlog.so
```

---

## 问题 3 · 最终结论：面板是 18bit，残留阶梯是硬件极限（2026-12-10）

### 实验：尝试切到 24bit LVDS

把 `LVDSCfg` 从 `0x1E0FC`（原值）改为厂商模板里列出的另一个 LVDS 有效值 `0x160FD`，
其余参数（`Format=7`、`CLKFreq=255000000`、`dithering=1`）不变。

**结果：画面能同步出图，但颜色全部错乱** → 立即回滚。

### 判读

- `0x160FD` 显然是 LVDS 的**另一种位映射**（几乎可以确定是 24bit 映射）
- 面板按 `0x1E0FC` 的 18bit 映射解析，位平面对不上 → 颜色错
- **反证：这块面板是 18bit（6bit/通道）**，物理上只有 64 级灰阶

### 因此

| 结论 | 说明 |
|---|---|
| 显示链路已到硬件上限 | 64 级灰阶是物理限制 |
| `dithering=1` 是最优设置 | 用空间抖动模拟更多级，**大幅**减少色带 |
| 残留的轻微阶梯无法消除 | 抖动只能掩盖，不能增加实际色阶 |
| 不要再试其他 `LVDSCfg` 值 | 位映射不匹配会导致颜色错乱，收益为零 |

### 与水波纹的关系

- **显示链路的色带** → 已用 `dithering=1` 解决（从"明显阶梯"降到"轻微"）
- **CarPlay 歌曲页的波纹** → 独立原因：编码器在静态渐变上压低码率（实测静态 ≈1.6 Mbps，
  动态可达 19 Mbps），属手机侧编码，盒子无法干预
- 已用 SPS 解析确认编码分辨率为 **1920×720 4:4:4**、与面板 1:1，排除缩放
