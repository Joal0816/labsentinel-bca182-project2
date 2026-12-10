# System Architecture

## Data and control flow

```text
RT-Spark sensors and button/LED
  -> STM32Cube HAL/LL + FreeRTOS tasks
  -> MQTT telemetry/status/ack topics
  -> authenticated local Mosquitto
  -> Python gateway: validate, ingest, query, command, sequence accounting
  -> InfluxDB -> Grafana history and alerts
  -> React operator UI via same-origin HTTP polling
```

The browser does not receive broker or Influx credentials and never talks directly to MQTT. The gateway is the boundary between browser requests, MQTT topics, and InfluxDB. The public deployment is demo-only; the local actual mode reads from the gateway and never substitutes fixture data for missing device values. The operator UI polls `/api/summary` and `/api/history` every five seconds; no streaming endpoint is exposed.

## Firmware tasks and timing

| Task | Target cadence / priority | Responsibility |
|---|---|---|
| Motion acquisition | 50 Hz, highest acquisition priority | Read ICM20608 after bus mapping; compute pitch/roll and a one-second motion summary |
| Environment/optical acquisition | Every 2 seconds, medium priority | Read AHT10 and AP3216C; preserve units, status, and monotonic sequence |
| Control | Event-driven, medium-high priority | Validate command, debounce local button, drive verified LED, maintain actual state, enqueue acknowledgment |
| Communications | Publish every 5 seconds, status every 30 seconds, low priority | Manage Wi-Fi/MQTT reconnects, publish telemetry/status, receive commands without blocking sensing |
| Health/diagnostics | Every second, low priority | Record task heartbeat, minimum heap, stack high-water marks, and faults; print a health line once per minute when the console UART is enabled |

Use queues for sensor snapshots, commands, and acknowledgments; event groups for connectivity; a mutex only where the verified bus is shared. Use `vTaskDelayUntil` for periodic work. HAL timekeeping and FreeRTOS SysTick ownership must be verified before enabling HAL timeouts under the scheduler.

Telemetry is built by `firmware/src/telemetry_format.c`, a HAL-free module shared with the host tests. Each sensor field carries its own validity flag; an unread or failed value is serialized as JSON `null`. The AP3216C raw ALS count is always reported when the read succeeds, but `light_lux` remains `null` until `LABSENTINEL_LUX_VERIFIED` is defined after calibration. Status includes `fault_code: "hardware_unverified"` while the compile profile carries `RT_SPARK_HARDWARE_UNVERIFIED`.

`boot_id` is `<device_id>-<8 hex digits>` from the STM32 RNG at startup (unique-ID fallback), so a reset is distinguishable from a sequence gap. The gateway counts telemetry, boot changes, sequence gaps, and rejected payloads; `/api/summary` exposes them under `counters`. Commands are refused with HTTP 409 when the device is offline or has not reported within 15 seconds.

The optional console (`LABSENTINEL_CONSOLE_UART` in `secrets.h`) retargets `_write` to a UART and prints a periodic health line with heartbeats, heap, stack headroom, and fault counters. With no console configured, newlib's stub discards `printf` output, so it is not evidence until the UART is enabled and the pins are verified.

## Time and outage behavior

Each telemetry message carries boot ID, monotonic uptime, and sample sequence. Use a verified RTC if present; otherwise the gateway assigns UTC receive time and retains device uptime/sequence. Sensor and control tasks keep running through outages. Do not promise replay unless fitted nonvolatile storage and its driver are verified; report missing intervals and resume fresh telemetry after reconnection.

## Software-only path

`tools/simulate_device.py` speaks the device side of the contract from a workstation: telemetry every period, retained online/offline status, QoS 1 command subscription and acknowledgments, duplicate-id idempotency, and the offline Last Will. It supports `healthy`, `motion`, `fault`, and `invalid` scenarios and `--dry-run`. The gateway, InfluxDB, Grafana, and UI can therefore be verified end to end before the board is available; simulated values are never hardware evidence.

The Grafana dashboard uses dashboard variables `$bucket` (constant, `lab_sentinel`) and `$device` (query over the `device_id` tag). Panel queries do not rely on environment-variable interpolation inside dashboard JSON, which Grafana does not support.

