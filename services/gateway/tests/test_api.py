import base64
import os
import threading
from datetime import datetime, timezone

import pytest
from fastapi.testclient import TestClient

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

from app import main as gateway

AUTH = {"Authorization": "Basic " + base64.b64encode(b"operator:operator").decode()}


class FakeBridge:
    def __init__(self, *, connected=True, snapshot=None):
        self.connected = threading.Event()
        if connected:
            self.connected.set()
        self._snapshot = snapshot if snapshot is not None else {
            "state": "online",
            "actual_output": "OFF",
            "device_id": "rt-spark-01",
            "last_received_at": datetime.now(timezone.utc).isoformat(),
        }
        self.published: list[str] = []

    def latest_snapshot(self):
        return dict(self._snapshot)

    def stats_snapshot(self):
        return {"telemetry_received": 7, "sequence_gaps": 1, "boot_changes": 0,
                "rejected_payloads": 2, "last_seq": 7, "last_boot_id": "boot-a"}

    async def publish_indicator(self, state):
        self.published.append(state)
        return {"command_id": "cmd-1", "requested_state": state, "accepted": True,
                "actual_state": state, "reason": None, "timed_out": False}


@pytest.fixture
def bridge(monkeypatch):
    fake = FakeBridge()
    monkeypatch.setattr(gateway, "bridge", fake)
    return fake


def test_summary_requires_operator_auth(bridge):
    client = TestClient(gateway.app)
    assert client.get("/api/summary").status_code == 401
    denied = client.get("/api/summary", headers={"Authorization": "Basic " +
                                                 base64.b64encode(b"operator:wrong").decode()})
    assert denied.status_code == 401


def test_summary_exposes_device_and_counters(bridge):
    client = TestClient(gateway.app)
    response = client.get("/api/summary", headers=AUTH)
    assert response.status_code == 200
    body = response.json()
    assert body["mode"] == "actual"
    assert body["mqtt_connected"] is True
    assert body["stale"] is False
    assert body["counters"]["sequence_gaps"] == 1
    assert body["device"]["device_id"] == "rt-spark-01"


def test_history_rejects_unknown_window(bridge):
    client = TestClient(gateway.app)
    response = client.get("/api/history?window=5m", headers=AUTH)
    assert response.status_code == 422


def test_history_requires_influx(bridge, monkeypatch):
    monkeypatch.setattr(gateway, "influx", None)
    client = TestClient(gateway.app)
    response = client.get("/api/history?window=1h", headers=AUTH)
    assert response.status_code == 503


def test_command_requires_connected_broker(monkeypatch):
    monkeypatch.setattr(gateway, "bridge", FakeBridge(connected=False))
    client = TestClient(gateway.app)
    response = client.post("/api/commands/indicator", headers=AUTH, json={"state": "ON"})
    assert response.status_code == 503


def test_command_rejects_offline_device(bridge):
    bridge._snapshot.update({"state": "offline", "last_received_at": None})
    client = TestClient(gateway.app)
    response = client.post("/api/commands/indicator", headers=AUTH, json={"state": "ON"})
    assert response.status_code == 409
    assert bridge.published == []


def test_command_rejects_stale_device(bridge):
    bridge._snapshot["last_received_at"] = "2026-01-01T00:00:00+00:00"
    client = TestClient(gateway.app)
    response = client.post("/api/commands/indicator", headers=AUTH, json={"state": "OFF"})
    assert response.status_code == 409


def test_command_round_trip(bridge):
    client = TestClient(gateway.app)
    response = client.post("/api/commands/indicator", headers=AUTH, json={"state": "ON"})
    assert response.status_code == 200
    assert response.json()["accepted"] is True
    assert bridge.published == ["ON"]


def test_healthz_is_unauthenticated():
    client = TestClient(gateway.app)
    response = client.get("/healthz")
    assert response.status_code == 200
    assert response.json()["ok"] is True
