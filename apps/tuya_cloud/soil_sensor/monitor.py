#!/usr/bin/env python3
# 实时串口监听：自动找 CH340 口，打开后不复位板子，一直刷日志。Ctrl-C 结束。
# 也可手动指定口：  python monitor.py /dev/cu.usbserialXXXX
import serial, sys, time, re, glob

BAUD = 115200

if len(sys.argv) > 1:
    PORT = sys.argv[1]
    cands = [PORT]
else:
    cands = sorted(glob.glob('/dev/cu.usbserial*') +
                   glob.glob('/dev/cu.wchusbserial*') +
                   glob.glob('/dev/cu.SLAB*') +
                   glob.glob('/dev/cu.usbmodem*'))
    print("找到的串口候选:", cands if cands else "(空！CH340 没被识别到)")
    if not cands:
        print("没有任何串口设备。检查 CH340 的 USB 是否插好、驱动是否在。")
        sys.exit(1)
    PORT = cands[0]

print(f"== 使用 {PORT} @ {BAUD} ==")
try:
    p = serial.Serial()
    p.port = PORT
    p.baudrate = BAUD
    p.timeout = 0.2
    p.dtr = False
    p.rts = False
    p.open()
except Exception as e:
    print("打不开串口:", e)
    sys.exit(1)

print("现在去拨 ON/OFF 重启板子(关→2秒→开)，看下面有没有日志。Ctrl-C 结束。")
print("-" * 50)

ansi = re.compile(r'\x1b\[[0-9;]*m')
total = 0
buf = b''
last = time.time()
try:
    while True:
        d = p.read(512)
        if d:
            total += len(d)
            buf += d
            while b'\n' in buf:
                line, buf = buf.split(b'\n', 1)
                s = ansi.sub('', line.decode('utf-8', 'replace')).rstrip('\r')
                if s.strip():
                    print(s)
            last = time.time()
        else:
            if time.time() - last > 2:
                print(f"...(等待中，累计收到 {total} 字节)")
                last = time.time()
except KeyboardInterrupt:
    print(f"\n== 结束，共收到 {total} 字节 ==")
finally:
    p.close()
