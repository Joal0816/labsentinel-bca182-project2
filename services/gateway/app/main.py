from __future__ import annotations

import asyncio
import hmac
import logging
from contextlib import asynccontextmanager
from datetime import datetime, timezone
from typing import Annotated

from fastapi import Depends, FastAPI, HTTPException, status
from fastapi.security import HTTPBasic, HTTPBasicCredentials
from influxdb_client import InfluxDBClient

from .config import settings
from .mqtt_bridge import MqttBridge
from .schemas import CommandResult, IndicatorCommand

logging.basicConfig(level=logging.INFO)
logger = logging.getLogger("labsentinel.gateway")
basic = HTTPBasic(auto_error=False)
influx: InfluxDBClient | None = None
bridge: MqttBridge | None = None


def require_operator(credentials: Annotated[HTTPBasicCredentials | None, Depends(basic)]) -> str:
    if credentials is None or credentials.username != "operator" or not hmac.compare_digest(
        credentials.password, settings.ui_operator_password
    ):
        raise HTTPException(status_code=status.HTTP_401_UNAUTHORIZED,
                            detail="Operator sign-in required", headers={"WWW-Authenticate": "Basic"})
    return credentials.username


@asynccontextmanager
async def lifespan(app: FastAPI):
    global influx, bridge
    influx = InfluxDBClient(url=settings.influx_url, token=settings.influx_token, org=settings.influx_org)
    bridge = MqttBridge(settings, influx)
    bridge.start()
    yield
    if bridge:
        bridge.stop()
    if influx:
        influx.close()


app = FastAPI(title="LabSentinel Gateway", version="0.1.0", lifespan=lifespan)


def is_stale(snapshot: dict) -> bool:
    last_received = snapshot.get("last_received_at")
    if not last_received:
        return True
    try:
        return (datetime.now(timezone.utc) - datetime.fromisoformat(last_received)).total_seconds() > 15
    except ValueError:
        return True


@app.get("/healthz")
def healthz():
    return {"ok": True, "mqtt_connected": bool(bridge and bridge.connected.is_set()),
            "timestamp": datetime.now(timezone.utc).isoformat()}


@app.get("/api/summary")
def summary(_: Annotated[str, Depends(require_operator)]):
    if bridge is None:
        raise HTTPException(503, "Gateway is starting")
    snapshot = bridge.latest_snapshot()
    return {"mode": "actual", "mqtt_connected": bridge.connected.is_set(), "stale": is_stale(snapshot),
            "last_received_at": snapshot.get("last_received_at"), "device": snapshot,
            "counters": bridge.stats_snapshot()}


@app.get("/api/history")
async def history(window: str = "6h", _: str = Depends(require_operator)):
    durations = {"1h": "1h", "6h": "6h", "24h": "24h", "7d": "7d"}
    if window not in durations:
        raise HTTPException(422, "window must be one of 1h, 6h, 24h, or 7d")
    if influx is None:
        raise HTTPException(503, "InfluxDB is not available")
    query = f'''from(bucket: "{settings.influx_bucket}")
  |> range(start: -{durations[window]})
  |> filter(fn: (r) => r._measurement == "lab_equipment" and r.device_id == "{settings.device_id}")
  |> filter(fn: (r) => contains(value: r._field, set: ["temperature_c", "humidity_pct", "light_raw", "light_lux", "proximity_raw", "pitch_deg", "roll_deg", "motion_event", "actual_output"]))
  |> aggregateWindow(every: 10s, fn: last, createEmpty: false)
  |> pivot(rowKey: ["_time"], columnKey: ["_field"], valueColumn: "_value")
  |> sort(columns: ["_time"])
'''
    try:
        tables = await asyncio.to_thread(influx.query_api().query, query, org=settings.influx_org)
    except Exception as exc:
        logger.exception("Influx query failed")
        raise HTTPException(503, "History is temporarily unavailable") from exc
    points = []
    for table in tables:
        for record in table.records:
            points.append({key: (record.values.get(key).isoformat() if isinstance(record.values.get(key), datetime)
                                  else record.values.get(key))
                           for key in ("_time", "temperature_c", "humidity_pct", "light_raw", "light_lux",
                                       "proximity_raw", "pitch_deg", "roll_deg", "motion_event", "actual_output")
                           if record.values.get(key) is not None})
    return {"mode": "actual", "window": window, "points": points}


@app.post("/api/commands/indicator", response_model=CommandResult)
async def command_indicator(body: IndicatorCommand, _: Annotated[str, Depends(require_operator)]):
    if bridge is None or not bridge.connected.is_set():
        raise HTTPException(503, "Device command channel is unavailable")
    snapshot = bridge.latest_snapshot()
    if snapshot.get("state") == "offline" or is_stale(snapshot):
        raise HTTPException(409, "Device is offline or has not reported recently")
    result = await bridge.publish_indicator(body.state)
    return CommandResult(**result)


