# LabSentinel: Logging, Monitoring, and Controlling an Equipment Station

**Course:** BCA182 Embedded Systems Programming  
**Project:** Project 2 — RT-Spark (Spark-1) STM32F407ZGT6  
**Status:** Software path implemented and compile-tested; physical board verification pending.

## 1. Application problem

Laboratory equipment stations are often left running in rooms whose temperature, humidity, light level, and physical stability are not continuously observed. A failed ventilation fan, a blocked enclosure, an unexpected bump, or a light left on can damage equipment or invalidate an experiment. LabSentinel monitors those conditions, records them over time, and gives an authorized operator a remote indicator control for the station.

The system senses:

- temperature and relative humidity from the onboard AHT10;
- ambient light and proximity from the onboard AP3216C;
- acceleration, angular rate, pitch, roll, and a motion event from the onboard ICM20608;
- local button input from the fitted user button.

It controls the fitted indicator LED locally and through MQTT. The LED is the safe output used for the remote-control demonstration; no mains or high-power load is switched.

## 2. Architecture

```text
AHT10 / AP3216C / ICM20608
        │ soft I2C
        ▼
STM32F407 FreeRTOS firmware ── RW007 Wi-Fi ── MQTT broker
        │                                      │
        │ local button / LED                   ├── gateway/API ── InfluxDB
        │                                      │        │
        └── serial diagnostics                 │        └── Grafana
                                               └── browser UI (demo or actual mode)
```

- **Firmware:** PlatformIO, STM32Cube HAL, FreeRTOS, no Arduino.
- **Transport:** RW007 Wi-Fi module over SPI2; lwIP with `NO_SYS=1`; MQTT over plain TCP.
- **Ingestion:** Python gateway subscribes to `telemetry`, `status`, and `ack`; validates payloads with Pydantic; writes measurements to InfluxDB.
- **Monitoring:** Grafana reads InfluxDB; the React/Vite operator UI reads the gateway API.
- **Control:** the gateway publishes a validated command to the device command topic; the device acknowledges the actual state.

## 3. Board and component inventory

The physical Project 2 board was unavailable during this work. The firmware therefore uses the mapping already validated on the Project 1 RT-Spark unit. **Every row below remains pending revalidation against the exact Project 2 board revision.**

| Component | Intended use | Firmware mapping | Status |
|---|---|---|---|
| RT-Spark STM32F407ZGT6 | Target MCU | STM32Cube, FreeRTOS, PlatformIO compile-only profile | Compile verified; board identity pending |
| AHT10 | Temperature/humidity | Soft I2C: SCL PE0, SDA PE1, address `0x38` | Pending board test |
| AP3216C | Light/proximity | Soft I2C: SCL PF1, SDA PF0, address `0x1E` | Pending board test |
| ICM20608 | Accel/gyro, motion event | Soft I2C: SCL PF1, SDA PF0, address `0x68` | Pending board test |
| RW007 Wi-Fi | MQTT transport | SPI2: SCK PB13, MISO PC2, MOSI PC3, CS PF10, RST PG15, INT PG11 | Pending board test |
| User button | Local indicator toggle | PC0, active-low, pull-up | Pending board test |
| User LED | Local/remote indicator | PF11, active-high, default OFF | Pending board test |
| LCD / LED matrix / RGB / IR | Optional feedback | Not integrated in this build | Documented limitation; inspect fitted revision |
| RTC | Optional wall-clock timestamps | Not integrated; uptime/boot sequence used | Documented limitation |
| SPI Flash / microSD | Optional outage buffering | Not integrated | Documented limitation |

The board inventory must be photographed and matched to the Spark-1 schematic/manual before these mappings are marked verified.

## 4. FreeRTOS design

| Task | Priority | Period / trigger | Responsibility |
|---|---:|---|---|
| Motion | 5 | 20 ms (`vTaskDelayUntil`) | Read ICM20608, derive g/dps/pitch/roll, overwrite latest motion sample |
| Control | 4 | 20 ms queue wait | Validate commands, drive PF11, handle PC0 button, publish actual state to ack queue |
| Environment | 3 | 2 s (`vTaskDelayUntil`) | Read AHT10 and AP3216C, attach sequence and uptime, overwrite latest environment sample |
| Communications | 2 | 50 ms polling | RW007/lwIP/MQTT service, 5 s telemetry, status, ack, command callback |
| Health | 1 | 1 s | Record heap high-water mark and task stack high-water marks |

Synchronization:

- `control_queue` (depth 8) carries parsed remote commands from the MQTT callback to the control task.
- `ack_queue` (depth 8) carries accepted/rejected command results from the control task to the communications task.
- `latest_environment` and `latest_motion` are depth-1 overwrite queues, so telemetry always reads the newest sample without blocking sensor acquisition.
- Task stacks are 384 words (motion, environment, control), 768 words (communications), and 256 words (health); creation is checked with `configASSERT`.
- A FreeRTOS mutex serializes access to the shared soft-I2C buses.
- Sensor reads use bounded mutex timeouts; network faults never block the sensor or control tasks.
- The communications task retries Wi-Fi join and MQTT connection without reflashing.

The command callback only parses and enqueues; it does not drive GPIO. The control task owns the output state and records the actual state separately from the requested state.

## 5. MQTT contract

Topic root: `bca182/<group_id>/<device_id>`.

| Direction | Topic | Payload |
|---|---|---|
| Device publishes | `.../telemetry` | `device_id`, `boot_id`, `seq`, `uptime_ms`, temperature, humidity, light raw/lux, proximity, accel g, gyro dps, pitch/roll, `motion_event`, `actual_output` |
| Device publishes | `.../status` | `device_id`, `state` (`online`/`offline`), Wi-Fi/MQTT flags, `actual_output` |
| Device subscribes | `.../cmd/indicator` | `{"command_id":"<id>","command":"ON"}` or `OFF` |
| Device publishes | `.../ack` | `device_id`, `command_id`, `accepted`, `actual_state`, optional `reason` |

Implementation details:

- Telemetry is published every 5 s at QoS 0. A sensor field that was not read successfully is sent as JSON `null`; the gateway stores no point for it.
- Status is published on connect and every 30 s, retained, with an optional `fault_code` (`hardware_unverified` while the compile profile is unverified).
- Commands are subscribed at QoS 1.
- Acknowledgements are published at QoS 1.
- Online status is QoS 1 and retained.
- The MQTT CONNECT includes a retained QoS 1 Last Will publishing `state:"offline"` with `actual_output:"UNKNOWN"`.
- Duplicate command IDs are idempotent: the device acknowledges the current actual state without toggling twice.
- Malformed commands are rejected before they reach the control task.
- Wi-Fi credentials and broker settings live in ignored `firmware/include/secrets.h`; `secrets.example.h` is the tracked template.

Example telemetry:

```json
{"device_id":"rt-spark-01","boot_id":"rt-spark-01-1a2b3c4d","seq":42,"uptime_ms":210000,"temperature_c":24.80,"humidity_pct":51.20,"light_raw":320,"light_lux":null,"proximity_raw":7,"accel_x_g":0.012,"accel_y_g":-0.004,"accel_z_g":0.998,"gyro_x_dps":0.15,"gyro_y_dps":-0.08,"gyro_z_dps":0.03,"pitch_deg":-0.69,"roll_deg":-0.23,"motion_event":false,"actual_output":"OFF"}
```

`boot_id` is regenerated from the STM32 RNG on each boot. `light_lux` stays `null` until the AP3216C conversion is checked against a reference and `LABSENTINEL_LUX_VERIFIED` is defined; `light_raw` is the unrounded ALS count.

## 6. InfluxDB and Grafana

The gateway validates each MQTT payload with the Pydantic models in `services/gateway/app/schemas.py` and writes timestamped records through its worker queue. The gateway assigns receipt time; the device supplies a per-boot `boot_id`, monotonic uptime, and sequence numbers, and the gateway counts boot changes, sequence gaps, and rejected payloads (`/api/summary` → `counters`).

The provisioned Grafana dashboard defines `$bucket` (constant `lab_sentinel`) and `$device` (query over the `device_id` tag) rather than relying on environment variables inside dashboard JSON. It includes temperature/humidity, light/proximity, orientation, motion events, device state, commanded-versus-actual output, a last-telemetry table, and a temperature threshold.

Dashboard requirements:

- temperature and humidity over time;
- light and proximity over time;
- acceleration/orientation metric and motion events;
- current connectivity, last received time, and commanded versus actual output;
- selectable time range and at least one threshold/event indicator.

| Measured signal | Source | Sampling | InfluxDB field |
|---|---|---|---|
| Ambient temperature | AHT10 | 2 s | `temperature_c` |
| Relative humidity | AHT10 | 2 s | `humidity_pct` |
| Ambient light (raw ALS counts) | AP3216C | 2 s | `light_raw` |
| Light in lux (withheld until calibrated) | AP3216C | 2 s | `light_lux` |
| Proximity count | AP3216C | 2 s | `proximity_raw` |
| Acceleration X/Y/Z (g) | ICM20608 | 50 Hz read, latest sample at publish | `accel_x_g`, `accel_y_g`, `accel_z_g` |
| Angular rate X/Y/Z (deg/s) | ICM20608 | 50 Hz read | `gyro_x_dps`, `gyro_y_dps`, `gyro_z_dps` |
| Pitch/roll (deg) | ICM20608 | 50 Hz read | `pitch_deg`, `roll_deg` |
| Motion event | ICM20608 threshold | 50 Hz derived | `motion_event` |
| Indicator output | Control task | 5 s telemetry, 30 s status | `actual_output` |
| Connectivity/fault state | Communications task | connect and 30 s | `state`, `wifi_connected`, `mqtt_connected`, `fault_code` |
| Command request and acknowledgment | Gateway/control task | per command | `requested_state`, `accepted`, `actual_state`, `command_id` |

The InfluxDB point timestamp is the gateway's UTC receive time; the firmware also sends `boot_id`, `uptime_ms`, and `seq`, which are stored to detect resets and gaps. Sensor values sampled at 50 Hz are not logged at 50 Hz: telemetry publishes the newest motion sample every 5 s.

The frontend supports demo mode with clearly labelled fixtures and actual mode that reads the gateway. Public deployment contains demo mode only.

## 7. Local and remote control logic

1. The gateway publishes `{"command_id":"...","command":"ON"}` to the command topic.
2. The communications task receives it and calls `control_parse_command`.
3. Valid commands enter `control_queue`; malformed or overlong payloads are rejected.
4. The control task checks the command ID against the last accepted ID.
5. If new, it drives PF11, records the actual state, and queues an acknowledgement.
6. If duplicate, it acknowledges the current actual state without changing it.
7. The communications task publishes the ack at QoS 1.
8. The local button toggles the same actual state; the next telemetry/status message reports it.

Local button input and remote commands have equal priority: the most recent request wins. Button presses are debounced for 30 ms. A repeated command ID acknowledges the current actual state without toggling twice. Default startup state is OFF. The output is a low-voltage onboard LED, not an external power load.

## 8. Verification performed

| Check | Command | Result |
|---|---|---|
| Firmware compile | `pio run -e rt_spark_f407zg_compile_only` | Pass on 2026-12-10; RAM 60,316 / 131,072 B, flash 70,512 / 1,048,576 B (`evidence/firmware-build.txt`) |
| Fresh-clone build without local secrets | rename `secrets.h`, run `pio run` | Pass on 2026-12-10 via `secrets.example.h` fallback (`evidence/firmware-build-no-secrets.txt`) |
| Host logic checks | `CC="zig cc" sh tools/run_host_tests.sh` | Pass on 2026-12-10; includes payload nulls and boot-ID formatting (`evidence/host-tests.txt`) |
| Firmware payload contract | `python tools/check_payload_schema.py --cc "zig cc"` | Pass on 2026-12-10; firmware JSON validates against the gateway schemas (`evidence/payload-schema.txt`) |
| Gateway schema, bridge, and API tests | `pytest -q` in `services/gateway` | 28 passed on 2026-12-10 (`evidence/gateway-tests.txt`) |
| Simulator contract | `python tools/simulate_device.py --dry-run` plus gateway tests | Pass on 2026-12-10 (`evidence/simulator-dry-run.txt`) |
| Frontend builds | `npm run build` and `npm run build:actual` in `frontend` | Pass on 2026-12-10 (`evidence/frontend-build.txt`) |
| Operator UI states | Browser verification at 1365 px and 390 px | Demo labels, fixture proximity/tilt, and simulated acknowledgment pass; wrong gateway password rejected; actual mode showed offline/stale values and disabled controls; 390 px layout had no horizontal overflow (`evidence/2026-12-10_operator-ui_*.png`). Keyboard, touch-target, and reduced-motion checks were recorded on 2026-12-09. |
| Float formatting link | `arm-none-eabi-nm firmware.elf \| grep -E ' _printf_float\| _write$'` | `_printf_float` and the newlib `_write` stub are linked; without a configured console the stub discards output (`evidence/firmware-symbols.txt`) |

### Hardware verification pending

The following are **not** claimed as observed:

- AHT10, AP3216C, and ICM20608 live readings and controlled changes.
- RW007 association, DHCP, MQTT connect/subscribe/publish, and reconnect.
- PF11 LED and PC0 button behavior.
- InfluxDB persistence and Grafana panels with real device data.
- Ten command-response trials (minimum, median, maximum).
- Thirty-minute continuity run with expected-versus-received telemetry counts.
- Board photographs, upload output, MQTT logs, database screenshots, and acknowledgement screenshots.

The verification matrix in `docs/VERIFICATION.md` is the authoritative pending/results table. Hardware evidence must be captured before any result is marked passed.

## 9. Limitations and exclusions

- The exact Project 2 board revision and fitted module population were unavailable.
- The pin map is inherited from Project 1 and must be revalidated.
- The board manifest is explicitly compile-only (`rtspark_f407zg_unverified`); upload/debug configuration is not validated.
- LCD, LED matrix, RGB/IR, RTC, SPI Flash, and microSD integration were not attempted. They require board-specific drivers and are documented as exclusions rather than claimed features.
- The public dashboard is demo-only. Actual mode is local and requires the gateway, broker, InfluxDB, Grafana, and the physical board.
- Serial diagnostics are compiled but disabled until `LABSENTINEL_CONSOLE_UART` names a verified debug UART; with no console configured, newlib discards `printf` output.
- AP3216C `light_lux` is withheld (`null`) until the conversion is calibrated; `light_raw` is reported instead.
- `tools/simulate_device.py` exercises the software path with synthetic contract messages. Those values are not hardware evidence and are never written to the public demo.

## 10. Reproduction

```sh
# Local secrets and broker password file
sh tools/bootstrap_local.sh
# edit .env (GROUP_ID, DEVICE_ID) and firmware/include/secrets.h

# Firmware
pio run -e rt_spark_f407zg_compile_only

# Host and contract checks
CC="zig cc" sh tools/run_host_tests.sh
python tools/check_payload_schema.py --cc "zig cc"
cd services/gateway && python -m pytest -q

# Frontend
cd ../../frontend
npm ci
npm run build
npm run build:actual

# Local stack (requires Docker)
docker compose up --build -d
python tools/simulate_device.py --period 5
```

Do not upload or publish until the board revision, pin map, clock, linker configuration, and recovery path are verified.
