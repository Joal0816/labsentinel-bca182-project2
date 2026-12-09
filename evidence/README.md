# Project 2 Evidence Checklist

This directory is for observed evidence only. Do not add fabricated screenshots, manually entered sensor values, or unlabeled demo data.

## Software evidence (reproducible now)

| Evidence | How to reproduce | Suggested file |
|---|---|---|
| Firmware compile | `pio run -e rt_spark_f407zg_compile_only` | `firmware-build.txt` |
| Fresh-clone build without local secrets | temporarily rename `firmware/include/secrets.h`, run `pio run` | `firmware-build-no-secrets.txt` |
| Host logic tests | `sh tools/run_host_tests.sh`; set `CC` if no host compiler is installed, e.g. `CC="zig cc" sh tools/run_host_tests.sh` | `host-tests.txt` |
| Gateway schema and bridge tests | `cd services/gateway && python -m pytest -q` | `gateway-tests.txt` |
| Frontend build | `cd frontend && npm ci && npm run build` | `frontend-build.txt` |
| Frontend actual build | `cd frontend && npm run build:actual` | `frontend-build-actual.txt` |
| Operator UI demo and actual-offline states | `npm run dev` or `npm run dev:actual` with the local gateway; check labels, login, stale/offline state, responsive layout, keyboard, and reduced motion | `YYYY-MM-DD_operator-ui_<state>.png` |
| Float printf link check | `arm-none-eabi-nm firmware.elf \| grep _printf_float` | `firmware-symbols.txt` |

## Hardware evidence required

Capture these only after the exact board revision and pin map are verified:

1. Board photographs, both sides, with the fitted modules visible.
2. Serial diagnostics showing sensor initialization and task heartbeats.
3. AHT10 temperature/humidity change against a reference.
4. AP3216C light and near-object change.
5. ICM20608 stationary baseline and controlled movement event.
6. PF11 LED change from a valid MQTT command and from the PC0 button.
7. MQTT telemetry, status, command, and acknowledgement captures.
8. InfluxDB record and Grafana dashboard screenshots with timestamps.
9. Ten command-response trials with minimum, median, and maximum.
10. Thirty-minute run: expected versus received telemetry, gaps, resets, and task health.
11. PlatformIO upload output and board execution evidence.

## Naming

Use `YYYY-MM-DD_<test>_<result>.<ext>` and record the board revision, firmware commit, broker/network, and test conditions in the accompanying notes. Do not commit credentials or generated database volumes.
