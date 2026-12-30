"""Reboots the board and shows its log. Usage: read_serial.py [seconds] [port]"""
import re, sys, time
import serial

seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 15
port = sys.argv[2] if len(sys.argv) > 2 else "/dev/ttyACM0"
s = serial.Serial(port, 115200, timeout=0.2)
s.dtr = False
s.rts = True
time.sleep(0.2)
s.rts = False
start = time.time()
pending = b""
while time.time() - start < seconds:
    try:
        pending += s.read(4096)
    except serial.SerialException as e:
        print(f"[port lost: {e}]")
        break
    *lines, pending = pending.split(b"\n")
    for l in lines:
        t = re.sub(r"\x1b\[[0-9;]*m", "", l.decode("utf-8", "replace")).strip()
        if t and not re.search(r"Command [0-9A-F]{2},", t):
            print(f"{time.time() - start:6.2f} {t}", flush=True)
