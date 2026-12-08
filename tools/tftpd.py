#!/usr/bin/env python3
"""
tftpd.py — 极简 TFTP 服务端（只支持 RRQ 下载，够传二进制用）

用法: ./tftpd.py <端口> <目录>
盒子侧: tftp -g -r vsynctest -l /data/vsynctest 192.168.43.21 6969
"""
import os
import socket
import struct
import sys
import time

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 6969
ROOT = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else os.getcwd()

OP_RRQ, OP_DATA, OP_ACK, OP_ERROR = 1, 3, 4, 5
BLKSZ = 512


def serve():
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind(("0.0.0.0", PORT))
    print(f"TFTP listening on 0.0.0.0:{PORT}, root={ROOT}", flush=True)

    while True:
        data, addr = sock.recvfrom(2048)
        if len(data) < 4:
            continue
        op = struct.unpack("!H", data[:2])[0]
        if op not in (OP_RRQ, 2):  # 2 = WRQ
            continue
        name = data[2:].split(b"\x00")[0].decode(errors="replace")
        name = os.path.basename(name)
        path = os.path.join(ROOT, name)
        print(f"[{'wrq' if op==2 else 'rrq'}] {addr} -> {name}", flush=True)
        if op == 2:
            tsock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            tsock.bind(("0.0.0.0", 0))
            tsock.settimeout(5.0)
            tsock.sendto(struct.pack("!HH", 4, 0), addr)  # ACK block0
            f = open(path, "wb")
            expected = 1
            got = 0
            misses = 0
            done = False
            while not done:
                try:
                    d2, a2 = tsock.recvfrom(65536)
                except socket.timeout:
                    misses += 1
                    if misses > 30:
                        print("  WRQ 放弃（连续超时）", flush=True)
                        break
                    # 重发最后一个 ACK，促使客户端重传
                    tsock.sendto(struct.pack("!HH", 4, expected - 1), a2)
                    continue
                if len(d2) < 4:
                    continue
                opx = struct.unpack("!H", d2[:2])[0]
                if opx != 3:
                    continue
                blk = struct.unpack("!H", d2[2:4])[0]
                if blk == expected:
                    f.write(d2[4:])
                    got += len(d2[4:])
                    tsock.sendto(struct.pack("!HH", 4, blk), a2)
                    expected += 1
                    misses = 0
                    if len(d2) < BLKSZ + 4:
                        done = True
                elif blk < expected:
                    tsock.sendto(struct.pack("!HH", 4, blk), a2)  # 重复块→重ACK
            f.close(); tsock.close()
            print(f"  saved {got} bytes, done={done}", flush=True)
            continue

        if not os.path.isfile(path):
            sock.sendto(struct.pack("!HH", OP_ERROR, 1) + b"not found\x00", addr)
            continue

        payload = open(path, "rb").read()
        # 每次传输用一个新的临时端口（TFTP 惯例）
        tsock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        tsock.bind(("0.0.0.0", 0))
        tsock.settimeout(2.0)

        blk = 1
        off = 0
        while True:
            chunk = payload[off:off + BLKSZ]
            pkt = struct.pack("!HH", OP_DATA, blk) + chunk
            for attempt in range(6):
                tsock.sendto(pkt, addr)
                try:
                    ack, _ = tsock.recvfrom(64)
                    if len(ack) >= 4 and struct.unpack("!H", ack[:2])[0] == OP_ACK \
                            and struct.unpack("!H", ack[2:4])[0] == blk:
                        break
                except socket.timeout:
                    continue
            else:
                print("  timeout, abort", flush=True)
                break
            off += BLKSZ
            blk = (blk + 1) & 0xFFFF
            if len(chunk) < BLKSZ:
                break
        tsock.close()
        print(f"  sent {off + len(chunk) if 'chunk' in dir() else off} bytes", flush=True)


if __name__ == "__main__":
    try:
        serve()
    except KeyboardInterrupt:
        pass
