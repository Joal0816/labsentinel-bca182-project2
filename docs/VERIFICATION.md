# Verification Matrix

Record observed results and evidence links only after the test is performed. Host fixtures and simulated UI data are not live-device evidence.

| Test | Expected behavior | Observed behavior | Result / evidence |
|---|---|---|---|
| PlatformIO build | STM32Cube firmware compiles for the documented MCU profile | `pio run -e rt_spark_f407zg_compile_only` succeeded on 2026-12-10; RAM 60,316 / 131,072 bytes, flash 70,512 / 1,048,576 bytes | Pass (compile-only; `evidence/firmware-build.txt`) |
| Fresh-checkout build | Firmware builds without the ignored local `secrets.h` | `pio run` with `secrets.h` renamed succeeded on 2026-12-10; fallback used `secrets.example.h` | Pass (`evidence/firmware-build-no-secrets.txt`) |
| Float formatting link | Float printf support is linked | `arm-none-eabi-nm` found `_printf_float` and the newlib `_write` stub in `firmware.elf` on 2026-12-10 | Pass (`evidence/firmware-symbols.txt`) |
| Host logic tests | Command parser rejects invalid/extra fields; duplicate and local toggle behavior; motion threshold and wraparound; payload nulls, boot ID format | `CC="zig cc" sh tools/run_host_tests.sh` on 2026-12-10: `Host logic checks passed.` | Pass (`evidence/host-tests.txt`) |
| Firmware payload contract | Firmware telemetry/status/ack JSON validates against the gateway schemas and withholds unverified lux | `python tools/check_payload_schema.py --cc "zig cc"` on 2026-12-10: `Firmware payload schema checks passed.` | Pass (`evidence/payload-schema.txt`) |
| Gateway validation, bridge, and API tests | Invalid payloads rejected; Influx fields mapped; ack correlation and timeout; boot/sequence counters; auth, 409/503 command paths, history window validation | `pytest -q` in `services/gateway` on 2026-12-10: 28 passed | Pass (`evidence/gateway-tests.txt`) |
| Device simulator contract | `healthy`, `motion`, and `fault` payloads validate; command parser strict; `--dry-run` emits valid contract lines | Included in the 28 gateway tests; `python tools/simulate_device.py --dry-run` on 2026-12-10 | Pass (`evidence/simulator-dry-run.txt`) |
| Frontend builds | Demo and local actual modes compile | `npm run build` and `npm run build:actual` succeeded on 2026-12-10 | Pass (`evidence/frontend-build.txt`) |
| Board identity and pin inventory | Exact revision and each enabled mapping match the physical board and matching documentation | Pending board access | Pending |
| AHT10 | Controlled temperature/humidity changes produce valid, unit-labelled readings | Pending board access | Pending |
| AP3216C | Repeated light and near-object changes produce readings with honest units | Pending board access | Pending |
| ICM20608 | Stationary baseline and controlled fixture movement produce raw/derived values and event | Pending board access | Pending |
| FreeRTOS concurrency | Sensor, control, communication, and health heartbeats continue concurrently | Pending board access | Pending |
| MQTT to InfluxDB/Grafana | Real device messages persist with plausible timestamps and consistent fields | Pending board access | Pending |
| Valid commands | ON and OFF change the physical LED; acknowledgment reports actual state | Pending board access | Pending |
| Invalid/duplicate commands | Invalid input is rejected without state change; duplicate command ID is idempotent | Pending | Pending |
| Network recovery | Sensing/local control continue; MQTT resumes without reflashing | Pending board access | Pending |
| Ten response trials | Record each response and min/median/max; target median <1 s and max <2 s on stable local network | Pending board access | Pending |
| Thirty-minute run | At 5-second cadence, compare 360 expected telemetry messages to received; log resets, gaps, task health, faults | Pending board access | Pending |
| Operator UI | Demo/live labels, stale/offline/ack states, responsive layout, reduced motion, keyboard/touch | Demo labels and simulated acknowledgment verified; wrong gateway password rejected; actual mode showed offline/stale state, unavailable values, and disabled controls; 390 px layout had no horizontal overflow; focus outlines, Enter activation, 44 px targets, and reduced-motion CSS verified on 2026-12-10. Live telemetry and device-ack states remain board-dependent. | Pass (demo + actual offline); live states pending |
| CI workflow | Firmware build, host tests, payload schema, gateway tests, and both frontend builds run on GitHub Actions | Workflow added; not yet exercised on GitHub | Pending first CI run |

