#!/usr/bin/env python3
"""
console.py — 极简串口控制台（替代 screen）
用法: python3 console.py [端口] [波特率]
     默认 /dev/cu.usbserial-0001 115200
退出: 按 Ctrl-]   （不用记 Ctrl-A 前缀）
"""
import os, sys, termios, tty, select

PORT = sys.argv[1] if len(sys.argv) > 1 else "/dev/cu.usbserial-0001"
BAUD = int(sys.argv[2]) if len(sys.argv) > 2 else 115200
BMAP = {9600: termios.B9600, 19200: termios.B19200, 38400: termios.B38400,
        57600: termios.B57600, 115200: termios.B115200, 230400: termios.B230400}

fd = os.open(PORT, os.O_RDWR | os.O_NOCTTY)
a = termios.tcgetattr(fd)
a[0] = 0; a[1] = 0
a[2] = termios.CLOCAL | termios.CREAD | termios.CS8
a[3] = 0
a[4] = a[5] = BMAP.get(BAUD, termios.B115200)
a[6][termios.VMIN] = 0; a[6][termios.VTIME] = 0
termios.tcsetattr(fd, termios.TCSANOW, a)

stdin_fd = sys.stdin.fileno()
old = termios.tcgetattr(stdin_fd)
tty.setraw(stdin_fd)
sys.stderr.write(f"\r\n[console] {PORT} @ {BAUD}  —  按 Ctrl-] 退出\r\n\r\n")
sys.stderr.flush()
try:
    while True:
        r, _, _ = select.select([fd, stdin_fd], [], [])
        if fd in r:
            try:
                d = os.read(fd, 4096)
            except OSError:
                break
            if d:
                os.write(sys.stdout.fileno(), d)
        if stdin_fd in r:
            d = os.read(stdin_fd, 1024)
            if not d:
                break
            if b"\x1d" in d:          # Ctrl-]
                break
            os.write(fd, d)
finally:
    termios.tcsetattr(stdin_fd, termios.TCSANOW, old)
    os.close(fd)
    sys.stderr.write("\r\n[console] 已退出\r\n")
