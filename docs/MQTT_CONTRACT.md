# MQTT Contract

Topic root: `bca182/{group_id}/{device_id}`. Group and device identifiers are local configuration values and must be unique.

| Topic suffix | Direction | Payload purpose |
|---|---|---|
| `/telemetry` | Device publishes | Device/boot IDs, sequence, uptime, temperature C, humidity %, light reading, proximity count, acceleration g, gyro degrees/s, pitch/roll, motion event, actual output |
| `/status` | Device publishes | Online/offline, Wi-Fi/MQTT state, actual output, and fault/status codes; online/offline status is retained and has an offline Last Will |
| `/cmd/indicator` | Device subscribes | JSON command with command ID and state `ON` or `OFF`; command messages are not retained |
| `/ack` | Device publishes | Command ID, accepted/rejected result, actual state, and reason/status |

Use QoS 1 for commands and acknowledgments. Telemetry values must be finite and have verified units. Each sensor field is independently optional: the firmware sends JSON `null` when a read failed or no sample exists yet, and the gateway/InfluxDB store no point for that field. AP3216C light is reported as `light_raw` counts and calibrated `light_lux` (2026-12-17 phone lux-meter reference: 180 lx at raw 390 counts; zero-origin scale 6/13 lx/count; enabled with `LABSENTINEL_LUX_VERIFIED`). `light_lux` is `null` when the ALS read is invalid. Proximity is a sensor count, not distance in millimeters.

`boot_id` changes on every reset (`<device_id>-<8 hex>`), telemetry `seq` increases per published sample, and `uptime_ms` is monotonic since boot. The gateway counts boot changes, sequence gaps, and rejected payloads and exposes them in `/api/summary` under `counters`.

Status is retained, published on connect and every 30 seconds, and carries `state`, `wifi_connected`, `mqtt_connected`, `actual_output`, and an optional `fault_code`. The Last Will publishes offline with `actual_output: "UNKNOWN"`. The gateway accepts commands only while the broker connection is up and the latest device report is younger than 15 seconds; otherwise it returns HTTP 409.

The gateway validates shape, types, identifiers, and plausible sensor ranges. Invalid payloads are counted and rejected; they never become fabricated Influx points. The gateway records UTC receive time, group/device tags, and device sequence/uptime. Requested state and actual output state are stored separately.

