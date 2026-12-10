import json
from pathlib import Path
import sys

import pytest

ROOT = Path(__file__).resolve().parents[3]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools import simulate_device as sim  # noqa: E402

from app.schemas import CommandAck, DeviceStatus, Telemetry  # noqa: E402


@pytest.mark.parametrize("scenario", ["healthy", "motion", "fault"])
def test_simulated_telemetry_matches_contract(scenario):
    environment, motion = sim.scenario_sample(scenario, 0, 0.0)
    payload = sim.telemetry_payload(
        device_id="rt-spark-01", boot_id="rt-spark-01-a1b2c3d4", seq=4,
        uptime_ms=20000, environment=environment, motion=motion,
        actual_output="ON")
    parsed = Telemetry.model_validate(payload)
    assert parsed.device_id == "rt-spark-01"
    assert parsed.actual_output == "ON"
    if scenario == "fault":
        assert parsed.temperature_c is None
        assert parsed.motion_event is None
        assert parsed.light_lux is None
    else:
        assert parsed.temperature_c is not None
        assert parsed.motion_event is (scenario == "motion")


def test_simulated_status_and_ack_match_contract():
    status = DeviceStatus.model_validate(sim.status_payload(
        device_id="rt-spark-01", state="offline", actual_output="UNKNOWN",
        wifi_connected=False, mqtt_connected=False))
    assert status.state == "offline"

    ack = CommandAck.model_validate(sim.ack_payload(
        device_id="rt-spark-01", command_id="cmd-1", accepted=False,
        actual_state="OFF", reason="invalid"))
    assert ack.accepted is False
    assert ack.reason == "invalid"


def test_simulated_command_parser_is_strict():
    assert sim.parse_command(b'{"command_id":"cmd-1","command":"ON"}') == ("cmd-1", "ON")
    assert sim.parse_command(b'{"command_id":"cmd-1","command":"OFF"}') == ("cmd-1", "OFF")
    assert sim.parse_command(b'{"command_id":"cmd-1","command":"BLINK"}')[0] is None
    assert sim.parse_command(b'{"command_id":"cmd-1","command":"ON","extra":1}')[0] is None
    assert sim.parse_command(b'{"command_id":"bad id","command":"ON"}')[0] is None
    assert sim.parse_command(b"not json")[0] is None
    assert sim.parse_command(b'{"command_id":"' + b"x" * 37 + b'","command":"ON"}')[0] is None


def test_dry_run_prints_valid_contract_lines(tmp_path):
    import subprocess

    result = subprocess.run(
        [sys.executable, str(ROOT / "tools" / "simulate_device.py"), "--dry-run",
         "--scenario", "motion"],
        capture_output=True, text=True, check=True)
    lines = [line for line in result.stdout.splitlines() if line.strip()]
    assert len(lines) == 3
    kinds = {}
    for line in lines:
        kind, raw = line.split(" ", 1)
        kinds[kind] = json.loads(raw)
    Telemetry.model_validate(kinds["telemetry"])
    DeviceStatus.model_validate(kinds["status"])
    CommandAck.model_validate(kinds["ack"])
