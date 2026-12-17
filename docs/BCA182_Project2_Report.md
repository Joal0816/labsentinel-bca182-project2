# LabSentinel: Logging, Monitoring, and Controlling an Equipment Station

**Course:** BCA182 Embedded Systems Programming  
**Project:** Project 2 — RT-Spark (Spark-1) STM32F407ZGT6  
**Status:** Software path implemented and verified on the physical RT-Spark Spark-1 HW V1.1 board (controlled sensor/optional-module trials 2026-12-17; final-build upload, command/authorization, recovery, 30-minute soak, MQTT/InfluxDB/Grafana/UI rerun 2026-12-18 local / 2026-12-17 UTC), with optional ST7789 LCD, buzzer, ES8388/I2S3 audio meter, internal LSE RTC, calibrated AP3216C lux and W25Q64 SPI-flash boot log integrated; microSD card read remains pending a card, and extra fitted inputs/interfaces are documented exclusions in `docs/HARDWARE_INVENTORY.md`.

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
| AP3216C | Light/proximity | Soft I2C2: SCL PF1, SDA PF0, address `0x1E` | Verified raw counts/proximity; lux calibrated 2026-12-17 (phone 180 lx at raw 390 counts → 6/13 lx/count; live raw 408 → 188.30 lx) |
| ICM20608 | Accel/gyro, motion event | Soft I2C2: SCL PF1, SDA PF0, address `0x68`, WHO_AM_I `0xAF` | Verified; tilt -23.2 deg asserted event, level cleared it |
| RW007 Wi-Fi | MQTT transport | SPI2: SCK PB13, MISO PC2, MOSI PC3, CS PF10, RST PG15, INT PG11 | Verified join/DHCP/MAC; MQTT over TCP |
| User button | Local indicator toggle | PC0, active-low, pull-up, 30 ms debounce | Verified (two user presses toggled ON/OFF) |
| User LED | Local/remote indicator | PF11, GPIOF, common-anode active low, open-drain, default OFF | Verified (blue LED ON/OFF) |
| 19-LED matrix | Local status display | PF2 enable (active low), PA7 data (SK6805 chain) | Verified; colours idle green / ON blue / motion amber / offline red |
| ST7789 240x240 LCD | Optional local dashboard | FSMC bank 3: PD14/PD15/PD0/PD1/PE7–PE10 data, PD4/PD5/PG10/PD13 control, PD3 reset, PF9 backlight | Verified: boot `display: ST7789 240x240 ready`; user confirmed temp/humid/light/prox/motion/out/network/mic dashboard readable |
| Buzzer | Optional local feedback | PB0 active-high, non-blocking beep with deadline polling | Verified: boot self-test, motion edge, serial `BEEP`; microphone captured RMS 2,549/2,567 vs 22–63 baseline |
| Audio codec | Optional microphone capture/meter | ES8388 I2C2 `0x10`; I2S3 PC7/PA15/PB3/PB5/PB4; DMA1 Streams 0/5 | Verified capture: 16 kHz PCM16, 15,701 µs half period, `errors=0`; LCD/serial RMS/peak/frequency; no cloud upload |
| Internal RTC | Optional wall-clock timestamps | LSE 32.768 kHz crystal; PC14/PC15; UTC set via USART1 `TIME <epoch>` | Verified: set/read and preserved across MCU reset; UTC clock shown on LCD |
| SPI Flash | Optional persistent boot log | Detected W25Q64 8 MB, JEDEC `EF4017`, SPI2 PB13/PC2/PC3, CS PB12 (RW007 CS PF10 off during probe) | Verified: boot log append across resets, previous boot ID match; last 4 KiB sector |
| microSD/TF | Optional storage | SDIO 4-bit PC8–PC12, PD2; card detect PF3 | Pending card: detect=absent, init timeout `err=0x00000004`; read-only block 0 probe implemented |
| Extra user buttons | Optional local inputs | PC1 (KEY1), PC4 (KEY2), PC5 (WK_UP), active-low pull-up per manual V1.1/BSP | Documented exclusion; not configured by this build (PC0/KEY0 used) |
| Onboard RGB red LED | Second LED channel | PF12 common-anode active-low | Documented exclusion; not driven (blue PF11 indicator used) |
| IR receiver / transmitter | Optional remote I/O | IR_RECV PF8 (TIM3_CH4); IR_TRANSMEET PB1, 38 kHz NEC | Documented exclusion; not driven |
| CAN interface | Optional fieldbus | CAN1: CAN_RX PB8, CAN_TX PB9 | Documented exclusion; no second CAN node/test |
| RS485 interface | Optional fieldbus | USART6: TX PG14, RX PG9, DE/RTS PG8 (BSP pin 104) | Documented exclusion; not driven |
| USB OTG FS | Optional USB device port | PA11 (DM), PA12 (DP) | Documented exclusion; ST-Link VCP remains upload/console path |
| PMOD headers | Optional expansion | PMOD_CONN1/2 GPIO/SPI/I2C/UART nets per schematic V1.0 | Documented exclusion; no external module fitted |
| CN3 external mic jack | Optional external audio | PJ-320A 3.5 mm jack on ES8388 path | Documented exclusion; onboard ES8388/M1 path verified |

## 4. FreeRTOS design

| Task | Priority | Period / trigger | Responsibility |
|---|---:|---|---|
| Motion | 5 | 20 ms (`vTaskDelayUntil`) | Read ICM20608, derive g/dps/pitch/roll, learn level baseline when still, drive motion detector (15 deg / 0.20 g, 200 ms assert / 500 ms clear); PB0 beep on motion rising edge |
| Control | 4 | 20 ms queue wait | Validate commands, drive PF11, debounce PC0 press-edge, publish actual state to ack queue; poll buzzer deadline |
| Environment | 3 | 2 s (`vTaskDelayUntil`) | Read AHT10/AHT21 and AP3216C, attach sequence and uptime, overwrite latest environment sample |
| Audio | 3 | 5 ms poll | ES8388/I2S3 DMA capture; process 15.7 ms PCM half-buffers into RMS/peak/frequency for LCD/serial |
| Communications | 2 | 10 ms polling | RW007/lwIP/MQTT service, 5 s telemetry, 30 s status, ack, subscribe/command callback, reconnect |
| Display | 1 | 250 ms (`vTaskDelayUntil`) | Drive the 19-LED matrix status colour and the ST7789 station dashboard (UTC clock, sensors, motion, output/network, mic) |
| Health | 1 | 1 s (print every 10 s with console) | Service USART1 RX commands, record heap/task stack marks, print live diagnostics including RTC, audio heartbeats and beep count |

Synchronization:

- `control_queue` (depth 8) carries parsed remote commands from the MQTT callback to the control task.
- `ack_queue` (depth 8) carries accepted/rejected command results from the control task to the communications task.
- `latest_environment` and `latest_motion` are depth-1 overwrite queues, so telemetry always reads the newest sample without blocking sensor acquisition.
- Task stacks are 384 words (motion, environment, control, audio), 2048 words (communications), 640 words (health) and 640 words (display); creation is checked with `configASSERT`. The 2048-word network stack is required by the RW007 `wait_resp`/`fetch_packet` 1608-byte frame buffers; health's float `printf` required the larger health stack, and the display stack covers FSMC init and rendering. Measured stack high-water at 10 s in the optional build was 259/267/323/208/217/408 words (motion/environment/control/communications/audio/display), heap minimum 10,664 B.
- The HAL tick runs from TIM6 because FreeRTOS owns SysTick (verified on the board).
- A FreeRTOS mutex serializes access to the shared soft-I2C buses.
- At boot before the scheduler, internal RTC (LSE), W25Q64 SPI flash boot-log append, TF-card detect/probe, and PB0 self-test run; the ST7789 and ES8388/I2S3 pipeline initialize in tasks.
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
{"device_id":"rt-spark-01","boot_id":"rt-spark-01-1a2b3c4d","seq":42,"uptime_ms":210000,"temperature_c":24.80,"humidity_pct":51.20,"light_raw":390,"light_lux":180.00,"proximity_raw":7,"accel_x_g":0.012,"accel_y_g":-0.004,"accel_z_g":0.998,"gyro_x_dps":0.15,"gyro_y_dps":-0.08,"gyro_z_dps":0.03,"pitch_deg":-0.69,"roll_deg":-0.23,"motion_event":false,"actual_output":"OFF"}
```

`boot_id` is regenerated from the STM32 RNG on each boot. `light_lux` is published when `LABSENTINEL_LUX_VERIFIED` is defined using the calibrated zero-origin 6/13 lx/count scale (phone reference 180 lx at raw 390 counts); with the flag disabled telemetry sends `light_lux:null`. `light_raw` is the unrounded ALS count and a failed read sends both fields as `null`.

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
| Light in lux (calibrated phone reference) | AP3216C | 2 s | `light_lux` |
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

All software checks and hardware tests below were run or captured on the **RT-Spark Spark-1 HW V1.1** board. Controlled sensor changes, AP3216C lux reference calibration, human LED/LCD confirmation and optional-module trials were captured on 2026-12-17 on the same board and firmware logic. The final build was re-uploaded and re-verified on **2026-12-18 local / 2026-12-17 UTC** on the verification laptop (ignored local `secrets.h` broker host `192.168.1.7`): upload, boot diagnostics, live MQTT/InfluxDB/Grafana/UI, 10 command trials, duplicate/invalid/unauthorized handling, broker-outage recovery and a clean 30-minute soak. Full per-test details and evidence links are in `docs/VERIFICATION.md`.

| Check | Command / condition | Result (2026-12-17 controlled trials; 2026-12-18 final rerun) |
|---|---|---|
| Firmware compile | `pio run -e rt_spark_f407zg_compile_only` | Pass (final 2026-12-18); RAM 66,240 / 131,072 B, flash 129,656 / 1,048,576 B (`evidence/2026-12-18_firmware-build.txt`) |
| Fresh build without local secrets | rename `secrets.h`, run `pio run` | Pass (2026-12-18) via `secrets.example.h` fallback; RAM 66,036 B, flash 127,528 B; local secrets restored (`evidence/2026-12-18_firmware-build-no-secrets.txt`) |
| Firmware upload and final boot | `pio run -e rt_spark_f407zg_compile_only -t upload`; COM7 boot capture | OpenOCD program/verify OK, reset; boot_id `rt-spark-01-82f5f643`; RTC LSE, W25Q64 8MB `EF4017`, TF absent/`err=0x00000004`, PB0 self-test, sensors `1/1/1`, ES8388 configured, 16 kHz PCM16 capture, ST7789 ready, Wi-Fi DHCP `192.168.1.6`, `[MQTT] connected` (`evidence/2026-12-18_firmware-upload.txt`, `evidence/2026-12-18_final-boot-diagnostics.txt`) |
| Host logic checks | `CC="zig cc" sh tools/run_host_tests.sh` | Pass (2026-12-18): `Host logic checks passed.` (`evidence/2026-12-18_host-tests.txt`) |
| Firmware payload contract | `tools/check_payload_schema.py --cc "zig cc"` | Pass (2026-12-18): `Firmware payload schema checks passed.` (`evidence/2026-12-18_payload-schema.txt`) |
| Gateway schema, bridge and API tests | `pytest -q` in `services/gateway` with clean environment | 28 passed, 1 deprecation warning (2026-12-18; `evidence/2026-12-18_gateway-tests.txt`) |
| Simulator contract | `python tools/simulate_device.py --dry-run --scenario motion` | Pass (2026-12-18); software-only, not hardware evidence (`evidence/2026-12-18_simulator-dry-run.txt`) |
| Frontend builds | `npm run build` and `npm run build:actual` in `frontend` | Pass (2026-12-18; `evidence/2026-12-18_frontend-build.txt`) |
| Float/console symbols | `arm-none-eabi-nm firmware.elf` | `_printf_float` (`08012710 W`) and `_write` (`0800e240 T`) linked (`evidence/2026-12-18_firmware-symbols.txt`) |
| Board identity, clock and complete inventory | Photos, SWD reads, ST-Link upload, boot I2C scan, official manual/schematic cross-check | Spark-1 HW V1.1; DEV_ID `0x413`, 1 MiB flash; HSE 8 MHz PLL -> 168 MHz; ST-Link upload/verify OK; I2C `0x10/0x1E/0x68` and `0x38`; boot scan `aht10=1/1 ap3216c=1/1 icm20608=1/1`; full fitted inventory including documented exclusions (PC1/PC4/PC5, PF12 red LED, IR, CAN, RS485, USB OTG FS, PMOD, CN3) in `docs/HARDWARE_INVENTORY.md`; attribution `docs/ATTRIBUTION.md` (`evidence/2026-12-17_board_front.png`, `evidence/2026-12-17_board_back.png`, `evidence/2026-12-17_board-identity.txt`, `evidence/2026-12-18_final-boot-diagnostics.txt`) |
| AHT10/AHT21 controlled change | 2026-12-17 breathing trial; final rerun live | RH 62.1–62.8 % → 65.3/65.4/66.1 % peak, T 27.2 → 27.3 °C, then decayed; relative change only, no reference chamber; final live readings 30.8 °C / 77.2 % (`evidence/2026-12-17_hardware-trial.txt/.jsonl`, `evidence/2026-12-18_operator-ui_actual-live.png`) |
| AP3216C light/proximity | 2026-12-17 cover/uncover trial; final rerun live | light_raw 12–15 → 0 → 30; proximity_raw 0–6 → 386/82/1023 → 0; `light_lux` withheld during that early trial and later calibrated; final dark bench reading `light_raw:0`, `light_lux:0.0`, proximity 0–15 (`evidence/2026-12-17_hardware-trial.*`, `evidence/2026-12-18_mqtt-live.txt`) |
| AP3216C lux calibration | Phone Lux Meter reference beside board sensor | 180 lx at raw 390 counts → 6/13 lx/count (datasheet 0.35 would give 136.5 lx); `LABSENTINEL_LUX_VERIFIED` enabled; live boot after flash raw 408 → `lux=188.30` matching formula; final run publishes `light_lux` field with 0.00 at raw 0 (`evidence/2026-12-17_lux-calibration.txt`, `evidence/2026-12-18_gateway-influx.txt`) |
| ICM20608 motion | 2026-12-17 stationary/tilt/level trial; final rerun live | pitch ~0/roll ~-1.9°, event false; tilt pitch -23.2°/roll 8.3°, event true; level -3.91/-3.61°, event false; detector 15°/0.20 g, 200 ms assert/500 ms clear; final live Still / motion_event false (`evidence/2026-12-17_hardware-trial.*`, `evidence/2026-12-18_soak-30min.json`) |
| Button + indicator + matrix | 2026-12-17 Key0 presses and visual confirmation; final command/UI ack | OFF → ON → OFF; blue PF11 LED ON/OFF; matrix green idle / blue ON / amber motion / red offline; human-confirmed 2026-12-17; final ack ON in UI and OFF restoration verified (`evidence/2026-12-17_hardware-trial.txt`, `evidence/2026-12-17_network-recovery.txt`, `evidence/2026-12-18_operator-ui_actual-ack.png`) |
| MQTT to InfluxDB/Grafana | Final build with authenticated Mosquitto 2.0.15 + gateway + InfluxDB 2.7.12 + Grafana 13.3.0 | Gateway `/healthz` 200, `/api/summary` live (`mqtt_connected:true`, `stale:false`, `actual_output:OFF`), `/api/history?window=1h` 251 points; Influx Flux counts 498 samples for telemetry fields including `light_lux`, 86 status-state samples, 583 `actual_output`; Grafana auto-discovered `rt-spark-01` and rendered live panels (`evidence/2026-12-18_gateway-influx.txt`, `evidence/2026-12-18_grafana-dashboard.png`, `evidence/2026-12-18_grafana-dashboard-lower.png`) |
| Valid commands | 10 MQTT ON/OFF trials + operator UI actual mode | 10/10 accepted with matching actual_state; UI showed `ACTUAL STATE ON` + `Device acknowledged on · actual state verified.`; OFF restored and verified (`evidence/2026-12-18_command-trials.*`, `evidence/2026-12-18_operator-ui_actual-ack.png`) |
| Duplicate/invalid/unauthorized commands | Re-sent `final2-10` requesting ON while OFF; two malformed payloads; unauthenticated MQTT; device-role ACL publish; gateway wrong password | Duplicate acked `accepted:true, actual_state:OFF` without toggling (0.0897 s); fresh `final2-11`/`final2-12` worked; invalid payloads produced no ack, serial `reject` 0→2, faults=0, out=OFF; unauthenticated CONNECT refused rc 5; device ACL publish to command topic produced no ack; HTTP wrong password 401 (`evidence/2026-12-18_command-trials.*`) |
| Network recovery | Broker stopped 22.46 s, board/Wi-Fi powered, local BEEP during outage, broker restarted | Health continued (faults=0, reject=2 unchanged); `[buzzer] beep` during outage, beep count 3→4; broker restart reconnected without reflash/reset; same boot_id `rt-spark-01-82f5f643`, seq 60→62 (lost seq 61), telemetry resumed in 4.68 s; PC0 offline toggle verified 2026-12-17 (`evidence/2026-12-18_network-recovery.*`, `evidence/2026-12-17_network-recovery.*`) |
| Ten command-response trials | 10 alternating ON/OFF commands | 10/10 accepted; min 0.074 s, median 0.0814 s, max 0.1245 s (targets median <1 s, max <2 s; `evidence/2026-12-18_command-trials.txt/.json`) |
| Thirty-minute continuity | Continuous MQTT telemetry + serial health soak (final build) | Wall 1841.31 s (30 min 41 s), uptime span 1836.91 s; expected 368 telemetry, received 368/368; seq 104–471, 0 gaps/duplicates, 1 boot_id, 62 online statuses, 184 health lines, faults=0, reject=2 unchanged from earlier invalid trial, heap 10,664 B, no resets/timeouts; gateway counters gaps=0, boot_changes=0, rejected=0 (`evidence/2026-12-18_soak-30min.txt/.json/.jsonl`, `evidence/2026-12-18_gateway-influx.txt`) |
| Operator UI live | WebKit actual mode against local gateway | Gateway connected / all systems reporting / live values 30.8 °C, 77.2 %, 0 lux, proximity 5, Still, tilt 0.0/-3.3, ACTUAL STATE OFF; Turn on → `Device acknowledged on · actual state verified.` with ACTUAL STATE ON; Turn off restored OFF (`evidence/2026-12-18_operator-ui_actual-live.png`, `evidence/2026-12-18_operator-ui_actual-ack.png`); earlier demo/offline/responsive/reduced-motion checks remain in `evidence/2026-12-10_*` |
| Deliverable screenshots and close-up media | PlatformIO build/upload, firmware diagnostics, live MQTT/Database output; close-up LCD/LED-matrix photos and video | Build/upload, COM7 health, live MQTT ON/OFF acks and InfluxDB record screenshots captured as PNG terminal windows; close-up quiet/motion LCD-matrix photos and supplementary MP4 demo copied unchanged; board/UI/Grafana photos/screenshots present; screenshot run live light raw 67–70 -> 30.9–32.3 lux; gateway gaps/rejected=0 (`evidence/2026-12-18_screenshot_platformio-build.png`, `..._platformio-upload.png`, `..._firmware-diagnostics.png`, `..._mqtt-telemetry-commands.png`, `..._influxdb-records.png`, `evidence/2026-12-18_board-closeup_lcd-matrix-quiet.png`, `...-motion.png`, `...-demo.mp4`) |
| CI workflow | GitHub Actions on push of commit `42daec4` | Pass, run `50094708169` on 2026-12-17: all six jobs (firmware, host-tests, payload-contract, dashboard, gateway, frontend) passed (<https://github.com/Joal0816/labsentinel-bca182-project2/actions/runs/50094708169>); earlier runs `50058067329` for `6da5279` and `50047878169` for `1500437` also passed; final docs/evidence commit CI reported on push |
| Optional LCD, buzzer, audio | ST7789 boot/dashboard, `BEEP` command, ES8388/I2S3 meter | Final boot `display: ST7789 240x240 ready`, `es8388: configured=1`, `audio: 16 kHz PCM16 capture started`; final console check `[buzzer] beep`; 2026-12-17 controlled trial BEEP x4 → audio RMS 2,549/2,567 vs 22–63 baseline; user confirmed LCD values/layout 2026-12-17 (`evidence/2026-12-18_final-boot-diagnostics.txt`, `evidence/2026-12-18_console-rtc-buzzer.txt`, `evidence/2026-12-17_optional-modules-trial.txt`) |
| Optional RTC | LSE set/query/persist | Final boot `rtc: LSE ready`; `TIME <epoch>` set host UTC `2026-12-17T16:27:07Z`, `TIME?` valid; earlier reset persistence verified 2026-12-17 (`evidence/2026-12-18_console-rtc-buzzer.txt`, `evidence/2026-12-17_optional-modules-trial.txt`) |
| Optional SPI flash | W25Q64 boot log | Final boot `W25Q64 8MB JEDEC=EF4017`, `boot#20 slot=19 previous=rt-spark-01-8ba93f39`; boot#8→boot#9 append with previous boot ID match verified 2026-12-17; last 4 KiB sector (`evidence/2026-12-18_final-boot-diagnostics.txt`, `evidence/2026-12-17_optional-modules-trial.txt`) |
| Optional microSD/TF | Card detect/probe/read | No card available on 2026-12-17 or 2026-12-18: `TF card detect=absent`, `TF card init failed (err=0x00000004)`; read-only block 0 probe implemented; pending physical card (`evidence/2026-12-18_final-boot-diagnostics.txt`) |

### Still pending / limits

- **Optional microSD/TF:** no card was available on 2026-12-17 or 2026-12-18 (`TF card detect=absent`, init timeout `err=0x00000004`), so card read remains pending a physical card; the read-only block 0 probe is implemented.
- **Extra fitted inputs/interfaces:** PC1/PC4/PC5 buttons, PF12 red LED, IR receiver/transmitter, CAN, RS485, USB OTG FS, PMOD headers and CN3 external mic jack are inventoried as documented exclusions with official Spark-1 manual/schematic mappings, not claimed as exercised.
- **AP3216C reference limitation:** lux is calibrated from a single consumer phone Lux Meter pair (180 lx at raw 390 counts; zero-origin 6/13 lx/count); phone spectral response and sensor placement are not lab-grade, documented in `evidence/2026-12-17_lux-calibration.txt`. The final rerun was in dark ambient (`light_raw:0`, `light_lux:0.0`) while `light_lux` still flowed to MQTT/InfluxDB.
- **Controlled-trial scope:** AHT10 breathing, AP3216C cover/uncover, ICM20608 tilt, human LED/matrix/LCD confirmation and optional-module audio response were captured on 2026-12-17 on the same board and firmware logic. The 2026-12-18 final-build rerun verified upload/boot, live readings, MQTT/InfluxDB/Grafana/UI, commands/authorization, broker-outage recovery and the clean 30-minute soak (which now includes the optional-module firmware).
- **Bench environment:** Docker was unavailable on the verification workstation/laptop; portable Mosquitto 2.0.15, InfluxDB 2.7.12 and Grafana 13.3.0 copies were run with the repository configuration. The final rerun used the laptop LAN address `192.168.1.7` as the ignored firmware broker host and a local TCP relay on 1883 forwarding to loopback Mosquitto on 1884 because the Windows firewall rule could not be elevated. This is recorded in `docs/VERIFICATION.md` and `evidence/README.md`.

## 9. Limitations and exclusions

- The fitted RT-Spark Spark-1 HW V1.1 board was verified on 2026-12-17 (SWD ID/clock, pin map, upload, sensors, Wi-Fi/MQTT, outputs and reliability). The PlatformIO board/environment identifiers keep their historical `rtspark_f407zg_unverified` / `rt_spark_f407zg_compile_only` names for script compatibility; the inventory records the verified HW V1.1 mapping.
- The ST7789 colour LCD, PB0 buzzer, ES8388/I2S3 audio meter, internal LSE RTC, calibrated AP3216C lux and W25Q64 boot-log storage are driven and verified as above. The 19-LED matrix is driven with status colours (no scrolling text/graphics). The fitted PC1/PC4/PC5 buttons, PF12 red LED, IR receiver/transmitter, CAN, RS485, USB OTG FS, PMOD headers and CN3 external mic jack are inventoried as documented exclusions in `docs/HARDWARE_INVENTORY.md`; they are not claimed as exercised. The microSD/TF read probe is present but no card was available.
- The complete fitted hardware inventory was cross-checked against the official `RT-Thread-Studio/sdk-bsp-stm32f407-spark` User Manual V1.1.0 and schematic V1.0. Dependencies, reference docs, tools and reused Project 1 course assets are acknowledged in `docs/ATTRIBUTION.md`.
- The public dashboard is demo-only. Actual mode is local and requires the gateway, broker, InfluxDB, Grafana, and the physical board. Docker was not installed on the verification workstation/laptop, so portable Mosquitto 2.0.15, InfluxDB 2.7.12 and Grafana 13.3.0 were run with the repository configuration; the Compose files remain the standard reproduction path. The 2026-12-18 final rerun used the verification laptop's LAN address `192.168.1.7` as `MQTT_BROKER_HOST` (ignored local secret) and a local TCP relay on 1883 forwarding to loopback Mosquitto on 1884 because the Windows firewall rule could not be elevated.
- Serial diagnostics require `LABSENTINEL_CONSOLE_UART 1` (verified USART1 PA9/PA10 via the ST-Link VCP, 115200 8N1); with `0`, newlib discards `printf` output. Health output is every 10 s and prints floats (`-u _printf_float` linked); USART1 RX accepts `TIME <epoch>`, `TIME?`, and `BEEP`. The RTC is host-set UTC and preserves time across MCU reset while backup power remains; gateway receipt time remains the authoritative telemetry timestamp.
- AP3216C `light_lux` uses the calibrated 6/13 lx/count scale from the single phone reference; `light_raw` and `proximity_raw` are reported and were exercised with cover/uncover trials. The AHT10/AHT21 trial used breathing as a relative reference, not a calibrated chamber.
- Evidence media notes: the supplied close-up LCD/LED-matrix photos and supplementary demo video show `MQTT NO` because the local bench stack was stopped during that capture; live MQTT-connected evidence is separate. The terminal screenshots were captured in real PowerShell windows after one additional final-source upload (boot_id `rt-spark-01-b9ababee`); the 30-minute soak evidence remains boot_id `rt-spark-01-82f5f643` on the same firmware source. The video is supplementary; the PDF requires photographs and screenshots, not a video.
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
python tools/board_console.py time                  # set RTC from host UTC (COM7)
python tools/board_console.py query                 # read RTC
python tools/board_console.py beep                  # PB0 test beep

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

The live board was flashed over SWD after the revision, clock, pin map, upload and recovery path were recorded in `docs/HARDWARE_INVENTORY.md`; the 2026-12-17 evidence covers controlled sensor changes, human LED/LCD confirmation and optional-module trials, and the 2026-12-18 local (2026-12-17 UTC) evidence covers the final-build rerun and 30-minute soak.

## 11. Dependencies and attribution

External libraries, reference hardware documentation, verification tools and reused Project 1 course assets are listed with sources and licenses in `docs/ATTRIBUTION.md`. In summary: STM32Cube HAL/LL and CMSIS, FreeRTOS, lwIP, PlatformIO/GCC/OpenOCD, Spark-1 official manual/schematic/BSP pin references, the author's Project 1 RW007/ES8388/display/LED-matrix work and Fredoka LCD raster font (OFL 1.1), FastAPI/Uvicorn/paho-mqtt/influxdb-client/Pydantic (gateway), React/Vite/TypeScript and Fira Sans (OFL 1.1) for the dashboard, and locally run Mosquitto/InfluxDB/Grafana services.
