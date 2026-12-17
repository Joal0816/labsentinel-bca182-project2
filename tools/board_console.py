#!/usr/bin/env python3
"""Send one LabSentinel board console command over the ST-Link VCP.

Requires pyserial. Examples:
    python tools/board_console.py time          # set RTC from host UTC clock
    python tools/board_console.py query         # read RTC
    python tools/board_console.py beep          # trigger the PB0 test beep
"""

from __future__ import annotations

import argparse
import sys
import time


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("command", choices=["time", "query", "beep"])
    parser.add_argument("--port", default="COM7")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--epoch", type=int, default=None,
                        help="Unix epoch for the time command (default: host UTC now)")
    args = parser.parse_args()

    try:
        import serial
    except ImportError:
        print("pyserial is required: pip install pyserial", file=sys.stderr)
        return 2

    if args.command == "time":
        epoch = int(args.epoch if args.epoch is not None else time.time())
        payload = f"TIME {epoch}\r\n"
        expected = "[rtc] set"
    elif args.command == "query":
        payload = "TIME?\r\n"
        expected = "[rtc]"
    else:
        payload = "BEEP\r\n"
        expected = "[buzzer] beep"

    try:
        with serial.Serial(args.port, args.baud, timeout=0.2) as port:
            time.sleep(0.2)
            port.reset_input_buffer()
            port.write(payload.encode("ascii"))
            start = time.monotonic()
            received = ""
            while time.monotonic() - start < 3.0:
                chunk = port.read(4096)
                if not chunk:
                    continue
                received += chunk.decode("utf-8", "replace")
                if expected in received:
                    break
    except Exception as exc:  # noqa: BLE001 - surface the serial error to the user
        print(f"serial error: {exc}", file=sys.stderr)
        return 1

    for line in received.splitlines():
        if line.startswith(("[rtc]", "[buzzer]", "[console]")):
            print(line)
    return 0 if expected in received else 1


if __name__ == "__main__":
    raise SystemExit(main())
