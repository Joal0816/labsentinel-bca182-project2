# LabSentinel — BCA182 Project 2

LabSentinel is an RT-Spark STM32F407 project for logging, monitoring, and controlling conditions at a lab equipment station.

## Project status

The Project 2 firmware implements the FreeRTOS sensor pipeline, RW007 Wi-Fi transport, MQTT telemetry/status/command/ack path, LED-matrix status display, and local LED/button control on the verified RT-Spark Spark-1 pin map. Optional fitted hardware is also integrated: the ST7789 240x240 LCD station dashboard, PB0 buzzer, ES8388/I2S3 microphone capture meter, internal LSE RTC (host UTC sync over USART1), calibrated AP3216C lux, and W25Q64 SPI-flash boot log; the microSD/TF probe is present but no card was available for read verification. The fitted **RT-Spark Spark-1 STM32F407ZGT6, HW V1.1** board is available and was exercised on 2026-12-17 (controlled sensor changes, PC0 button, human LCD/LED confirmation, optional modules) and again as a final-build rerun on 2026-12-18 local / 2026-12-17 UTC (upload, boot diagnostics, live MQTT → gateway → InfluxDB → Grafana/actual-mode UI, 10 command trials, duplicate/invalid/unauthorized rejection, broker-outage recovery, and a clean 30-minute soak). Extra fitted inputs/interfaces (PC1/PC4/PC5, PF12 red LED, IR receiver/transmitter, CAN, RS485, USB OTG FS, PMOD headers, CN3 external mic jack) are inventoried as documented exclusions in `docs/HARDWARE_INVENTORY.md`; external dependencies and reused course assets are recorded in `docs/ATTRIBUTION.md`. Sensor values that were not read successfully are published as JSON `null`, never as zero; AP3216C `light_lux` is published using the calibrated 6/13 lx/count factor (phone reference 180 lx at raw 390 counts).

`tools/simulate_device.py` publishes the same MQTT contract from a host so the gateway, InfluxDB, Grafana, and operator UI can be exercised without the board. Its output is labeled software-simulation data and is not hardware evidence.

The repository has two data modes:

- **Demo:** fixed, clearly labeled fixture data for the public web preview. It cannot send physical commands and is never written to the actual measurement bucket.
- **Actual:** local gateway mode. It shows real device data when the verified board is connected; if no device data exists, it shows disconnected/stale state rather than inventing readings.

## System

- Firmware: PlatformIO, STM32Cube HAL/LL, FreeRTOS. Arduino is not used.
- Local services: Mosquitto, InfluxDB 2.x, Grafana, and the Python gateway/API.
- Operator UI: Vite, React, TypeScript; production hosting is demo-only.

See `docs/BCA182_Project2_Report.md`, `docs/ARCHITECTURE.md`, `docs/HARDWARE_INVENTORY.md`, `docs/MQTT_CONTRACT.md`, `docs/API_CONTRACT.md`, and `docs/ATTRIBUTION.md` before enabling any board peripheral or adding a client.

## Local service setup

1. Run `sh tools/bootstrap_local.sh`. It creates `.env` with generated credentials, creates the ignored Mosquitto password file, and copies `firmware/include/secrets.h` from the template when it is missing. Docker must be installed.
2. Edit `.env` (`GROUP_ID`, `DEVICE_ID`) and fill in the Wi-Fi/broker values in `firmware/include/secrets.h`. Never commit either file.
3. Start Mosquitto, InfluxDB, Grafana, the gateway, and the UI with `docker compose up --build -d`.
4. Provision the local Influx bucket and Grafana dashboard as described in `services/gateway/README.md` and `docs/ARCHITECTURE.md`.
5. Run the operator UI with `cd frontend && npm ci && npm run dev` for the demo preview, or use the Compose UI at `http://127.0.0.1:8080` for actual mode.

Without the board, publish simulated contract messages with `python tools/simulate_device.py --scenario motion`. The gateway, database, dashboard, and UI then exercise the full software path; sensor values in that run are simulated and must not be presented as live measurements.

The gateway and dashboards are intended for a trusted local network. Configure a broker password file and ACL before connecting hardware. Public hosting contains demo mode only and has no device secrets. Dashboard build and run details are in `frontend/README.md`.

The 2026-12-17 board verification was run on a workstation without Docker installed: portable Mosquitto 2.0.15, InfluxDB 2.7.12 and Grafana 13.3.0 were run locally with the same `services/mosquitto` password file/ACL, `services/grafana/provisioning` dashboard/datasource and gateway environment. The 2026-12-18 final-build rerun was performed on the verification laptop (LAN address 192.168.1.7) with its ignored `firmware/include/secrets.h` pointing `MQTT_BROKER_HOST` at that laptop; a local TCP relay on port 1883 forwarded the board's LAN MQTT connection to loopback Mosquitto on 1884 because the Windows firewall rule could not be elevated. The Compose stack remains the standard reproduction path; all measured values came from the physical board.

## Public demo

The interactive, demo-only dashboard is live at <https://labsentinel.vercel.app>. It uses illustrative readings and simulated controls; it does not connect to the board or local gateway.

The recommended subdomain is `labsentinel.joalvergs.tech`. Vercel currently accepts the existing A record, but its project-specific domain verification recommends this CNAME at the DNS provider for `joalvergs.tech` (currently Name.com):

| Type | Host | Value |
| --- | --- | --- |
| CNAME | `labsentinel` | `667c967c3a0567e9.vercel-dns-017.com.` |

If switching from the A record, remove it before adding the CNAME; do not publish both record types for the same host. Keep the provider's default TTL (300 seconds at Name.com). The public URL stays `https://labsentinel.joalvergs.tech`. The actual-data version remains local and requires a configured gateway and the verified RT-Spark hardware.

## Firmware

Copy `firmware/include/secrets.example.h` to `firmware/include/secrets.h` and fill in the Wi-Fi SSID/password, broker address, group, and device ID before a hardware build. Set `MQTT_BROKER_HOST` to the LAN address of the workstation running the broker; the final verification run used the verification laptop's address `192.168.1.7` in its ignored local `secrets.h` (never commit that file). The local `secrets.h` is ignored by Git.

Run `pio run` from this directory for the STM32F407ZG Spark-1 build; `pio run -t upload` flashes over the integrated ST-Link SWD interface (verified on HW V1.1, ST-Link VCP COM7). Board revision, clock, pin map, linker/upload and recovery details are recorded in `docs/HARDWARE_INVENTORY.md`. The PlatformIO environment/board identifier retains its historical `rt_spark_f407zg_compile_only` / `rtspark_f407zg_unverified` names for script compatibility even though the hardware profile is now verified.

Serial diagnostics use USART1 (PA9/PA10) through the ST-Link VCP at 115200 8N1: set `LABSENTINEL_CONSOLE_UART 1` in `secrets.h`. Health lines print every 10 seconds with UTC RTC, heartbeats, heap, stack headroom, raw light count, calibrated lux, live sensor values, output state and beep count. USART1 RX accepts `TIME <unix_epoch>`, `TIME?`, and `BEEP` (`python tools/board_console.py time|query|beep`, requires pyserial); the RTC is set from host UTC and preserved across MCU reset while backup power remains. AP3216C `light_lux` is calibrated against the 2026-12-17 phone lux-meter pair (180 lx at raw 390 counts; zero-origin 6/13 lx/count) and `LABSENTINEL_LUX_VERIFIED` is defined in the secrets template; live check: raw 408 → `lux=188.30`. The LCD shows the local dashboard and microphone meter; the W25Q64 SPI flash stores a boot log in its last 4 KiB sector; the microSD read probe reports no card until a TF card is fitted. See `docs/HARDWARE_INVENTORY.md` for the verified optional pin maps.

Run hardware-independent checks with `sh tools/run_host_tests.sh` (set `CC="zig cc"` when no host compiler is on `PATH`). Validate the firmware JSON against the gateway schemas with `python tools/check_payload_schema.py --cc "zig cc"`. Gateway tests are in `services/gateway/tests/` and run with `services/gateway/requirements-dev.txt` installed. The GitHub Actions workflow runs all of these plus both frontend builds.

## Submission evidence

The matrix in `docs/VERIFICATION.md` records observed tests with evidence links under `evidence/` (including the 2026-12-17 controlled hardware/photo/module logs and 2026-12-18 final-build upload, commands/authorization, network recovery, 30-minute soak, gateway/InfluxDB/Grafana, and operator UI evidence). Do not put credentials, generated data, or unverified claims in the repository. The assignment PDF remains the authoritative rubric.

