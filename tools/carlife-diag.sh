#!/bin/sh
# carlife-diag.sh —— 无线投屏（CarLife/OPPO互联）链路诊断
# 用于定位"歌曲偶尔顿一下"这类问题：看是否 AP+STA 共用单天线、信道冲突、丢包。
echo "==== wlan0 地址 ===="
ifconfig wlan0 2>/dev/null
echo
echo "==== 无线链路质量 ===="
cat /proc/net/wireless 2>/dev/null
iwconfig 2>/dev/null
echo
echo "==== 路由表 ===="
route -n 2>/dev/null || cat /proc/net/route
echo
echo "==== 自身 AP 是否在跑（AP+STA 并发会抢天线）===="
ps | grep -E 'hostapd' | grep -v grep
echo "hostapd 进程数: $(ps | grep -c '[h]ostapd')"
echo
echo "==== ARP（对端设备）===="
cat /proc/net/arp
echo
echo "==== 内核无线/干扰日志 ===="
dmesg | grep -iE 'rtw|wlan|deauth|disconnect|beacon' | tail -12
echo
echo "==== 中断 ===="
grep -iE 'usb|wlan' /proc/interrupts | head -6
