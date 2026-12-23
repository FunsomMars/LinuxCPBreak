#!/bin/sh
# oppo-watch.sh — OPPO Car+/CarLife 断联现场 watchdog（只读，不干预业务）
#
# 背景：无线 CarLife/OPPO 互联偶发断联，手动重连才恢复。
# 实测断联时 wlan1 仍 COMPLETED、手机仍可 ping，但 msncarlife 线程 7→1、TCP 6→0。
# 本脚本只做低成本采样，把断联瞬间的 wpa/内核/进程/socket 状态写到 /data。
#
# 启动：sh /data/oppo-watch.sh >/dev/null 2>&1 &
# 日志：/data/oppo-watch.log（>400KB 时旧文件转 .1）

LOG=/data/oppo-watch.log
PIDF=/tmp/oppo-watch.pid
WPA=/usr/bin/wpa_cli
IFACE=wlan1

# 单实例
if [ -f "$PIDF" ]; then
    oldpid=$(cat "$PIDF" 2>/dev/null)
    if [ -n "$oldpid" ] && kill -0 "$oldpid" 2>/dev/null; then
        exit 0
    fi
fi
echo $$ > "$PIDF"

upval() {
    read u _ < /proc/uptime
    echo "$u"
}

logit() {
    echo "[$(upval)] $1" >> "$LOG"
}

get_clpid() {
    ps | grep '[m]sncarlife.real' | sed -n 's/^ *\([0-9][0-9]*\).*/\1/p' | tail -1
}

get_sock() {
    # 已建立 TCP 中排除 2323 调试壳自身（端口 0x0913）
    cat /proc/net/tcp 2>/dev/null | grep ' 01 ' | grep -v ':0913 ' | wc -l | sed 's/ //g'
}

get_syn() {
    # SYN_SENT（状态 02）：比如 HMI 重试连接手机 7240 但手机端没监听
    cat /proc/net/tcp 2>/dev/null | grep ' 02 ' | grep -v ':0913 ' | wc -l | sed 's/ //g'
}

rotate() {
    sz=$(wc -c < "$LOG" 2>/dev/null | sed 's/ //g')
    if [ -n "$sz" ] && [ "$sz" -gt 400000 ]; then
        mv "$LOG" "$LOG.1"
        logit "ROTATED old -> $LOG.1"
    fi
}

snapshot() {
    clpid=$(get_clpid)
    {
        echo "===== SNAP $(upval) reason=$* ====="
        echo "--- wpa_cli status ---"
        "$WPA" -i "$IFACE" status 2>&1
        echo "--- iwconfig ---"
        iwconfig "$IFACE" 2>&1
        echo "--- ifconfig ---"
        ifconfig "$IFACE" 2>&1
        echo "--- /proc/net/wireless ---"
        cat /proc/net/wireless 2>&1
        echo "--- sysfs counters ---"
        for f in carrier rx_bytes tx_bytes rx_packets tx_packets rx_dropped tx_dropped rx_errors tx_errors; do
            if read v < "/sys/class/net/$IFACE/statistics/$f" 2>/dev/null; then
                echo "$f=$v"
            else
                echo "$f=NA"
            fi
        done
        echo "--- ps ---"
        ps 2>&1
        echo "--- /proc/net/tcp ---"
        cat /proc/net/tcp 2>&1
        if [ -n "$clpid" ]; then
            echo "--- msncarlife status ---"
            grep -E '^(State|Threads|VmSize|VmRSS|VmData|voluntary_ctxt_switches|nonvoluntary_ctxt_switches):' "/proc/$clpid/status" 2>&1
            echo "--- msncarlife fds ---"
            ls -l "/proc/$clpid/fd" 2>&1
            echo "--- msncarlife tasks ---"
            for t in /proc/$clpid/task/*; do
                echo "$t comm=$(cat $t/comm 2>/dev/null) wchan=$(cat $t/wchan 2>/dev/null)"
            done
            echo "--- msncarlife stat ---"
            cat "/proc/$clpid/stat" 2>&1
            echo
        fi
        echo "--- dmesg tail (relevant) ---"
        dmesg 2>/dev/null | tail -200 | grep -iE 'rtw|wlan|audio_mute|overrun|carlife|carplay|usb' | tail -80 2>&1
    } >> "$LOG" 2>&1
}

logit "WATCH_START pid=$$"
prev_state=""
prev_ip=""
prev_pid=""
prev_sock=""
prev_syn=""
i=0

while :; do
    st=$("$WPA" -i "$IFACE" status 2>/dev/null)
    state=$(echo "$st" | sed -n 's/^wpa_state=//p')
    ip=$(echo "$st" | sed -n 's/^ip_address=//p')
    [ -n "$state" ] || state="UNKNOWN"
    [ -n "$ip" ] || ip="none"

    clpid=$(get_clpid)
    [ -n "$clpid" ] || clpid="0"

    sock=$(get_sock)
    syn=$(get_syn)

    th=0
    if [ "$clpid" != "0" ] && [ -r "/proc/$clpid/status" ]; then
        while read k v rest; do
            [ "$k" = "Threads:" ] && th="$v"
        done < "/proc/$clpid/status"
    fi

    rx=0
    tx=0
    read rx < "/sys/class/net/$IFACE/statistics/rx_bytes" 2>/dev/null
    read tx < "/sys/class/net/$IFACE/statistics/tx_bytes" 2>/dev/null
    [ -n "$rx" ] || rx=0
    [ -n "$tx" ] || tx=0

    reason=""
    [ "$state" != "$prev_state" ] && reason="$reason wpa:$prev_state->$state"
    [ "$ip" != "$prev_ip" ] && reason="$reason ip:$prev_ip->$ip"
    [ "$clpid" != "$prev_pid" ] && reason="$reason pid:$prev_pid->$clpid"
    [ "$th" != "$prev_th" ] && reason="$reason threads:$prev_th->$th"
    [ "$sock" != "$prev_sock" ] && reason="$reason sock:$prev_sock->$sock"
    [ "$syn" != "$prev_syn" ] && reason="$reason syn:$prev_syn->$syn"

    if [ -n "$reason" ]; then
        logit "EVENT$reason state=$state ip=$ip pid=$clpid threads=$th sock=$sock syn=$syn rx=$rx tx=$tx"
        snapshot "$reason"
    fi

    if [ $((i % 30)) -eq 29 ]; then
        logit "HB state=$state ip=$ip pid=$clpid threads=$th sock=$sock syn=$syn rx=$rx tx=$tx"
        rotate
    fi

    prev_state=$state
    prev_ip=$ip
    prev_pid=$clpid
    prev_th=$th
    prev_sock=$sock
    prev_syn=$syn
    i=$((i + 1))
    sleep 1
done
