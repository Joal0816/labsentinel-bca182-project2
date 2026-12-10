# Local gateway setup

The gateway is the only service that holds MQTT and InfluxDB credentials. It validates incoming telemetry/status/ack payloads, writes points using UTC receive time, provides authenticated summary/history/command APIs, and counts sequence gaps, boot changes, and rejected payloads.

## First-time setup

1. Run `sh tools/bootstrap_local.sh` from the repository root. It creates `.env`, generates local credentials, creates the ignored broker password file with `mosquitto_passwd`, and copies the firmware secrets template.
2. Set `GROUP_ID` and `DEVICE_ID` in `.env`, and fill in the Wi-Fi/broker values in `firmware/include/secrets.h`. Never commit either file.
3. Start the stack with `docker compose up --build -d`.
4. The actual UI is available at `http://127.0.0.1:8080`; Grafana is at `http://127.0.0.1:3000`. Both ports are loopback-bound by default. Do not expose the operator API to a public network without TLS and a reviewed access-control setup.

## Browser API

- `GET /api/summary` — latest actual snapshot, MQTT state, last-data time, stale flag, and `counters` (telemetry, sequence gaps, boot changes, rejected payloads).
- `GET /api/history?window=1h|6h|24h|7d` — InfluxDB history.
- `POST /api/commands/indicator` — authenticated `{"state":"ON"}` or `{"state":"OFF"}`. Returns command ID, acceptance, actual state, and timeout/rejection reason. Returns 409 when the device is offline or stale, and 503 when the broker connection is unavailable.
- `GET /healthz` — process and MQTT readiness only; contains no measurements.

The frontend sends HTTP Basic credentials only to the loopback gateway and keeps them in memory. The public demo build does not use this API and has no broker/database credentials.

## Failure behavior

- MQTT: paho reconnects with a 1–30 second backoff and re-subscribes on every successful CONNECT; the gateway stays up while the broker is unavailable.
- InfluxDB: the writer thread logs failures and continues. Writes queue up to 512 points; when the queue is full the new point is dropped and the event is logged rather than blocking MQTT.
- Commands: an acknowledgment timeout (default 2 s) returns `accepted: null` and `timed_out: true` instead of a fabricated state.
- Startup order: Compose waits for InfluxDB's health check before starting the gateway, and for the gateway `/healthz` before the UI.

## Software-only device

From the repository root, with the Compose broker running:

```sh
python tools/simulate_device.py --host 127.0.0.1 --period 5
```

The simulator publishes valid telemetry/status, subscribes to commands, and acknowledges them. `--scenario fault` emits contract-valid `null` fields, `--scenario invalid` emits rejected payloads for counter checks, and `--dry-run` prints payloads without a broker. Treat this as software verification only.

## Dashboard

The provisioned Grafana dashboard uses `$bucket` (constant `lab_sentinel`) and `$device` (query over the Influx `device_id` tag). Change `lab_sentinel` in `services/grafana/provisioning/dashboards/labsentinel.json` if the Influx bucket in `.env` differs.

