# LabSentinel: Logging, Monitoring, and Controlling an Equipment Station

**Course:** BCA182 Embedded Systems Programming  
**Project:** Project 2 — RT-Spark (Spark-1) STM32F407ZGT6  
**Status:** Software path implemented and verified on the physical RT-Spark Spark-1 HW V1.1 board on 2026-12-17 (live sensors, Wi-Fi/MQTT, authenticated gateway/InfluxDB/Grafana, operator UI, command/ack and continuity tests).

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

The actual RT-Spark Spark-1 board is available (STM32F407ZGT6 package, PCB silkscreen **HW: V1.1**, date code 24/23), photographed front and back on 2026-12-17 (`evidence/2026-12-17_board_front.png`, `evidence/2026-12-17_board_back.png`). The SWD identification/clock reads and per-module verification are in `evidence/2026-12-17_board-identity.txt` and `docs/HARDWARE_INVENTORY.md`; all mappings below are verified against this board.

| Component | Intended use | Firmware mapping | Status |
|---|---|---|---|
| RT-Spark STM32F407ZGT6 | Target MCU | STM32Cube, FreeRTOS, PlatformIO Spark-1 profile; HSE 8 MHz PLL -> 168 MHz; ST-Link SWD | Verified; DEV_ID 0x413, 1 MiB flash, HW V1.1 |
| AHT10/AHT21 | Temperature/humidity | Soft I2C3: SCL PE0, SDA PE1, address `0x38` | Verified; breathing raised RH 62.1 -> 66.1 % |
| AP3216C | Light/proximity | Soft I2C2: SCL PF1, SDA PF0, address `0x1E` | Verified raw counts/proximity; lux withheld pending reference calibration |
| ICM20608 | Accel/gyro, motion event | Soft I2C2: SCL PF1, SDA PF0, address `0x68`, WHO_AM_I `0xAF` | Verified; tilt -23.2 deg asserted event, level cleared it |
| RW007 Wi-Fi | MQTT transport | SPI2: SCK PB13, MISO PC2, MOSI PC3, CS PF10, RST PG15, INT PG11 | Verified join/DHCP/MAC; MQTT over TCP |
| User button | Local indicator toggle | PC0, active-low, pull-up, 30 ms debounce | Verified (two user presses toggled ON/OFF) |
| User LED | Local/remote indicator | PF11, GPIOF, common-anode active low, open-drain, default OFF | Verified (blue LED ON/OFF) |
| 19-LED matrix | Local status display | PF2 enable (active low), PA7 data (SK6805 chain) | Verified; colours idle green / ON blue / motion amber / offline red |
| LCD / RGB / IR / buzzer | Optional feedback | Not driven by this build | Documented limitation |
| RTC | Optional wall-clock timestamps | Not integrated; uptime/boot sequence used | Documented limitation |
| SPI Flash / microSD | Optional outage buffering | Not integrated | Documented limitation |

## 4. FreeRTOS design

| Task | Priority | Period / trigger | Responsibility |
|---|---:|---|---|
| Motion | 5 | 20 ms (`vTaskDelayUntil`) | Read ICM20608, derive g/dps/pitch/roll, learn level baseline when still, drive motion detector (15 deg / 0.20 g, 200 ms assert / 500 ms clear) |
| Control | 4 | 20 ms queue wait | Validate commands, drive PF11, debounce PC0 press-edge, publish actual state to ack queue |
| Environment | 3 | 2 s (`vTaskDelayUntil`) | Read AHT10/AHT21 and AP3216C, attach sequence and uptime, overwrite latest environment sample |
| Communications | 2 | 10 ms polling | RW007/lwIP/MQTT service, 5 s telemetry, 30 s status, ack, subscribe/command callback, reconnect |
| Display | 1 | 250 ms (`vTaskDelayUntil`) | Drive the 19-LED matrix status colour from MQTT state, motion event and actual output |
| Health | 1 | 1 s (print every 10 s with console) | Record heap high-water mark and task stack high-water marks; print live diagnostics |

Synchronization:

- `control_queue` (depth 8) carries parsed remote commands from the MQTT callback to the control task.
- `ack_queue` (depth 8) carries accepted/rejected command results from the control task to the communications task.
- `latest_environment` and `latest_motion` are depth-1 overwrite queues, so telemetry always reads the newest sample without blocking sensor acquisition.
- Task stacks are 384 words (motion, environment, control), 2048 words (communications), 640 words (health) and 384 words (display); creation is checked with `configASSERT`. The 2048-word network stack is required by the RW007 `wait_resp`/`fetch_packet` 1608-byte frame buffers; health's float `printf` required the larger health stack.
- The HAL tick runs from TIM6 because FreeRTOS owns SysTick (verified on the board).
- A FreeRTOS mutex serializes access to the shared soft-I2C buses.
- Sensor reads use bounded mutex timeouts; network faults never block the sensor or control tasks; verified during the broker outage.
- The communications task retries Wi-Fi join and MQTT connection without reflashing; verified reconnect after a broker outage.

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
- Status is published on connect and every 30 s, retained, with an optional `fault_code` (`sensor_fault` only after a sensor read failure; absent when healthy).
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

The provisioned Grafana dashboard defines `$bucket` (constant `lab_sentinel`) and `$device` (query over the `device_id` tag, with no hard-coded device default so it auto-discovers `rt-spark-01` in the live test). It includes temperature/humidity, light/proximity, orientation, motion events, device/network state, commanded-versus-actual output, a last-telemetry table, and a temperature threshold; the state/motion panels use value mappings for booleans/strings and clean display names.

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

Local button input and remote commands have equal priority: the most recent request wins. Button presses are debounced for 30 ms and toggle only on the released-to-pressed edge (no auto-repeat while held); two user presses were observed to toggle ON then OFF. A repeated command ID acknowledges the current actual state without toggling twice. Default startup state is OFF. The output is a low-voltage onboard LED, not an external power load.

## 8. Verification performed

All software checks and hardware tests below were rerun or captured on 2026-12-17 on the **RT-Spark Spark-1 HW V1.1** board. Full per-test details and evidence links are in `docs/VERIFICATION.md`.

| Check | Command / condition | Result (2026-12-17) |
|---|---|---|
| Firmware compile | `pio run -e rt_spark_f407zg_compile_only` | Pass; RAM 60,480 / 131,072 B, flash 75,444 / 1,048,576 B (`evidence/firmware-build.txt`) |
| Fresh build without local secrets | rename `secrets.h`, run `pio run` | Pass via `secrets.example.h` fallback (`evidence/firmware-build-no-secrets.txt`) |
| Host logic checks | `CC="zig cc" sh tools/run_host_tests.sh` | Pass (`evidence/host-tests.txt`) |
| Firmware payload contract | `tools/check_payload_schema.py --cc "zig cc"` | Pass (`evidence/payload-schema.txt`) |
| Gateway schema, bridge and API tests | `pytest -q` in `services/gateway` | 28 passed (`evidence/gateway-tests.txt`) |
| Simulator contract | `python tools/simulate_device.py --dry-run --scenario motion` | Pass; software-only, not hardware evidence (`evidence/simulator-dry-run.txt`) |
| Frontend builds | `npm run build` and `npm run build:actual` in `frontend` | Pass (`evidence/frontend-build.txt`, `evidence/frontend-build-actual.txt`) |
| Float/console symbols | `arm-none-eabi-nm firmware.elf` | `_printf_float` and `_write` linked (`evidence/firmware-symbols.txt`) |
| Board identity, clock and pin inventory | Photos, SWD reads, ST-Link upload, boot I2C scan | Spark-1 HW V1.1; DEV_ID `0x413`, 1 MiB flash; HSE 8 MHz PLL -> 168 MHz; ST-Link upload/verify OK; I2C `0x10/0x1E/0x68` and `0x38`; boot scan `aht10=1/1 ap3216c=1/1 icm20608=1/1` (`evidence/2026-12-17_board_front.png`, `evidence/2026-12-17_board_back.png`, `evidence/2026-12-17_board-identity.txt`) |
| AHT10/AHT21 controlled change | User breathed gently on sensor | RH 62.1–62.8 % → 65.3/65.4/66.1 % peak, T 27.2 → 27.3 °C, then decayed; relative change only, no reference chamber (`evidence/2026-12-17_hardware-trial.txt/.jsonl`) |
| AP3216C light/proximity | User covered/uncovered optical sensor | light_raw 12–15 → 0 → 30; proximity_raw 0–6 → 386/82/1023 → 0; `light_lux` stays null (`evidence/2026-12-17_hardware-trial.*`) |
| ICM20608 motion | Stationary baseline, tilt, level | pitch ~0/roll ~-1.9°, event false; tilt pitch -23.2°/roll 8.3°, event true; level -3.91/-3.61°, event false; detector 15°/0.20 g, 200 ms assert/500 ms clear (`evidence/2026-12-17_hardware-trial.*`) |
| Button + indicator + matrix | Two user Key0 presses; visual confirmation | OFF → ON → OFF; blue PF11 LED ON/OFF; 19-LED matrix green idle / blue ON / amber motion / red offline; user-confirmed (`evidence/2026-12-17_hardware-trial.txt`, `evidence/2026-12-17_network-recovery.txt`) |
| MQTT to InfluxDB/Grafana | Live authenticated Mosquitto 2.0.15 + gateway + InfluxDB 2.7.12 + Grafana 13.3.0 | Gateway `/api/summary` live, `/api/history` 242 points, Influx field counts 479 samples/field, 83 status field samples, Grafana dashboard auto-selected `rt-spark-01` and rendered live panels (`evidence/2026-12-17_gateway-influx.txt`, `evidence/2026-12-17_grafana-dashboard*.png`) |
| Valid commands | 10 MQTT commands + gateway API ON/OFF | 10/10 accepted with matching actual_state; gateway API accepted ON/OFF; physical LED/matrix confirmed |
| Duplicate/invalid commands | Re-sent ID final-10 with opposite command; two malformed payloads | Duplicate acked `accepted:true, actual_state:OFF` without toggling (0.087 s); invalid payloads produced no ack; serial `reject=2`, faults=0 (`evidence/2026-12-17_command-trials.*`) |
| Network recovery | Broker stopped, Key0 pressed offline, broker restarted | Sensors/heartbeats continued (faults=0); local button set out=ON while offline; broker restart reconnected without reflash; same boot_id, status online out=ON; sequence gap counted for one lost publish (`evidence/2026-12-17_network-recovery.*`) |
| Ten command-response trials | 10 alternating ON/OFF commands | 10/10 accepted; min 0.073 s, median 0.089 s, max 0.369 s (targets median <1 s, max <2 s) |
| Thirty-minute continuity | Continuous MQTT telemetry + serial health soak | 367/367 expected telemetry over 1,831.1 s uptime span (360 per 30 min) at 5 s cadence; seq 238–604, 0 gaps, 1 boot_id, 62 online statuses, 184 health lines, faults=0, reject=0, heap 13,424 B, no resets/timeouts (`evidence/2026-12-17_soak-30min.txt/.json/.jsonl`) |
| Operator UI live | Chromium actual mode against local gateway | Gateway connected / all systems reporting / live values; Turn on → “Device acknowledged on · actual state verified.” with ACTUAL STATE ON; Turn off restored OFF (`evidence/2026-12-17_operator-ui_actual-live.png`, `evidence/2026-12-17_operator-ui_actual-ack.png`); earlier demo/offline/responsive/reduced-motion checks remain in `evidence/2026-12-10_*` |
| CI workflow | GitHub Actions on push of commit `1500437` | Pass, run `50047878169` on 2026-12-17: all six jobs (firmware, host-tests, payload-contract, dashboard, gateway, frontend) passed; only Node 20 deprecation annotations (<https://github.com/Joal0816/labsentinel-bca182-project2/actions/runs/50047878169>) |

### Still pending / limits

- **AP3216C `light_lux`:** intentionally `null`; reference-meter calibration is still required before defining `LABSENTINEL_LUX_VERIFIED`. Raw light/proximity counts are reported.
- **Optional modules:** ST7789 colour LCD, audio/buzzer, RTC, SPI flash and microSD are fitted/documented on Spark-1 but not driven by this build; the 19-LED matrix is driven with status colours.
- **Bench environment:** Docker was unavailable on the verification workstation; portable Mosquitto/InfluxDB/Grafana copies were run with the repository configuration and a local TCP relay (Windows firewall without elevation). This is recorded in `docs/VERIFICATION.md` and `evidence/README.md`.

## 9. Limitations and exclusions

- The fitted RT-Spark Spark-1 HW V1.1 board was verified on 2026-12-17 (SWD ID/clock, pin map, upload, sensors, Wi-Fi/MQTT, outputs and reliability). The PlatformIO board/environment identifiers keep their historical `rtspark_f407zg_unverified` / `rt_spark_f407zg_compile_only` names for script compatibility; the inventory records the verified HW V1.1 mapping.
- The ST7789 colour LCD, RGB/IR modules, buzzer, RTC, SPI flash and microSD are fitted/documented on Spark-1 but are not driven by the Project 2 firmware. The single PF11 indicator LED and the 19-LED status matrix are driven and verified; LED-matrix colours are status-only (no scrolling text/graphics).
- The public dashboard is demo-only. Actual mode is local and requires the gateway, broker, InfluxDB, Grafana, and the physical board. Docker was not installed on the verification workstation, so portable Mosquitto 2.0.15, InfluxDB 2.7.12 and Grafana 13.3.0 were run with the repository configuration; the Compose files remain the standard reproduction path.
- Serial diagnostics require `LABSENTINEL_CONSOLE_UART 1` (verified USART1 PA9/PA10 via the ST-Link VCP, 115200 8N1); with `0`, newlib discards `printf` output. Health output is every 10 s and prints floats (`-u _printf_float` linked).
- AP3216C `light_lux` is withheld (`null`) until the conversion is calibrated against a reference meter; `light_raw` and `proximity_raw` are reported and were exercised with cover/uncover trials. The AHT10/AHT21 trial used breathing as a relative reference, not a calibrated chamber.
- `tools/simulate_device.py` exercises the software path with synthetic contract messages. Those values are not hardware evidence and are never written to the public demo.
- The client-facing UI was verified in Chromium on the local gateway; public hosting remains demo-only.

## 10. Reproduction

```sh
# Local secrets and broker password file
sh tools/bootstrap_local.sh
# edit .env (GROUP_ID, DEVICE_ID) and firmware/include/secrets.h

# Firmware
pio run -e rt_spark_f407zg_compile_only
pio run -e rt_spark_f407zg_compile_only -t upload   # ST-Link SWD, verified board

# Host and contract checks
CC="zig cc" sh tools/run_host_tests.sh
python tools/check_payload_schema.py --cc "zig cc"
cd services/gateway && python -m pytest -q

# Frontend
cd ../../frontend
npm ci
npm run build
npm run build:actual

# Local stack (requires Docker; portable services were used on the verification workstation)
docker compose up --build -d
python tools/simulate_device.py --period 5
```

The live board was flashed over SWD after the revision, clock, pin map, upload and recovery path were recorded in `docs/HARDWARE_INVENTORY.md`; that board is the source of the 2026-12-17 evidence.
