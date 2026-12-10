# LabSentinel — BCA182 Project 2

LabSentinel is an RT-Spark STM32F407 project for logging, monitoring, and controlling conditions at a lab equipment station.

## Project status

The Project 2 firmware implements the FreeRTOS sensor pipeline, RW007 Wi-Fi transport, MQTT telemetry/status/command/ack path, and local LED/button control on the documented RT-Spark pin map. It compiles for the STM32F407ZG compile-only profile. Sensor values that have not been read successfully are published as JSON `null`, never as zero; the AP3216C lux value stays `null` until its conversion is verified. The assigned board is currently unavailable, so physical sensor readings, Wi-Fi/MQTT delivery, upload, and reliability trials remain pending. No live values should be reported until produced by the actual board.

`tools/simulate_device.py` publishes the same MQTT contract from a host so the gateway, InfluxDB, Grafana, and operator UI can be exercised without the board. Its output is labeled software-simulation data and is not hardware evidence.

The repository has two data modes:

- **Demo:** fixed, clearly labeled fixture data for the public web preview. It cannot send physical commands and is never written to the actual measurement bucket.
- **Actual:** local gateway mode. It shows real device data when the verified board is connected; if no device data exists, it shows disconnected/stale state rather than inventing readings.

## System

- Firmware: PlatformIO, STM32Cube HAL/LL, FreeRTOS. Arduino is not used.
- Local services: Mosquitto, InfluxDB 2.x, Grafana, and the Python gateway/API.
- Operator UI: Vite, React, TypeScript; production hosting is demo-only.

See `docs/BCA182_Project2_Report.md`, `docs/ARCHITECTURE.md`, `docs/HARDWARE_INVENTORY.md`, `docs/MQTT_CONTRACT.md`, and `docs/API_CONTRACT.md` before enabling any board peripheral or adding a client.

## Local service setup

1. Run `sh tools/bootstrap_local.sh`. It creates `.env` with generated credentials, creates the ignored Mosquitto password file, and copies `firmware/include/secrets.h` from the template when it is missing. Docker must be installed.
2. Edit `.env` (`GROUP_ID`, `DEVICE_ID`) and fill in the Wi-Fi/broker values in `firmware/include/secrets.h`. Never commit either file.
3. Start Mosquitto, InfluxDB, Grafana, the gateway, and the UI with `docker compose up --build -d`.
4. Provision the local Influx bucket and Grafana dashboard as described in `services/gateway/README.md` and `docs/ARCHITECTURE.md`.
5. Run the operator UI with `cd frontend && npm ci && npm run dev` for the demo preview, or use the Compose UI at `http://127.0.0.1:8080` for actual mode.

Without the board, publish simulated contract messages with `python tools/simulate_device.py --scenario motion`. The gateway, database, dashboard, and UI then exercise the full software path; sensor values in that run are simulated and must not be presented as live measurements.

The gateway and dashboards are intended for a trusted local network. Configure a broker password file and ACL before connecting hardware. Public hosting contains demo mode only and has no device secrets. Dashboard build and run details are in `frontend/README.md`.

## Public demo

The interactive, demo-only dashboard is live at <https://labsentinel.vercel.app>. It uses illustrative readings and simulated controls; it does not connect to the board or local gateway.

The recommended subdomain is `labsentinel.joalvergs.tech`. Vercel currently accepts the existing A record, but its project-specific domain verification recommends this CNAME at the DNS provider for `joalvergs.tech` (currently Name.com):

| Type | Host | Value |
| --- | --- | --- |
| CNAME | `labsentinel` | `667c967c3a0567e9.vercel-dns-017.com.` |

If switching from the A record, remove it before adding the CNAME; do not publish both record types for the same host. Keep the provider's default TTL (300 seconds at Name.com). The public URL stays `https://labsentinel.joalvergs.tech`. The actual-data version remains local and requires a configured gateway and the verified RT-Spark hardware.

## Firmware

Copy `firmware/include/secrets.example.h` to `firmware/include/secrets.h` and fill in the Wi-Fi SSID/password, broker address, group, and device ID before a hardware build. The local `secrets.h` is ignored by Git.

Run `pio run` from this directory for the compile-only STM32F407ZG build. The current MCU profile is not a validated RT-Spark board definition. The ST-LINK protocol entry is required by PlatformIO's board configuration; it does not verify that the assigned board uses ST-LINK. Do not run an upload target until the exact board revision, clock, pin map, memory/linker configuration, debugger, and recovery procedure are verified and recorded in `docs/HARDWARE_INVENTORY.md`.

Serial diagnostics are off until a debug UART is confirmed: set `LABSENTINEL_CONSOLE_UART` in `secrets.h` to the verified instance (1–6). Health lines then print once per minute. The AP3216C lux value is withheld until `LABSENTINEL_LUX_VERIFIED` is defined after comparing the conversion with a reference meter.

Run hardware-independent checks with `sh tools/run_host_tests.sh` (set `CC="zig cc"` when no host compiler is on `PATH`). Validate the firmware JSON against the gateway schemas with `python tools/check_payload_schema.py --cc "zig cc"`. Gateway tests are in `services/gateway/tests/` and run with `services/gateway/requirements-dev.txt` installed. The GitHub Actions workflow runs all of these plus both frontend builds.

## Submission evidence

Fill the matrix in `docs/VERIFICATION.md` from observed tests. Store approved evidence under `evidence/`; do not put credentials, generated data, or unverified claims in the repository. The assignment PDF remains the authoritative rubric.

