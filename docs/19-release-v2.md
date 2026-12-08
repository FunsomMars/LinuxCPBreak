# 19 · 镜像 V2 发布（触摸延迟 + 音频默认值）

> 产物：`out/v2/`（U 盘刷机包，18 个文件）
> 构建日期：2026-12-07
> 基底：当前已在盒子稳定运行的 V1 镜像（含调试钩子、`CARPLAY_FPS=30`）
> **本镜像不含任何 `LD_PRELOAD`**（上次变砖根因，已二次校验）

---

## 1. 变更清单（只有 3 处）

| # | 文件 | 变更 | 目的 |
|---|---|---|---|
| 1 | `rootfs:/etc/ts.conf` | 删除 `module variance delta=30` 和 `module dejitter delta=100` 两行 | 修 **CarPlay 滑动不跟手** |
| 2 | `rootfs:/msnprofile/FactoryConfig.ini` | 首行新增 `DisablePhoneLinkAudio=0` | 修**声音留在手机**（模板兜底） |
| 3 | `msn_factory_configs/FactoryConfig.ini`（包内文件） | `DisablePhoneLinkAudio=1` → `0`；新增 `EnablePhoto=1` | 修**声音留在手机** + **图片卡片缺失** |
| 4 | `rootfs:/msnprofile/FactoryConfig.ini` | 新增 `EnablePhoto=1` | 图片卡片（模板兜底） |

**未改动**：内核、U-Boot、arkdata（显示时序仍为出厂 34.07Hz）、reversingtrack、
userdata、bootlogo，以及 rootfs 里其余 **965 个文件（逐字节相同）**。

---

## 2. 为什么这两处都要改

```
刷机时:  msn_factory_configs/FactoryConfig.ini  → 复制到 /data/msncfg/   ← 真正生效的
         （原值 =1 → 勾选 → 声音留手机）

兜底:    /data 被清空时 → MsnFirstInit 从 /msnprofile/FactoryConfig.ini 复制
         （原本没这个键 → 代码 fallback 默认 =1 → 又回到勾选）
```

两处都写 `0`，无论走哪条路径默认都是正确的。

---

## 3. 验证结果（构建期自动化）

### 3.1 文件级对比（旧镜像 vs 新镜像）

| 检查项 | 结果 |
|---|---|
| 文件总数 | 967 → 969（新增 2 个 `*.vendor` 原厂备份）|
| 内容差异 | **仅 2 个文件**：`etc/ts.conf`、`msnprofile/FactoryConfig.ini` |
| 其余文件 md5 | **全部一致**（965 个逐字节相同）|
| 符号链接 | 1130 → 1130，**集合完全一致** |
| 文件权限 | 除补丁文件外**无差异** |
| 可执行文件数 | 883 → 883 |
| `bin/busybox` | `-rwxr-xr-x`，514900 字节 ✓ |
| `usr/bin/shellsrv` | `-rwxr-xr-x`，473004 字节 ✓ |
| `usr/sbin/telnetd` | 符号链接 → `../../bin/busybox` ✓ |

### 3.2 补丁自检（构建脚本内强制断言）

```
/etc/ts.conf:  生效配置 = module_raw input / module pthres pmin=1 / module linear
                断言：module_raw 在、module linear 在、variance/dejitter 已删净
FactoryConfig: DisablePhoneLinkAudio=0 位于全局区第 1 行（首个 [段] 在第 18 行）✓
安全断言：/etc/profile 无 LD_PRELOAD ✓  语法 OK ✓  调试钩子存在 ✓  CARPLAY_FPS=30 ✓
```

### 3.3 镜像结构

| 项 | 旧 | 新 |
|---|---|---|
| 文件大小 | 100,139,008 | **100,139,008**（完全相同）|
| Min I/O / LEB / PEB | 2048 / 126976 / 131072 | 同 |
| 总块数 / 数据块 | 764 / 762 | 同 |
| 卷名 / flags | rootfs / autoresize | 同 |
| 压缩 | LZO | LZO |

### 3.4 校验和

```
rootfs.img  5312046592cde7f832ec52a5643e2cdd7fb570ec03e77010c6f645e34ef01c94
```

全部文件清单见 `out/v2/SHA256SUMS`。

---

## 4. 刷机步骤

1. 把 **`out/v2/` 里的全部文件**（含 `SHA256SUMS`）拷到 U 盘**根目录**
   - U 盘格式：FAT32
   - **不要**放子目录里，`rootfs.img`、`update`、`zImage` 等都必须在根目录
2. U 盘插入盒子的 **USB 口**（就是平时插 CarPlay 线的那个）
3. 屏幕会提示检测到升级 → 确认 → 自动刷写（约 3-5 分钟，**期间不要断电**）
4. 刷完自动重启

> 触发方式说明：本机是 **app 触发**升级（bootloader 不扫描 U 盘）。
> 所以必须等系统起来、屏幕出界面后再插 U 盘。

---

## 5. 刷完后要验证的 5 项

| # | 验证项 | 预期 |
|---|---|---|
| 1 | 屏幕出主界面 | 正常，不再卡 logo |
| 2 | 设置 → 工厂模式 → 手机互联设置 → `disable phone link audio` | **未勾选** |
| 3 | CarPlay 连接后播放音乐 | 声音从**车机音响**出，手机可选 CarPlay 音源 |
| 4 | CarPlay 里滑动列表 | 明显跟手（对比刷前）|
| 5 | `nc 192.168.43.1 2323` | 仍能进 root（调试通道保留）|

### 关于第 4 项（重点）

触摸滤波删掉后，坐标从"移动超过 100 像素才更新"变成**实时上报**。
判断标准：**手指按住列表慢慢拖动，画面应跟着手指连续移动**，而不是顿一下跳一段。

若出现**触控发抖/漂移**（说明面板本身噪声大），两档回退可选：

```sh
# 温和回退（保留轻微滤波）
cp /etc/ts.conf.vendor /etc/ts.conf
sed -i 's/delta=30/delta=5/; s/delta=100/delta=10/' /etc/ts.conf

# 完全回退原厂
cp /etc/ts.conf.vendor /etc/ts.conf
```
改完 `reboot`。

---

## 6. 刷机影响与回滚

### 会被重置的内容
- `/data` 会被重写 → **蓝牙配对需重新来一次**、手动改过的设置项复位
- 这是**必要**的：不重置的话旧的 `/data/msncfg/FactoryConfig.ini`（值为 1）会盖掉新默认值

### 回滚
- 触发前的旧镜像仍是 `out/usb/rootfs.img`（sha256 `114c6676…`），可重新打包刷回
- 更快的单点回滚：`cp /etc/ts.conf.vendor /etc/ts.conf` + `reboot`
- 最坏情况（刷挂）：U-Boot 空格窗口救援（已实战验证）+ 重新插 U 盘刷

---

## 7. 风险声明

| 风险 | 评估 |
|---|---|
| 刷挂 | 低。镜像结构与 V1 完全一致，仅 2 文件变更，UBI 参数相同，U-Boot/内核未动 |
| 触摸失效 | 低。保留 `module_raw input` + `pthres` + `linear`（校准链路不动）；有 `.vendor` 一键回退 |
| 声音仍然不对 | 中。若刷后仍勾选，说明还有第三个配置源，需再查 |
| 断电导致刷写中断 | **中高**。刷写期间绝对不能断电，这是唯一真正的砖风险 |

**建议**：刷机时让车子保持上电（点火或 ACC ON），不要中途熄火。

---

## 8. 实机刷写后验证结果（2026-12-07 20:43）

刷写完成、正常开机、无触控抖动。远程（`nc 192.168.43.1 2323`）实测：

| 验证项 | 实测值 | 结论 |
|---|---|---|
| `/etc/ts.conf` 生效内容 | `module_raw input` / `module pthres pmin=1` / `module linear` | ✅ variance/dejitter 已删除 |
| 工厂配置（生效文件） | `/msnprofile/FactoryConfig.ini` → `DisablePhoneLinkAudio=0` | ✅ 已生效 |
| `CARPLAY_FPS` | `30` | ✅ 未被意外改动 |
| `LD_PRELOAD` 计数 | `0` | ✅ 无历史事故残留 |
| 回滚备份 | `/etc/ts.conf.vendor`（645B）、`/msnprofile/FactoryConfig.ini.vendor`（379B） | ✅ 可一键回退 |
| 进程 | `MsnCoreApp -qws`、`carplay`、`shellsrv` 全部运行 | ✅ |
| 开机时长 | 252 秒（刷写后已重启） | ✅ |
| 触控抖动 | 用户目测**无抖动** | ✅ 面板不需要额外滤波 |

### 一处重要发现：生效的配置文件位置

刷机后**不存在** `/data/msncfg/FactoryConfig.ini`（`/data/msncfg` 下只有
`CarPlayPairList`、`Setting.config`、`btcfg/`）。
全盘唯一的工厂配置是 **`/msnprofile/FactoryConfig.ini`**，
且其内容为**升级包 `msn_factory_configs/` 的版本**（含 `[BlueTooth]`/`[General]`、
`HomeIconLabel="HONDA"`、`AndroidLinkType=7`）——说明升级时该文件被复制到 `/msnprofile/`。

因此：
- **真正生效的是升级包里的 `msn_factory_configs/FactoryConfig.ini`**（已改为 0）✅
- rootfs 模板里那处 `DisablePhoneLinkAudio=0` 被覆盖了，但作为兜底无害（若某次升级不带工厂配置，仍为 0）
- 结论：**两处都改是对的**，本次实际起作用的是包级文件
