# Project 2 Evidence Checklist

This directory is for observed evidence only. Do not add fabricated screenshots, manually entered sensor values, or unlabeled demo data.

## Software evidence (reproducible now)

| Evidence | How to reproduce | File |
|---|---|---|
| Firmware compile | `pio run -e rt_spark_f407zg_compile_only` | `2026-12-18_firmware-build.txt` (history `firmware-build.txt`) |
| Fresh build without local secrets | temporarily rename `firmware/include/secrets.h`, run `pio run`, restore | `2026-12-18_firmware-build-no-secrets.txt` (history `firmware-build-no-secrets.txt`) |
| Firmware upload | `pio run -e rt_spark_f407zg_compile_only -t upload` over ST-Link SWD | `2026-12-18_firmware-upload.txt` |
| Host logic tests | `CC="zig cc" sh tools/run_host_tests.sh` | `2026-12-18_host-tests.txt` |
| Firmware payload contract | `services/gateway/.venv/Scripts/python.exe tools/check_payload_schema.py --cc "zig cc"` | `2026-12-18_payload-schema.txt` |
| Gateway schema, bridge, and API tests | `cd services/gateway && env -u ... .venv/Scripts/python.exe -m pytest -q` (clean environment; test file sets its own defaults) | `2026-12-18_gateway-tests.txt` |
| Device simulator contract | `python tools/simulate_device.py --dry-run --scenario motion` | `2026-12-18_simulator-dry-run.txt` (software-only, not hardware evidence) |
| Frontend builds | `cd frontend && npm run build && npm run build:actual` | `2026-12-18_frontend-build.txt` |
| Float printf / console link | `arm-none-eabi-nm firmware.elf \| grep -E ' _printf_float$\| _write$'` | `2026-12-18_firmware-symbols.txt` |
| Operator UI demo/offline/responsive history | browser checks at 1365 px and 390 px | `2026-12-10_operator-ui_*.png`, `2026-12-09_operator-ui_*.png` |

## Final-build hardware rerun — 2026-12-18 local / 2026-12-17 UTC

Physical RT-Spark Spark-1 HW V1.1 board, ST-Link VCP COM7, final firmware from current `main` with ignored local `secrets.h` (broker host set to the verification laptop `192.168.1.7`). Portable Mosquitto 2.0.15 (repository ACL/password), InfluxDB 2.7.12, Grafana 13.3.0 (repository provisioning/dashboard), gateway and actual-mode frontend were run on the laptop. A local TCP relay on port 1883 forwarded the board's LAN connection to loopback Mosquitto on 1884 because the Windows firewall rule could not be elevated.

| Required evidence | Captured file(s) |
|---|---|
| 1. Board photographs, both sides, revision and fitted modules | `2026-12-17_board_front.png`, `2026-12-17_board_back.png`; SWD/clock/pin record `2026-12-17_board-identity.txt`; complete inventory with exclusions in `docs/HARDWARE_INVENTORY.md` |
| 2. Upload and final boot diagnostics (sensor init, task health, optional modules) | `2026-12-18_firmware-upload.txt` (OpenOCD program/verify OK), `2026-12-18_final-boot-diagnostics.txt` (boot_id `rt-spark-01-82f5f643`; RTC LSE, W25Q64 8 MB, TF absent, ST7789 ready, ES8388 configured, 16 kHz audio capture, sensors `1/1/1`, Wi-Fi DHCP `192.168.1.6`, `[MQTT] connected`) |
| 3. AHT10/AHT21 controlled temperature/humidity change | `2026-12-17_hardware-trial.txt` / `.jsonl` (breathing: RH 62.1 -> 66.1 %, T 27.1–27.3 °C); final rerun live readings 30.8 °C / 77.2 % in UI evidence |
| 4. AP3216C light and proximity change | `2026-12-17_hardware-trial.txt` / `.jsonl` (cover/uncover: light_raw 15 -> 0 -> 30, proximity_raw 0 -> 386/1023 -> 0; `light_lux` was withheld during that early trial and calibrated separately) |
| 5. ICM20608 stationary baseline and controlled movement event | `2026-12-17_hardware-trial.txt` / `.jsonl` (tilt pitch -23.2 deg -> motion_event true; level -> false); final rerun live Still / tilt 0.0 / -3.3 in UI evidence |
| 6. PF11 LED and PC0 button | `2026-12-17_hardware-trial.txt` / `.jsonl` (two Key0 presses -> ON then OFF; user confirmed blue LED); 19-LED matrix colours user-confirmed (idle green, ON blue, motion amber, offline red); final rerun ON/OFF acknowledged through gateway/UI and actual state OFF restored |
| 7. MQTT telemetry, status, command, acknowledgement captures | `2026-12-18_mqtt-live.txt`, `2026-12-18_command-trials.json` / `.txt`, `2026-12-18_soak-30min.jsonl` |
| 8. InfluxDB records and Grafana dashboard with real timestamps | `2026-12-18_gateway-influx.txt`, `2026-12-18_grafana-dashboard.png`, `2026-12-18_grafana-dashboard-lower.png` |
| 9. Ten command-response trials summary | `2026-12-18_command-trials.json` / `.txt` (10/10 accepted; min 0.074 s, median 0.0814 s, max 0.1245 s) |
| 10. Thirty-minute run continuity | `2026-12-18_soak-30min.txt` / `.json`, raw `2026-12-18_soak-30min.jsonl` |
| 11. Network recovery | `2026-12-18_network-recovery.txt` / `.json` / `.jsonl` (22.46 s outage, same boot_id, seq 60 -> 62, lost seq 61, faults=0, BEEP during outage, reconnect in 4.68 s, no reflash/reset) |
| 12. Optional hardware: LCD, buzzer, audio, RTC, SPI flash | `2026-12-18_final-boot-diagnostics.txt` and `2026-12-18_console-rtc-buzzer.txt` (ST7789 ready, ES8388/I2S3 15,701 µs halves, W25Q64 `EF4017`, RTC query/set/query and `BEEP`); controlled/human module trial `2026-12-17_optional-modules-trial.txt` and user LCD confirmation on 2026-12-17 |
| 13. Optional microSD/TF | Pending: no card available on 2026-12-17 or 2026-12-18; boot reports `TF card detect=absent` and init timeout `err=0x00000004`; read-only block 0 probe implemented |
| 14. AP3216C lux calibration | `2026-12-17_lux-calibration.txt` (phone Lux Meter 180 lx at raw 390 counts; 6/13 lx/count; live raw 408 -> 188.30 lx; `LABSENTINEL_LUX_VERIFIED` enabled). Final rerun ambient was dark (`light_raw:0`, `light_lux:0.0`); the field is present in MQTT/Influx and calibrated scale is unchanged |
| 15. Command validation and authorization | `2026-12-18_command-trials.json` / `.txt`: duplicate `final2-10` re-sent ON while OFF acked `actual_state:OFF` without toggle (0.0897 s); two malformed payloads produced no ack, serial `reject` 0 -> 2, `out=OFF`; unauthenticated MQTT refused rc 5; device-role ACL publish to command topic produced no ack; wrong operator password HTTP 401 |
| 16. Operator UI live and actual acknowledgment | `2026-12-18_operator-ui_actual-live.png` (All systems reporting; 30.8 °C, 77.2 %, lux 0, proximity 5, Still, tilt 0.0 / -3.3, ACTUAL STATE OFF); `2026-12-18_operator-ui_actual-ack.png` (ACTUAL STATE ON + `Device acknowledged on · actual state verified.`); OFF restoration verified in browser text |

## Earlier controlled hardware evidence — 2026-12-17

| Required evidence | Captured file(s) |
|---|---|
| Board photographs and identity | `2026-12-17_board_front.png`, `2026-12-17_board_back.png`, `2026-12-17_board-identity.txt` |
| AHT10/AHT21, AP3216C and ICM20608 controlled trials | `2026-12-17_hardware-trial.txt`, `.jsonl` |
| 2026-12-17 command / duplicate / invalid / soak / network trials | `2026-12-17_command-trials.*`, `2026-12-17_network-recovery.*`, `2026-12-17_soak-30min.*` (historical core-build evidence) |
| 2026-12-17 gateway/Influx/Grafana/UI | `2026-12-17_gateway-influx.txt`, `2026-12-17_grafana-dashboard*.png`, `2026-12-17_operator-ui_actual-live.png`, `2026-12-17_operator-ui_actual-ack.png`, `2026-12-17_mqtt-live.txt` |
| Optional LCD/buzzer/audio/RTC/SPI flash controlled trial and lux calibration | `2026-12-17_optional-modules-trial.txt`, `2026-12-17_lux-calibration.txt` |

## Notes

- All measured values came from the physical board; `tools/simulate_device.py` output is labeled software simulation and is never counted as hardware evidence.
- The final-build rerun used the exact current firmware source with only ignored local `secrets.h` updated for the laptop broker address. The earlier controlled sensor changes and human LCD/LED confirmation were captured on the same board and same firmware logic on 2026-12-17; final-build evidence covers upload/boot, live MQTT/InfluxDB/Grafana/UI, command/authorization, network recovery and the 30-minute soak.
- The fitted SPI flash reports JEDEC `EF4017` (W25Q64, 8 MB); the microSD/TF socket has no card available, so card read remains pending a physical card and is recorded as a limitation.
- Optional fitted inputs/interfaces not used by this build (PC1/PC4/PC5, PF12 red LED, IR receiver/transmitter, CAN, RS485, USB OTG FS, PMOD headers, CN3 external mic jack) are inventoried in `docs/HARDWARE_INVENTORY.md` as documented exclusions.
- Do not commit credentials, generated database volumes, or the ignored `.env`, `firmware/include/secrets.h`, `services/mosquitto/passwd`, or bench temporary files.

## Naming

Use `YYYY-MM-DD_<test>_<result>.<ext>` and record the board revision, firmware build, broker/network, and test conditions in accompanying notes. Local evidence date 2026-12-18 corresponds to UTC 2026-12-17 evening (~16:20–17:10 UTC) in the serial/MQTT/Influx timestamps.
