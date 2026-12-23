# 29 · OPPO Car+ / CarLife 无线偶发断联（现场记录 2026-12-23）

> 症状：有时无线 CarLife（OPPO Car+）断联；之后在车机点 CarLife 卡片，
> 反复“正在连接 CarLife → 连接 CarLife 失败”，必须在手机上手动点连接才恢复。
> 2026-12-23 在 V7（V3.27.0）实机上手到现场，并已装只读看门狗等下一次。

---

## 一、已经拿到的断联现场（uptime 556 s）

| 项目 | 正常时（uptime ~297）| 断联后（uptime 556，用户报告“又断了”）|
|---|---|---|
| `wlan1` | `wpa_state=COMPLETED`，10.64.236.211 | **仍然 COMPLETED，IP 不变** |
| 信号 | -35 dBm，5745 MHz，434 Mb/s | **-37 dBm** |
| ping 手机 10.64.236.102 | 通 | **通，2/2，3.2 ms，0% 丢包** |
| ARP / 默认路由 | 正常 | 正常，同一 BSSID / 网关 |
| `msncarlife.real` | PID 914，**Threads 7** | PID 914 仍在，**Threads 1** |
| VmSize / VmRSS / VmData | 66108 / 5752 / 53328 kB | **48372 / 5456 / 35728 kB** |
| msncarlife 的 TCP 连接 | **6 条 ESTABLISHED** | **0 条**（fd 9~14 全没了，只剩 fd 8 常驻 socket）|
| 内核 dmesg | 正常 | **没有 wlan1 deauth/disassoc/断链记录** |

正常时 6 条连接（都是盒子主动连手机，本地临时端口 → 手机 10.64.236.102）：

```
7240 (0x1C48)
8240 (0x2030)
9240 (0x2418)
9241 (0x2419)
9242 (0x241A)
9340 (0x247C)
```

wlan1 字节计数：uptime 297 时 RX 32,210,235 / TX 10,772,231；断联后 uptime 556 时
RX 45,125,956 / TX 18,595,820，之后只增加 ping 和调试壳的几 KB。

### 点 CarLife 卡片重试时

观察到一个临时 TCP 连接：

```
10.64.236.211:<临时端口> → 10.64.236.102:7240   状态 02 = SYN_SENT
```

约 20 秒后被系统撤掉，**没有收到 SYN-ACK**；期间 wlan1 仍 COMPLETED、手机仍可 ping。
这与用户看到的现象一致：车机 UI 的“重试”只能尝试连手机 7240，但手机侧 Car+ 服务此时
**没有在监听**，所以必然“连接 CarLife 失败”。手机上手动点连接后，手机端重新起服务，
才恢复 6 条连接。

---

## 二、当前结论（已证实 / 未证实）

**已证实**

1. **不是 Wi-Fi 链路断、不是信号弱、不是网络不可达**：断联后 Wi-Fi 仍关联、IP 未变、
   手机仍可 ping 通（3 ms、0 丢包）；内核无 deauth。
2. **断的是上层会话**：`msncarlife.real` 把 6 条数据 TCP 和 6 个工作线程都销毁了
   （7→1 线程，内存回落到初始态），但进程没死、UI 进程也没死。
3. **车机侧点卡片重试无法恢复**：只会对手机 7240 发起 SYN，手机侧没人应答。
   因此问题不在“车机 UI 不重试”，而是手机侧 Car+ 的监听在断联后已经不在了。

**未证实（下次现场要抓）**

- 到底是手机先关闭 socket/监听，还是盒子先 `msncarlife` 收到对端 FIN/RST 后超时拆链。
- 手机 Car+ 服务为什么停：Car+ 自身超时/异常退出、ColorOS 后台省电/清理、
  手机 WLAN 助理/热点策略，还是别的触发。
- 拆链前最后几秒的流量/心跳是否先停（若停→更像手机端先断；若一直有流→端口被重置/监听关闭）。

---

## 三、已部署的现场看门狗（只读，不干预业务）

- 脚本：`/data/oppo-watch.sh`（源码 `tools/oppo-watch.sh`，4,884 B）
- 日志：`/data/oppo-watch.log`（/data 有 ~2.9 MB 可用；>400 KB 时旧文件转 `.1`）
- 当前运行 PID：4477（uptime 1050 起），`/tmp/oppo-watch.pid`
- 开机自启：已向 `/msnprofile/msnexport` 追加（rootfs 写完已 remount ro）：
  ```sh
  if [ -x /data/oppo-watch.sh ]; then
      ( trap "" HUP; exec /data/oppo-watch.sh </dev/null >/dev/null 2>&1 ) &
  fi
  ```
  `sh -n` 已过，`/data` 是持久分区；未重启验证（本次是手动启动并确认 shell 断开后仍在）。
- 每 1 秒采样：`wpa_cli status` 的 state/IP、msncarlife PID/Threads、
  ESTABLISHED 且非 2323 的 TCP 数（sock）、SYN_SENT 数（syn）、wlan1 RX/TX 字节。
- 状态变化立即写 `EVENT ...` 并追加快照：wpa 状态、iwconfig、ifconfig、
  /proc/net/wireless、TCP 表、msncarlife status/fds/tasks、ps、dmesg（相关尾部）。
- 每 30 秒一条 `HB state=... pid=... threads=... sock=... syn=... rx=... tx=...`。
- 纯读取核与 sysfs，只写 /data 一个日志；不改业务进程、不重启服务。

回滚：重刷 V7；或 `mount -o remount,rw /` 后清空 `/msnprofile/msnexport`（恢复为空），
删除 `/data/oppo-watch.sh` `/data/oppo-watch.log*` 后 remount ro。不影响 /data 其它文件。

---

## 四、下一步

1. 本次**直接按平时在手机上手动重连**即可；看门狗会记下 `sock 0→6`、`threads 1→7`
   的恢复过程（能确认恢复时哪些 socket 先建立 / 进程是否重建）。
2. 若再断联：**先不要断电、不要重启盒子**（断电只会丢现场；看门狗虽会自启，但本次内存现场没了），
   保持手机热点/盒子在线，连上同一个手机热点后告知即可拉 `/data/oppo-watch.log`。
3. 下次重点看 `EVENT` 前最后的 `HB`：流量先停还是 sock 先掉；若手机端先停，需查手机 Car+
   后台/省电设置（Car+ 允许后台、自启动、省电白名单、WLAN 助理等），先改一项、再观察。
