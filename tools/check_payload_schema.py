#!/usr/bin/env python3
"""Compile the firmware payload builders on the host and validate their JSON
against the gateway Pydantic schemas. Catches contract drift between firmware
and gateway without the board.

Usage:
    python tools/check_payload_schema.py [--cc "zig cc"]
"""

from __future__ import annotations

import argparse
import json
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "services" / "gateway"))

from app.schemas import CommandAck, DeviceStatus, Telemetry  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="cc", help="host C compiler command")
    args = parser.parse_args()

    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / "payloads.exe"
        command = shlex.split(args.cc) + [
            "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-I", str(ROOT / "firmware" / "include"),
            str(ROOT / "firmware" / "src" / "telemetry_format.c"),
            str(ROOT / "firmware" / "test" / "test_payloads.c"),
            "-o", str(binary),
        ]
        subprocess.run(command, check=True)
        output = subprocess.run([str(binary)], check=True, capture_output=True,
                                text=True).stdout
    lines = [line for line in output.splitlines() if line.strip()]
    if len(lines) != 4:
        print(f"expected 4 payloads, got {len(lines)}", file=sys.stderr)
        return 1

    telemetry = Telemetry.model_validate(json.loads(lines[0]))
    telemetry_lux = Telemetry.model_validate(json.loads(lines[1]))
    status = DeviceStatus.model_validate(json.loads(lines[2]))
    ack = CommandAck.model_validate(json.loads(lines[3]))

    assert telemetry.light_lux is None, "unverified lux must be null"
    assert telemetry.light_raw == 512
    assert telemetry_lux.light_lux is not None
    assert abs(telemetry_lux.light_lux - 179.2) < 0.01
    assert telemetry_lux.light_raw == 512
    assert status.state == "online"
    assert ack.accepted is True
    print("Firmware payload schema checks passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
