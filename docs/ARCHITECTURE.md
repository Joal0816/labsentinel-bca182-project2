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
| Motion acquisition | 50 Hz, highest acquisition priority | Read ICM20608 after bus mapping; compute pitch/roll; assert/clear `motion_event` with 15 deg / 0.20 g thresholds, 200 ms assert and 500 ms clear; learn the level baseline only when still; beep PB0 on a new motion edge |
| Environment/optical acquisition | Every 2 seconds, medium priority | Read AHT10 and AP3216C; preserve units, status, and monotonic sequence |
| Control | Event-driven (20 ms wait), medium-high priority | Validate command, 30 ms debounced press-edge local button, drive verified PF11 LED, maintain actual state, enqueue acknowledgment; service PB0 beep deadline |
| Communications | 10 ms poll; telemetry every 5 s; status every 30 s; low priority | RW007/lwIP/MQTT service, reconnect/resubscribe, publish telemetry/status, receive/ack commands without blocking sensing (2048-word stack) |
| Audio capture/meter | 5 ms poll, medium priority | ES8388/I2S3 16 kHz PCM16 DMA capture (15.7 ms half-buffer), RMS/peak/frequency meter; log and expose values for LCD; no cloud upload or classifier in Project 2 (384-word stack) |
| Health/diagnostics | Every second, low priority | Record task heartbeats, minimum heap, stack high-water marks, and faults; service USART1 console commands; print a health line every 10 s when the console UART is enabled (640-word stack; prints floats) |
| Display (LED matrix + ST7789) | Every 250 ms, low priority | Drive the fitted 19-LED SK6805 matrix (green online idle, blue output ON, amber motion, red offline) and the 240x240 ST7789 station dashboard (TEMP/HUMID/LIGHT/PROX/MOTION/OUT/WIFI/MQTT/MIC/UTC clock) (640-word stack) |

Queues carry sensor snapshots, commands, and acknowledgments; a FreeRTOS mutex serializes access to the shared soft-I2C buses; connectivity is polled and retried by the communications task with bounded timeouts. Use `vTaskDelayUntil` for periodic work. The HAL tick runs from TIM6 and FreeRTOS owns SysTick (verified on the board).

Telemetry is built by `firmware/src/telemetry_format.c`, a HAL-free module shared with the host tests. Each sensor field carries its own validity flag; an unread or failed value is serialized as JSON `null`. The AP3216C raw ALS count is always reported when the read succeeds; `light_lux` is published after calibration and `LABSENTINEL_LUX_VERIFIED` (2026-12-17 phone reference: 180 lx at raw 390 counts, zero-origin scale 6/13 lx/count). With the flag disabled the telemetry continues to send `light_lux: null`. Status carries `fault_code: "sensor_fault"` only when a sensor read has failed; otherwise the field is absent.

`boot_id` is `<device_id>-<8 hex digits>` from the STM32 RNG at startup (unique-ID fallback), so a reset is distinguishable from a sequence gap. The gateway counts telemetry, boot changes, sequence gaps, and rejected payloads; `/api/summary` exposes them under `counters`. Commands are refused with HTTP 409 when the device is offline or has not reported within 15 seconds.

The console (`LABSENTINEL_CONSOLE_UART` in `secrets.h`) retargets `_write` to a UART. On this board USART1 (PA9/PA10 through the ST-Link VCP, 115200 8N1) is verified and enabled, and prints sensor/link diagnostics plus a health line (UTC RTC, heartbeats, heap, stack headroom, faults, live readings, output state, beep count) every 10 s with stdout unbuffered. USART1 RX is interrupt-buffered for `TIME <unix_epoch>`, `TIME?`, and `BEEP` console commands (`tools/board_console.py`). With `LABSENTINEL_CONSOLE_UART 0`, newlib's stub discards `printf` output and the console RX command handler receives nothing.

At boot, before the scheduler, the firmware initializes the internal RTC from the fitted 32.768 kHz LSE, probes the onboard W25Q64 SPI flash for a persistent boot-record log (last 4 KiB sector; the shared SPI2 bus keeps RW007 selected off), probes the TF socket via SDIO without writing, and starts the PB0 buzzer self-test. The LCD and audio task initialize after the scheduler starts. These optional modules do not change the MQTT payload contract.

## Time and outage behavior

Each telemetry message carries boot ID, monotonic uptime, and sample sequence. The internal RTC provides a local UTC wall clock when synchronized over the USART1 console (`TIME <epoch>`); the gateway still assigns UTC receive time and retains device uptime/sequence. Sensor and control tasks keep running through outages. Do not promise replay unless fitted nonvolatile storage and its driver are verified; the W25Q64 currently stores boot records only, not an outage telemetry queue, and the microSD socket has not been exercised with a card. Report missing intervals and resume fresh telemetry after reconnection.

## Software-only path

`tools/simulate_device.py` speaks the device side of the contract from a workstation: telemetry every period, retained online/offline status, QoS 1 command subscription and acknowledgments, duplicate-id idempotency, and the offline Last Will. It supports `healthy`, `motion`, `fault`, and `invalid` scenarios and `--dry-run`. The gateway, InfluxDB, Grafana, and UI can therefore be verified end to end before the board is available; simulated values are never hardware evidence.

The Grafana dashboard uses dashboard variables `$bucket` (constant, `lab_sentinel`) and `$device` (query over the `device_id` tag). The `$device` variable has no hard-coded default so Grafana selects the discovered device (verified with `rt-spark-01`). Panel queries do not rely on environment-variable interpolation inside dashboard JSON, which Grafana does not support.

