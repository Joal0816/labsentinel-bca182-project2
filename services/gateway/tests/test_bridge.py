import asyncio
import json
import os
from datetime import datetime, timezone
from types import SimpleNamespace

for key, value in {
    "GROUP_ID": "group-01",
    "DEVICE_ID": "rt-spark-01",
    "MQTT_USERNAME": "service",
    "MQTT_PASSWORD": "secret",
    "INFLUX_ORG": "bca182",
    "INFLUX_BUCKET": "lab_sentinel",
    "INFLUX_TOKEN": "token",
    "UI_OPERATOR_PASSWORD": "operator",
}.items():
    os.environ.setdefault(key, value)

from app.config import Settings
from app.mqtt_bridge import MqttBridge


def make_bridge(**overrides):
    values = {
        "group_id": "group-01",
        "device_id": "rt-spark-01",
        "mqtt_username": "service",
        "mqtt_password": "secret",
        "influx_org": "bca182",
        "influx_bucket": "lab_sentinel",
        "influx_token": "token",
        "ui_operator_password": "operator",
    }
    values.update(overrides)
    return MqttBridge(Settings(**values), object())


def point_fields(suffix, record):
    point = make_bridge()._point(suffix, record, datetime(2026, 12, 9, tzinfo=timezone.utc))
    return point.to_line_protocol()


def test_points_store_fields_used_by_dashboard():
    telemetry = point_fields("telemetry", {
        "device_id": "rt-spark-01", "boot_id": "boot-a", "seq": 3, "uptime_ms": 15000,
        "temperature_c": 24.5, "motion_event": True, "actual_output": "ON",
    })
    assert 'temperature_c=24.5' in telemetry
    assert "motion_event=true" in telemetry
    assert 'actual_output="ON"' in telemetry
    assert 'boot_id="boot-a"' in telemetry

    status = point_fields("status", {
        "device_id": "rt-spark-01", "state": "online", "wifi_connected": True,
        "mqtt_connected": True, "actual_output": "OFF",
    })
    assert 'state="online"' in status
    assert "wifi_connected=true" in status
    assert "mqtt_connected=true" in status

    command = point_fields("command", {
        "device_id": "rt-spark-01", "command_id": "cmd-1", "requested_state": "ON",
    })
    assert 'command_id="cmd-1"' in command
    assert 'requested_state="ON"' in command

    ack = point_fields("ack", {
        "device_id": "rt-spark-01", "command_id": "cmd-1", "accepted": True,
        "actual_state": "ON",
    })
    assert "accepted=true" in ack
    assert 'actual_state="ON"' in ack


def test_publish_indicator_resolves_matching_ack():
    bridge = make_bridge(command_ack_timeout_seconds=1)
    bridge.client.publish = lambda *args, **kwargs: SimpleNamespace(rc=0)

    async def scenario():
        async def acknowledge():
            while not bridge.ack_waiters:
                await asyncio.sleep(0)
            with bridge.ack_lock:
                command_id = next(iter(bridge.ack_waiters))
            bridge._resolve_ack({"command_id": command_id, "accepted": True, "actual_state": "ON"})

        ack_task = asyncio.create_task(acknowledge())
        result = await bridge.publish_indicator("ON")
        await ack_task
        return result

    result = asyncio.run(scenario())
    assert result["accepted"] is True
    assert result["actual_state"] == "ON"
    assert result["timed_out"] is False


def test_publish_indicator_times_out_without_ack():
    bridge = make_bridge(command_ack_timeout_seconds=0.01)
    bridge.client.publish = lambda *args, **kwargs: SimpleNamespace(rc=0)

    result = asyncio.run(bridge.publish_indicator("OFF"))
    assert result["timed_out"] is True
    assert result["actual_state"] == "UNKNOWN"


def test_invalid_telemetry_is_not_persisted():
    bridge = make_bridge()
    message = SimpleNamespace(
        topic="bca182/group-01/rt-spark-01/telemetry",
        payload=b'{"device_id":"rt-spark-01"}',
    )
    bridge._on_message(None, None, message)
    assert bridge.write_queue.empty()
    assert "last_received_at" not in bridge.latest


def test_valid_telemetry_updates_snapshot_and_queue():
    bridge = make_bridge()
    payload = json.dumps({
        "device_id": "rt-spark-01", "boot_id": "boot-a", "seq": 1,
        "uptime_ms": 5000, "temperature_c": 24.5, "actual_output": "OFF",
    }).encode()
    message = SimpleNamespace(topic="bca182/group-01/rt-spark-01/telemetry", payload=payload)
    bridge._on_message(None, None, message)
    assert bridge.latest["temperature_c"] == 24.5
    assert bridge.latest["last_received_at"]
    assert bridge.write_queue.qsize() == 1


def telemetry_message(bridge, *, seq, boot_id="boot-a"):
    payload = json.dumps({
        "device_id": "rt-spark-01", "boot_id": boot_id, "seq": seq,
        "uptime_ms": seq * 5000, "temperature_c": 24.5, "actual_output": "OFF",
    }).encode()
    bridge._on_message(None, None, SimpleNamespace(
        topic="bca182/group-01/rt-spark-01/telemetry", payload=payload))


def test_telemetry_gap_and_boot_counters():
    bridge = make_bridge()
    telemetry_message(bridge, seq=1)
    telemetry_message(bridge, seq=2)
    assert bridge.stats_snapshot()["sequence_gaps"] == 0

    telemetry_message(bridge, seq=5)
    assert bridge.stats_snapshot()["sequence_gaps"] == 1

    telemetry_message(bridge, seq=1, boot_id="boot-b")
    stats = bridge.stats_snapshot()
    assert stats["boot_changes"] == 1
    assert stats["telemetry_received"] == 4
    assert stats["last_boot_id"] == "boot-b"


def test_rejected_payloads_are_counted():
    bridge = make_bridge()
    bridge._on_message(None, None, SimpleNamespace(
        topic="bca182/group-01/rt-spark-01/telemetry",
        payload=b'{"device_id":"rt-spark-01","seq":1}'))
    assert bridge.stats_snapshot()["rejected_payloads"] == 1
    assert bridge.stats_snapshot()["telemetry_received"] == 0


def test_status_without_fault_code_clears_previous_fault():
    bridge = make_bridge()
    with_fault = json.dumps({
        "device_id": "rt-spark-01", "state": "online", "actual_output": "OFF",
        "fault_code": "hardware_unverified",
    }).encode()
    bridge._on_message(None, None, SimpleNamespace(
        topic="bca182/group-01/rt-spark-01/status", payload=with_fault))
    assert bridge.latest["fault_code"] == "hardware_unverified"

    recovered = json.dumps({
        "device_id": "rt-spark-01", "state": "online", "actual_output": "OFF",
    }).encode()
    bridge._on_message(None, None, SimpleNamespace(
        topic="bca182/group-01/rt-spark-01/status", payload=recovered))
    assert "fault_code" not in bridge.latest
