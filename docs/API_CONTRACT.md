# Gateway API Contract

The Android client (or any other operator client) talks to the local gateway over
HTTP. It never connects to Mosquitto or InfluxDB directly.

## Base URL and authentication

- Local: `http://127.0.0.1:8080` (Compose UI/nginx proxy) or `http://127.0.0.1:8000` (gateway directly).
- Every `/api/*` request requires HTTP Basic auth: username `operator`, password `UI_OPERATOR_PASSWORD` from `.env`.
- `/healthz` is unauthenticated and returns no measurements.
- For a device on the LAN, put the gateway behind TLS (reverse proxy) before sending the operator password over Wi-Fi. Native Android clients do not need CORS.

## Endpoints

### `GET /healthz`

```json
{"ok": true, "mqtt_connected": true, "timestamp": "2026-12-10T08:00:00+00:00"}
```

### `GET /api/summary`

```json
{
  "mode": "actual",
  "mqtt_connected": true,
  "stale": false,
  "last_received_at": "2026-12-10T08:00:00+00:00",
  "device": {
    "device_id": "rt-spark-01",
    "boot_id": "rt-spark-01-1a2b3c4d",
    "seq": 119,
    "state": "online",
    "actual_output": "OFF",
    "temperature_c": 24.7,
    "humidity_pct": 51.2,
    "light_raw": 420,
    "light_lux": 193.85,
    "proximity_raw": 12,
    "motion_event": false
  },
  "counters": {
    "telemetry_received": 120,
    "sequence_gaps": 0,
    "boot_changes": 0,
    "rejected_payloads": 0,
    "last_seq": 119,
    "last_boot_id": "rt-spark-01-1a2b3c4d"
  }
}
```

- Sensor fields that were not read are `null`, never `0`.
- `stale` is true when the last device report is older than 15 seconds or absent.
- `device.state` comes from the retained status message; `offline` after the Last Will.
- `device.fault_code` is optional and appears as `sensor_fault` only after a sensor read failure; it is absent when all reads and status are healthy.

### `GET /api/history?window=1h|6h|24h|7d`

```json
{"mode": "actual", "window": "6h", "points": [
  {"_time": "2026-12-10T07:55:00+00:00", "temperature_c": 24.6, "humidity_pct": 51.0,
   "light_raw": 412, "proximity_raw": 11, "motion_event": false, "actual_output": "OFF"}
]}
```

Points are aggregated to 10-second buckets with `last()` and may omit fields that were `null`.

### `POST /api/commands/indicator`

Request: `{"state": "ON"}` or `{"state": "OFF"}`.

```json
{"command_id": "0a5f...", "requested_state": "ON", "accepted": true,
 "actual_state": "ON", "reason": null, "timed_out": false}
```

- The gateway publishes `{"command_id":"...","command":"ON"}` to the command topic at QoS 1 and waits up to 2 seconds for the acknowledgment.
- `accepted` is `null` and `timed_out` is `true` when no acknowledgment arrived; `actual_state` is then `UNKNOWN`.
- HTTP 409: device offline or stale (no report for 15 s). HTTP 503: broker/device channel unavailable. HTTP 401: bad credentials. HTTP 422: invalid body.

## Error body

All errors use FastAPI's shape: `{"detail": "message"}`.

## Device-side contract

If the client also publishes device messages, follow `docs/MQTT_CONTRACT.md`:
`sensor values may be null`, `boot_id` changes every boot, telemetry `seq` increases,
status is retained, and command payloads are exactly
`{"command_id": "<1-36 chars A-Z a-z 0-9 _ ->", "command": "ON"|"OFF"}`.
