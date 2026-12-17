# Project 2 Evidence Checklist

This directory is for observed evidence only. Do not add fabricated screenshots, manually entered sensor values, or unlabeled demo data.

## Software evidence (reproducible now)

| Evidence | How to reproduce | File |
|---|---|---|
| Firmware compile | `pio run -e rt_spark_f407zg_compile_only` | `firmware-build.txt` |
| Fresh build without local secrets | temporarily rename `firmware/include/secrets.h`, run `pio run`, restore | `firmware-build-no-secrets.txt` |
| Host logic tests | `CC="zig cc" sh tools/run_host_tests.sh` | `host-tests.txt` |
| Firmware payload contract | `python tools/check_payload_schema.py --cc "zig cc"` | `payload-schema.txt` |
| Gateway schema, bridge, and API tests | `cd services/gateway && python -m pytest -q` | `gateway-tests.txt` |
| Device simulator contract | `python tools/simulate_device.py --dry-run --scenario motion` | `simulator-dry-run.txt` |
| Frontend builds | `cd frontend && npm ci && npm run build` / `npm run build:actual` | `frontend-build.txt`, `frontend-build-actual.txt` |
| Float printf / console link | `arm-none-eabi-nm firmware.elf \| grep -E ' _printf_float$\| _write$'` | `firmware-symbols.txt` |
| Operator UI demo and actual offline | browser checks at 1365 px and 390 px | `2026-12-10_operator-ui_*.png` (history) |

## Hardware evidence captured 2026-12-17 (RT-Spark Spark-1 HW V1.1)

| Required evidence | Captured file(s) |
|---|---|
| 1. Board photographs, both sides, revision and fitted modules | `2026-12-17_board_front.png`, `2026-12-17_board_back.png`; SWD/clock/pin record `2026-12-17_board-identity.txt` |
| 2. Serial diagnostics, sensor init and task health | `2026-12-17_board-identity.txt` (boot scan), `2026-12-17_hardware-trial.jsonl` and `2026-12-17_soak-30min.jsonl` (health heartbeat lines every 10 s, stack/heap/faults) |
| 3. AHT10/AHT21 temperature/humidity change | `2026-12-17_hardware-trial.txt` / `.jsonl` (breathing: RH 62.1 -> 66.1 %, T 27.1-27.3 C) |
| 4. AP3216C light and proximity change | `2026-12-17_hardware-trial.txt` / `.jsonl` (cover/uncover: light_raw 15 -> 0 -> 30, proximity_raw 0 -> 386/1023 -> 0; `light_lux` was withheld during that early trial and calibrated separately in row 14) |
| 5. ICM20608 stationary baseline and controlled movement event | `2026-12-17_hardware-trial.txt` / `.jsonl` (tilt pitch -23.2 deg -> motion_event true; level -> false) |
| 6. PF11 LED and PC0 button | `2026-12-17_hardware-trial.txt` / `.jsonl` (two Key0 presses -> ON then OFF; user confirmed blue LED); 19-LED matrix colours user-confirmed (idle green, ON blue, motion amber, offline red) |
| 7. MQTT telemetry, status, command, acknowledgement captures | `2026-12-17_hardware-trial.jsonl`, `2026-12-17_command-trials.json`, `2026-12-17_mqtt-live.txt`, `2026-12-17_soak-30min.jsonl` |
| 8. InfluxDB records and Grafana dashboard with real timestamps | `2026-12-17_gateway-influx.txt`, `2026-12-17_grafana-dashboard.png`, `2026-12-17_grafana-dashboard-lower.png` |
| 9. Ten command-response trials summary | `2026-12-17_command-trials.json` / `2026-12-17_command-trials.txt` |
| 10. Thirty-minute run continuity | `2026-12-17_soak-30min.txt` / `.json`, raw `2026-12-17_soak-30min.jsonl` |
| 11. Upload/board execution and network recovery | `2026-12-17_board-identity.txt` (OpenOCD program/verify), `2026-12-17_network-recovery.txt` / `.jsonl`, `2026-12-17_operator-ui_actual-live.png`, `2026-12-17_operator-ui_actual-ack.png` |
| 12. Optional hardware: LCD, buzzer, audio, RTC, SPI flash | `2026-12-17_optional-modules-trial.txt` (ST7789 ready, ES8388/I2S3 15,701 us halves, BEEP audio response, RTC set/query/persistence, W25Q64 boot-log persistence); LCD user-confirmed 2026-12-17 |
| 13. Optional microSD/TF | Pending: no card available (boot reports detect=absent) |
| 14. AP3216C lux calibration | `2026-12-17_lux-calibration.txt` (phone Lux Meter 180 lx at raw 390; 6/13 lx/count; live raw 408 → 188.30 lx; `LABSENTINEL_LUX_VERIFIED` enabled) |

## Notes

- The test workstation did not have Docker installed; portable Mosquitto 2.0.15 (with the repository password file/ACL), InfluxDB 2.7.12, Grafana 13.3.0 (with the repository provisioning/dashboard) and the repository gateway were used. All measurements in the 2026-12-17 logs came from the physical board; `tools/simulate_device.py` output is only software evidence.
- The optional-module trial was captured on 2026-12-17 after adding the ST7789 LCD, PB0 buzzer, ES8388/I2S3 audio meter, internal LSE RTC, W25Q64 boot log and TF-card probe. It was not a 30-minute soak; the 30-minute soak is the earlier core-firmware evidence.
- GPIOF/PA7 status-matrix drive, PF11 indicator, PC0 button, USART1 console and the RW007 SPI2 wiring are recorded in `docs/HARDWARE_INVENTORY.md` and `2026-12-17_board-identity.txt`.
- AP3216C lux is calibrated against a phone Lux Meter reference (180 lx at raw 390 counts; zero-origin 6/13 lx/count) and enabled with `LABSENTINEL_LUX_VERIFIED`; raw counts and calibrated lux are published. The fitted SPI flash reports JEDEC `EF4017` (W25Q64, 8 MB); the fitted TF socket currently has no card.
- On 2026-12-17 this workstation's first bench run hit a host network-relay accept failure and lost telemetry for part of a run; the relay was replaced with a rebinding TCP forwarder and the clean 30-minute soak was rerun. That environmental failure is not counted as a board pass and its temporary log was discarded; the final soak evidence is the clean rerun. (The board itself kept sensing and reported fault counters zero throughout that failed bench run.)

## Naming

Use `YYYY-MM-DD_<test>_<result>.<ext>` and record the board revision, firmware build, broker/network, and test conditions in accompanying notes. Do not commit credentials, generated database volumes, or the ignored `.env`, `firmware/include/secrets.h`, `services/mosquitto/passwd`, or bench temporary files.
