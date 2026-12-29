"""Run once with the ESP32-S3 on a USB cable: gives it the name and password of your Wi-Fi (2.4 GHz only).

The password goes straight to the board and is saved nowhere else.
Take the red 5 V wire off before you plug in the USB cable.
"""
import getpass
import re
import sys
import time

import serial
from serial.tools import list_ports

BAUD = 921600
USB_MAKERS = {0x303A, 0x10C4, 0x1A86, 0x0403}  # Espressif, Silicon Labs, WCH, FTDI
WHY = {"201": "this Wi-Fi was not found (the board only sees 2.4 GHz)", "205": "the connection failed"}
WHY.update({k: "wrong password" for k in ("15", "202", "204")})


def ask(s, command, limit=6):
    """Sends one line and returns the first line that comes back."""
    s.reset_input_buffer()
    s.write(command.encode() + b"\n")
    b, t = b"", time.time()
    while time.time() - t < limit:
        c = s.read(1)
        if c == b"\n":
            return b.decode("latin1").strip()
        b += c
    return ""


def find():
    for p in list_ports.comports():
        if p.vid not in USB_MAKERS:
            continue
        s = serial.Serial()
        s.port, s.baudrate, s.timeout = p.device, BAUD, 0.5
        s.dtr = s.rts = False  # opening the port must not restart the board
        try:
            s.open()
        except serial.SerialException as e:
            print(p.device, "is busy:", e)
            continue
        for _ in range(3):
            if ask(s, "id", 1.5).startswith("GHMIC"):
                return s
            time.sleep(0.4)
        s.close()
    sys.exit("No board with this program found. Use the socket marked COM.")


name = input("Wi-Fi name: ").strip()
password = getpass.getpass("Password (not shown): ")
s = find()
print(ask(s, f"wifi {name}\t{password}"))
s.close()
time.sleep(6)
s = find()
for _ in range(10):
    status = ask(s, "net", 3)
    if "joined=1" in status and "mac=1" in status:
        break
    time.sleep(1.5)
s.close()
if "joined=1" in status:
    print("The board is on the Wi-Fi", "and connected to the Mac." if "mac=1" in status else "but does not reach the Mac yet.")
else:
    code = re.search(r"last_refusal=(\d+)", status)
    print("Not connected:", WHY.get(code[1], f"reason {code[1]}") if code else status or "no answer")
