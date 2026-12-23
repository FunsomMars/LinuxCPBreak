# 28 · 镜像 V7 发布（V6 + 仅关闭雷达显示）

> 产物：`out/v7/`（18 个载荷文件 + `SHA256SUMS`，U 盘刷机包）
> 版本：**V3.27.0.2026-12-23**
> 基底：V6（V3.26.0.2026-12-11），即上一版
> 目标：恢复 V6 的全部功能；只额外保留“关闭盒子雷达卡片显示”，不带任何测试/日志钩子。

---

## 一、V7 相对 V6 的全部差异（逐文件实证）

用 Docker 以 root 分别解包 V6、V7 的 `rootfs.img`，对全部 2215 / 2217 个条目
（普通文件 + 符号链接 + 目录）逐个比较内容 SHA-256、权限位、链接目标：

| # | rootfs 内文件 | V6 | V7 | 说明 |
|---|---|---|---|---|
| 1 | `usr/bin/MsnCoreApp` | 663,860 B 原程序（0777）| **469 B 包装脚本**（0755）| 只给自己注入 `radaroff.so` |
| 2 | `usr/bin/MsnCoreApp.real` | 无 | **新增** 663,860 B（0755）| 即 V6 的原程序（sha256 `63154a0f…49e8cd`），未改动 |
| 3 | `usr/lib/radaroff.so` | 无 | **新增** 7,100 B（0755）| 只导出 `RadarDialog::checkAutoVisible()`，恒返回 0 |
| 4 | `usr/lib/libMsnCommons.so` | `bd108e60…64b40a1f` | `5240a20a…da1329` | 仅 3 个字节：`V3.26.0→V3.27.0`、`Dec 11 2026→Dec 23 2026` |
| 5 | `etc/version` | 132 B | 174 B | 追加一行 `image: V3.27.0 build: 2026-12-23 03:26:36` |

除这 5 项外，其余 **2212 个条目全部内容/权限/链接目标逐字节相同**，包括：
`usr/lib/vsyncshim.so`、`usr/bin/carplay`、`usr/bin/carplay.real`、
`usr/bin/msncarlife`、`usr/bin/msncarlife.real`、`etc/profile`、`etc/ts.conf`、
全部 rcc、config、库。**没有 `mcuwatch.so`、没有日志代码、没有测试钩子。**

### 包内其它文件

`out/v7/` 共 18 个载荷文件，另有校验清单 `SHA256SUMS`。
除 `rootfs.img` 外的 17 个载荷文件中，除 `刷机说明.txt` 外其余 16 个与 V6 **逐字节相同**：

```
ARKSDLDR.bin Nboot.bin Stepldr.bin uboot.bin uboot-env.bin
UpConfig arkdata.ini bootlogo reversingtrack zImage
update userdata.img SHA256SUMS(重算) msn_factory_configs/*
```

`rootfs.img`（100,270,080 B）：
```
V6  6cb27be9bb1fbb4e713a74f855179ef862355d107babc0012cf92d06bcce96bf
V7  7d030a1e9bfee78669f9ab771d5855bcbb90a9bfd5848676f589417a4a7a2a45
```

UBI 几何与 V6 完全一致：Min I/O 2048、LEB 126976、PEB 131072、
总块数 765（数据 763 + layout 2），卷 `rootfs` / vol_id 0 / block count 763。

---

## 二、明确没有改的东西（防刷挂）

| 项 | 状态 |
|---|---|
| `zImage`（内核） | **未改**，与 V6 相同 |
| `uboot.bin` / `uboot-env.bin` / `Nboot.bin` / `Stepldr.bin` / `ARKSDLDR.bin` | **未改** |
| `arkdata.ini`（面板时序 34.07Hz、dithering=1）| **未改** |
| `userdata.img` | **未改**（刷机仍会重置 /data，蓝牙需重配）|
| `msn_factory_configs/` | **未改** |
| `/etc/profile` | 与 V6 完全相同，**无任何 LD_PRELOAD 全局导出** |
| V6 的 CarPlay / CarLife vsync 包装与 `vsyncshim.so` | **原样保留** |
| 触摸 / 音频 / 图片卡片 / 其它 V6 修复 | **原样保留** |

---

## 三、雷达关闭补丁的作用域与回退

`/usr/bin/MsnCoreApp`（包装脚本）内容 469 B：

```sh
REAL=/usr/bin/MsnCoreApp.real
LOG=/usr/lib/radaroff.so
USE=0
if [ -r "$LOG" ]; then
    if LD_PRELOAD="$LOG" sh -c 'exit 0' 2>/dev/null; then USE=1; fi
fi
if [ "$USE" = "1" ]; then
    exec env LD_PRELOAD="$LOG" "$REAL" "$@"
else
    exec "$REAL" "$@"
fi
```

- 只在 **MsnCoreApp 单个进程**注入；不写 `/etc/profile`。
- 先试加载 `radaroff.so`；加载失败就**自动不带垫片运行原程序**（最坏情况只是雷达卡片重新出现，不会起不来）。
- `radaroff.so` 只覆盖符号 `_ZN11RadarDialog16checkAutoVisibleEv`（恒返回 0），
  不写文件、不打印日志、不 hook 协议/解码/回调，不改变雷达数据流和其它 UI。
- 所有 ELF 依赖均为 **GLIBC_2.4**（盒子是 glibc 2.27，兼容）。
- 与 2026-12-21/22 设备上验证过的雷达关闭逻辑一致；V7 只是把这套逻辑做成干净发布版。

回滚：
- 急用：重刷 `out/v6/`（上一版）即回到 V6。
- 只去掉雷达关闭：设备上 `cp /usr/bin/MsnCoreApp.real /usr/bin/MsnCoreApp` 后重启
  （或删掉 `/usr/lib/radaroff.so`，包装脚本自动回退到原程序）。

---

## 四、构建后验证结果（2026-12-23）

- V6、V7 均在 Docker 内以 root 解包，并做全树比较：仅上表 5 项差异；
  可执行文件计数 V6=890 → V7=892（新增 `.real` 与 `radaroff.so`）。
- V7 解包后的 `libMsnCommons.so` 中 `V3.27.0` ×1、`Dec 23 2026` ×1，
  `V3.26.0`/`Dec 11 2026` 均为 0；完整字符串见系统信息。
- `MsnCoreApp.real` 的 sha256 与 V6 的 `MsnCoreApp` 相同；
  解包出的 `radaroff.so` sha256 与 `tools/radaroff.so` 相同（`c82f6ca1…32442`）。
- `tools/radaroff.so` 只依赖 GLIBC_2.4，导出目标 hook 符号，无日志相关字符串。
- 菜单 `shasum -a 256 -c SHA256SUMS` 在 `out/v7/` 与 U 盘上均 **18/18 OK**。

---

## 五、刷机步骤与检查

1. U 盘已准备：单分区 FAT32（MBR），**先拷 `ARKSDLDR.bin`，再拷其余文件**到根目录。
2. 在 Mac 再确认一遍（必须 18/18 OK）：
   ```sh
   cd /Volumes/A31 && shasum -a 256 -c SHA256SUMS
   ```
3. 插上盒子 → 断电再上电，自动进入升级；**刷写期间绝对不能断电**。
4. **刷完拔掉 U 盘**（否则下次上电可能又进升级流程）。
5. 检查：
   - 设置→系统信息：**V3.27.0.2026-12-23**
   - 开机不弹雷达卡片；前雷达触发也不弹
   - 倒车影像正常；CarPlay/CarLife 滑动无撕裂
   - 触摸、声音、图片卡片正常
   - 蓝牙需重新配对（/data 重置，正常）

若刷写过程异常：不要断电反复重启；按既有恢复流程（串口/U-Boot + U 盘）处理。
