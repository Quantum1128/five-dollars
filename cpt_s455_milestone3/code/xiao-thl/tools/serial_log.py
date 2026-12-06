#!/usr/bin/env python3
"""Serial logger that survives the XIAO's USB port disappearing on reset / deep sleep.

The PlatformIO monitor detaches when COM3 vanishes and doesn't come back. This keeps
retrying, reconnects as soon as the port reappears, and timestamps every line.

Run from the xiao-thl folder in PowerShell (uses the Python that ships with PlatformIO):
    & "$env:USERPROFILE\\.platformio\\penv\\Scripts\\python.exe" tools\\serial_log.py COM3
Ctrl+C to quit. Close the PlatformIO monitor first (only one program can hold the port).
"""
import sys
import time

import serial  # pyserial, included in PlatformIO's Python

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM3"
BAUD = 115200  # ignored by native USB, but required by pyserial


def stamp():
    return time.strftime("%H:%M:%S")


def main():
    print(f"Watching {PORT} (Ctrl+C to quit)")
    connected = False
    while True:
        try:
            with serial.Serial(PORT, BAUD, timeout=0.2) as port:
                print(f"{stamp()} --- connected")
                connected = True
                while True:
                    line = port.readline()
                    if line:
                        print(f"{stamp()} {line.decode(errors='replace').rstrip()}", flush=True)
        except serial.SerialException:
            if connected:
                print(f"{stamp()} --- port gone (board reset or sleeping), waiting...")
                connected = False
            time.sleep(0.1)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nstopped")
