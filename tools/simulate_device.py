#!/usr/bin/env python3
"""LabSentinel MQTT device simulator.

Publishes the same topic/payload contract as the STM32 firmware so the
gateway, InfluxDB, Grafana, and operator UI can be exercised without the
board. It is a software test fixture: never present its output as live
sensor evidence.

Examples:
    python tools/simulate_device.py --dry-run
    python tools/simulate_device.py --host 127.0.0.1 --period 5
    python tools/simulate_device.py --scenario motion --count 360
    python tools/simulate_device.py --scenario fault --duration 120
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import signal
import sys
import threading
import time
import uuid
from typing import Any

COMMAND_ID = re.compile(r"^[A-Za-z0-9_-]{1,36}$")
SENSOR_FIELDS = (
    "temperature_c",
    "humidity_pct",
    "light_raw",
    "light_lux",
    "proximity_raw",
    "accel_x_g",
    "accel_y_g",
    "accel_z_g",
    "gyro_x_dps",
    "gyro_y_dps",
    "gyro_z_dps",
    "pitch_deg",
    "roll_deg",
)
SCENARIOS = ("healthy", "motion", "fault", "invalid")


def telemetry_payload(
    *,
    device_id: str,
    boot_id: str,
    seq: int,
    uptime_ms: int,
    environment: dict[str, Any],
    motion: dict[str, Any],
    actual_output: str = "OFF",
    publish_lux: bool = False,
) -> dict[str, Any]:
    """Mirror firmware/telemetry_format.c, including explicit nulls."""
    payload: dict[str, Any] = {
        "device_id": device_id,
        "boot_id": boot_id,
        "seq": seq,
        "uptime_ms": uptime_ms,
    }
    for field in SENSOR_FIELDS:
        source = motion if field in motion else environment
        value = source.get(field)
        payload[field] = value
    if not publish_lux:
        payload["light_lux"] = None
    payload["motion_event"] = motion.get("motion_event")
    payload["actual_output"] = actual_output
    return payload


def status_payload(
    *,
    device_id: str,
    state: str,
    actual_output: str,
    wifi_connected: bool = True,
    mqtt_connected: bool = True,
    fault_code: str | None = None,
) -> dict[str, Any]:
    payload: dict[str, Any] = {
        "device_id": device_id,
        "state": state,
        "wifi_connected": wifi_connected,
        "mqtt_connected": mqtt_connected,
        "actual_output": actual_output,
    }
    if fault_code is not None:
        payload["fault_code"] = fault_code
    return payload


def ack_payload(
    *,
    device_id: str,
    command_id: str,
    accepted: bool,
    actual_state: str,
    reason: str | None = None,
) -> dict[str, Any]:
    payload: dict[str, Any] = {
        "device_id": device_id,
        "command_id": command_id,
        "accepted": accepted,
        "actual_state": actual_state,
    }
    if reason is not None:
        payload["reason"] = reason
    return payload


def scenario_sample(scenario: str, index: int, elapsed: float) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return environment and motion dictionaries for one sample."""
    if scenario == "fault":
        return ({field: None for field in SENSOR_FIELDS[:5]},
                {field: None for field in SENSOR_FIELDS[5:]} | {"motion_event": None})

    moving = scenario == "motion" and index % 12 == 0
    environment = {
        "temperature_c": round(24.6 + math.sin(elapsed / 45.0) * 0.6, 2),
        "humidity_pct": round(51.5 + math.cos(elapsed / 60.0) * 2.0, 2),
        "light_raw": 420 + int(math.sin(elapsed / 30.0) * 40),
        "light_lux": None,
        "proximity_raw": 12 + int(abs(math.sin(elapsed / 25.0)) * 6),
    }
    motion = {
        "accel_x_g": 0.31 if moving else 0.01,
        "accel_y_g": -0.18 if moving else 0.0,
        "accel_z_g": 0.95 if moving else 1.0,
        "gyro_x_dps": 8.5 if moving else 0.1,
        "gyro_y_dps": -3.2 if moving else 0.0,
        "gyro_z_dps": 1.4 if moving else 0.0,
        "pitch_deg": 12.0 if moving else 0.6,
        "roll_deg": -7.5 if moving else -0.2,
        "motion_event": moving,
    }
    return environment, motion


def parse_command(payload: bytes | str) -> tuple[str | None, str | None]:
    """Return (command_id, state) or (None, reason). Mirrors the firmware parser."""
    if isinstance(payload, bytes):
        try:
            payload = payload.decode("utf-8")
        except UnicodeDecodeError:
            return None, "invalid"
    if not payload or len(payload) > 128:
        return None, "invalid"
    try:
        parsed = json.loads(payload)
    except json.JSONDecodeError:
        return None, "invalid"
    if not isinstance(parsed, dict) or set(parsed) != {"command_id", "command"}:
        return None, "invalid"
    command_id = parsed.get("command_id")
    state = parsed.get("command")
    if not isinstance(command_id, str) or not COMMAND_ID.match(command_id):
        return None, "invalid"
    if state not in ("ON", "OFF"):
        return None, "invalid"
    return command_id, state


class DeviceSimulator:
    def __init__(self, args: argparse.Namespace):
        self.args = args
        self.device_id = args.device
        self.group_id = args.group
        self.boot_id = f"{args.device}-{uuid.uuid4().hex[:8]}"
        self.actual_output = "OFF"
        self.last_command_id: str | None = None
        self.sequence = 0
        self.started = time.monotonic()
        self.stop = threading.Event()
        self.state_lock = threading.Lock()
        self.client = None

    def topic(self, suffix: str) -> str:
        return f"bca182/{self.group_id}/{self.device_id}/{suffix}"

    def _status(self, state: str, *, fault_code: str | None = None) -> dict[str, Any]:
        with self.state_lock:
            actual = self.actual_output
        return status_payload(
            device_id=self.device_id,
            state=state,
            actual_output=actual if state == "online" else "UNKNOWN",
            wifi_connected=state == "online",
            mqtt_connected=state == "online",
            fault_code=fault_code,
        )

    def _online_fault(self) -> str | None:
        return "sensor_fault" if self.args.scenario == "fault" else None

    def _publish(self, suffix: str, payload: dict[str, Any], *, qos: int, retain: bool = False) -> None:
        line = json.dumps(payload, separators=(",", ":"))
        if self.args.verbose:
            print(f"{suffix}: {line}", flush=True)
        self.client.publish(self.topic(suffix), line, qos=qos, retain=retain)

    def on_connect(self, client, userdata, flags, reason_code, properties) -> None:
        client.subscribe(self.topic("cmd/indicator"), qos=1)
        self._publish("status", self._status("online", fault_code=self._online_fault()), qos=1, retain=True)

    def on_message(self, client, userdata, message) -> None:
        command_id, state = parse_command(message.payload)
        if command_id is None:
            if len(message.payload) <= 128 and b"command_id" in message.payload:
                try:
                    parsed = json.loads(message.payload)
                except json.JSONDecodeError:
                    return
                candidate = parsed.get("command_id") if isinstance(parsed, dict) else None
                if isinstance(candidate, str) and COMMAND_ID.match(candidate):
                    self._publish("ack", ack_payload(
                        device_id=self.device_id, command_id=candidate,
                        accepted=False, actual_state=self._actual(), reason="invalid"), qos=1)
            return

        with self.state_lock:
            duplicate = command_id == self.last_command_id
            if not duplicate:
                self.actual_output = state
                self.last_command_id = command_id
            actual = self.actual_output
        self._publish("ack", ack_payload(
            device_id=self.device_id, command_id=command_id,
            accepted=True, actual_state=actual), qos=1)

    def _actual(self) -> str:
        with self.state_lock:
            return self.actual_output

    def run(self) -> int:
        import paho.mqtt.client as mqtt

        self.client = mqtt.Client(
            mqtt.CallbackAPIVersion.VERSION2,
            client_id=f"{self.device_id}-simulator",
            protocol=mqtt.MQTTv311,
        )
        if self.args.username:
            self.client.username_pw_set(self.args.username, self.args.password)
        self.client.will_set(
            self.topic("status"),
            json.dumps(self._status("offline"), separators=(",", ":")),
            qos=1,
            retain=True,
        )
        self.client.on_connect = self.on_connect
        self.client.on_message = self.on_message
        self.client.connect(self.args.host, self.args.port, keepalive=30)
        self.client.loop_start()
        signal.signal(signal.SIGINT, lambda *_: self.stop.set())
        signal.signal(signal.SIGTERM, lambda *_: self.stop.set())

        published = 0
        next_publish = time.monotonic()
        next_status = time.monotonic() + self.args.status_period
        try:
            while not self.stop.is_set():
                now = time.monotonic()
                if self.args.duration and now - self.started >= self.args.duration:
                    break
                if now >= next_publish:
                    elapsed = now - self.started
                    if self.args.scenario == "invalid":
                        payload = {"device_id": self.device_id, "seq": self.sequence}
                    else:
                        environment, motion = scenario_sample(
                            self.args.scenario, self.sequence, elapsed)
                        payload = telemetry_payload(
                            device_id=self.device_id,
                            boot_id=self.boot_id,
                            seq=self.sequence,
                            uptime_ms=int(elapsed * 1000),
                            environment=environment,
                            motion=motion,
                            actual_output=self._actual(),
                            publish_lux=self.args.publish_lux,
                        )
                    self._publish("telemetry", payload, qos=0)
                    self.sequence += 1
                    published += 1
                    next_publish += self.args.period
                    if self.args.count and published >= self.args.count:
                        break
                if now >= next_status:
                    self._publish("status", self._status("online", fault_code=self._online_fault()),
                                  qos=1, retain=True)
                    next_status = now + self.args.status_period
                time.sleep(0.1)
        finally:
            self._publish("status", self._status("offline"), qos=1, retain=True)
            time.sleep(0.2)
            self.client.loop_stop()
            self.client.disconnect()
        return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Publish LabSentinel device-contract MQTT messages.")
    parser.add_argument("--host", default=os.environ.get("MQTT_HOST", "127.0.0.1"))
    parser.add_argument("--port", type=int, default=int(os.environ.get("MQTT_PORT", "1883")))
    parser.add_argument("--group", default=os.environ.get("GROUP_ID", "group-01"))
    parser.add_argument("--device", default=os.environ.get("DEVICE_ID", "rt-spark-01"))
    parser.add_argument(
        "--username",
        default=os.environ.get("MQTT_DEVICE_USERNAME") or os.environ.get("MQTT_USERNAME", ""))
    parser.add_argument(
        "--password",
        default=os.environ.get("MQTT_DEVICE_PASSWORD") or os.environ.get("MQTT_PASSWORD", ""))
    parser.add_argument("--period", type=float, default=5.0, help="telemetry cadence in seconds")
    parser.add_argument("--status-period", type=float, default=30.0)
    parser.add_argument("--scenario", choices=SCENARIOS, default="healthy")
    parser.add_argument("--count", type=int, default=0, help="stop after N telemetry messages")
    parser.add_argument("--duration", type=float, default=0.0, help="stop after N seconds")
    parser.add_argument("--publish-lux", action="store_true",
                        help="send light_lux (only after board calibration)")
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--dry-run", action="store_true",
                        help="print one telemetry/status/ack sample and exit")
    return parser


def dry_run(args: argparse.Namespace) -> int:
    environment, motion = scenario_sample(args.scenario, 0, 0.0)
    samples = {
        "telemetry": telemetry_payload(
            device_id=args.device, boot_id=f"{args.device}-dryrun00", seq=0,
            uptime_ms=0, environment=environment, motion=motion,
            publish_lux=args.publish_lux),
        "status": status_payload(device_id=args.device, state="online",
                                 actual_output="OFF",
                                 fault_code="sensor_fault" if args.scenario == "fault" else None),
        "ack": ack_payload(device_id=args.device, command_id="dry-run-1",
                           accepted=True, actual_state="ON"),
    }
    for kind, payload in samples.items():
        print(f"{kind} {json.dumps(payload, separators=(',', ':'))}")
    return 0


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    if args.dry_run:
        return dry_run(args)
    if not args.username:
        print("warning: connecting without MQTT credentials", file=sys.stderr)
    return DeviceSimulator(args).run()


if __name__ == "__main__":
    raise SystemExit(main())
