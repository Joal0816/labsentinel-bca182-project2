# LabSentinel — BCA182 Project 2

LabSentinel is an RT-Spark STM32F407 project for logging, monitoring, and controlling conditions at a lab equipment station.

## Project status

The Project 2 firmware now implements the FreeRTOS sensor pipeline, RW007 Wi-Fi transport, MQTT telemetry/status/command/ack path, and local LED/button control on the documented RT-Spark pin map. It compiles for the STM32F407ZG compile-only profile. The assigned board is currently unavailable, so physical sensor readings, Wi-Fi/MQTT delivery, upload, and reliability trials remain pending. No live values should be reported until produced by the actual board.

The repository has two data modes:

- **Demo:** fixed, clearly labeled fixture data for the public web preview. It cannot send physical commands and is never written to the actual measurement bucket.
- **Actual:** local gateway mode. It shows real device data when the verified board is connected; if no device data exists, it shows disconnected/stale state rather than inventing readings.

## System

- Firmware: PlatformIO, STM32Cube HAL/LL, FreeRTOS. Arduino is not used.
- Local services: Mosquitto, InfluxDB 2.x, Grafana, and the Python gateway/API.
- Operator UI: Vite, React, TypeScript; production hosting is demo-only.

See `docs/BCA182_Project2_Report.md`, `docs/ARCHITECTURE.md`, `docs/HARDWARE_INVENTORY.md`, and `docs/MQTT_CONTRACT.md` before enabling any board peripheral.

## Local service setup

1. Copy `.env.example` to `.env` and replace every placeholder with local values. Never commit `.env`.
2. Start Mosquitto, InfluxDB, Grafana, and the gateway with `docker compose up --build`.
3. Provision the local Influx bucket and Grafana dashboard as described in `services/gateway/README.md` and `docs/ARCHITECTURE.md`.
4. Run the operator UI with `cd frontend && npm ci && npm run dev`; this is a safe demo preview. To connect the UI to the local gateway, use `npm run dev:actual` or start the full Docker Compose stack.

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

Run hardware-independent logic checks with `sh tools/run_host_tests.sh`. Gateway schema tests are in `services/gateway/tests/` and can be run in a Python environment with `services/gateway/requirements-dev.txt` installed.

## Submission evidence

Fill the matrix in `docs/VERIFICATION.md` from observed tests. Store approved evidence under `evidence/`; do not put credentials, generated data, or unverified claims in the repository. The assignment PDF remains the authoritative rubric.

