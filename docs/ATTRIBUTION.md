# Dependencies and Attribution

This project uses the following external libraries, tools, reference material, and reused course work. Versions are the ones verified during Project 2 bring-up unless noted; consult each upstream project for full license terms.

## Reference hardware documentation

- **RT-Thread Spark-1 SDK/BSP:** `RT-Thread-Studio/sdk-bsp-stm32f407-spark` on GitHub — official `星火1号用户手册_V1.1.0.pdf`, `星火1号开发板原理图_V1_0.pdf`, and pin/BOM files. Used to verify the Spark-1 HW V1.1 pin map, peripheral buses, buttons/LEDs, IR, CAN, RS485, USB OTG FS, PMOD connectors, RTC, SPI flash, microSD, LCD, audio codec, and Wi-Fi module mapping. No BSP source files are copied into this repository; the firmware is a standalone STM32Cube/FreeRTOS implementation derived from the author's Project 1 Spark-1 work and these documented pins.

## Firmware

| Component | Use | Source / attribution | License / note |
|---|---|---|---|
| STM32CubeF4 HAL/LL and CMSIS | STM32F407 peripherals, startup, RCC/GPIO/I2C/SPI/FSMC/I2S/RTC/RTOS integration | STMicroelectronics `framework-stm32cubef4` 1.28.3 via PlatformIO; Arm CMSIS | STMicroelectronics/Arm upstream licenses (BSD-3-Clause/Apache-2.0); see package headers |
| FreeRTOS kernel | Tasks, queues, mutexes, scheduler | FreeRTOS upstream bundled with STM32Cube via PlatformIO | MIT; see `firmware/include/FreeRTOSConfig.h` and framework license |
| lwIP | TCP/IP stack in `NO_SYS=1` mode for RW007 Wi-Fi | lwIP upstream bundled with STM32Cube via PlatformIO | BSD-3-Clause |
| PlatformIO Core 6.2.0 / GCC Arm `arm-none-eabi` 7.2.1 / OpenOCD 0.12.0 | Build, cross-compile, ST-Link SWD upload/debug | PlatformIO, Arm GNU Toolchain, OpenOCD upstream packages via PlatformIO | Tooling only; not redistributed in source form; see upstream licenses (GPL/other) |
| Spark-1 BSP pin references / Project 1 driver paths | RW007 SPI2/lwIP integration, ES8388/I2S3 audio initialization and capture, ST7789 FSMC display, SK6805/LED-matrix timing, board pin map | Author's own Project 1 Smart Baby Monitoring System (same Spark-1 course work) and the official Spark-1 BSP/manual/schematic reference above | Original course-work code/assets by the same author; pin/timing facts checked against the official Spark-1 documentation |
| Fredoka font raster (`firmware/include/station_display_font.h`) | Local LCD station dashboard glyphs | Author's Project 1 LCD font asset, digitized from Fredoka | SIL Open Font License 1.1 |

Project-specific logic (telemetry formatting, command parser, motion detector, boot ID, sensor/control ports, MQTT client, gateway, dashboard, tools, and tests) was written for LabSentinel.

## Gateway and tests

| Component | Use | Attribution / license |
|---|---|---|
| Python 3.13 | Gateway runtime and verification scripts | Python Software Foundation License |
| FastAPI + Uvicorn[standard] | Gateway HTTP API | FastAPI (MIT), Uvicorn (BSD-3-Clause) |
| paho-mqtt | MQTT client in gateway and verification tools | Eclipse Paho Python client (EPL-2.0/EDL-1.0; see package metadata) |
| influxdb-client | InfluxDB 2 write/query client | InfluxData (MIT) |
| pydantic + pydantic-settings | Payload validation and configuration | Pydantic (MIT) |
| pytest + httpx | Gateway test suite and API client tests | MIT / BSD-3-Clause |

## Operator dashboard

| Component | Version | License / note |
|---|---|---|
| React / React DOM | 19.3.1 | MIT |
| Vite | 8.3.5 | MIT |
| TypeScript | 7.0.2 | Apache-2.0 |
| @vitejs/plugin-react | 6.1.2 | MIT |
| Fira Sans font files | tracked under `frontend/public/fonts/` | SIL Open Font License 1.1; full text in `frontend/public/fonts/OFL.txt` |

## Local services used for verification

These services are downloaded/run locally (or via `docker-compose.yml`) and are not redistributed in this repository.

| Service | Verified version | Attribution / license note |
|---|---|---|
| Eclipse Mosquitto | 2.0.15 | Eclipse Foundation; EPL-2.0 / EDL-1.0 |
| InfluxDB OSS | 2.7.12 | InfluxData; MIT |
| Grafana OSS | 13.3.0 | Grafana Labs; AGPL-3.0 |

## Verification tools

- `zig cc` (Zig 0.17.1) was used as the host C compiler for test scripts.
- Python `pyserial` was used for COM7 diagnostics/console commands.
- Chromium/WebKit browser automation was used to capture the operator UI and Grafana screenshots.
- The device simulator `tools/simulate_device.py` is project-authored and only produces labeled software-simulation data, not hardware evidence.
