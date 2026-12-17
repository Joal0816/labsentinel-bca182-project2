# Hardware Inventory and Bring-up Record

**Status: VERIFIED on the fitted RT-Spark Spark-1 board, HW V1.1 (core/optional trials 2026-12-17; final-build rerun, authorization trials and 30-minute soak 2026-12-18 local / 2026-12-17 UTC) for the core system, ST7789 LCD, buzzer, audio meter, RTC, calibrated AP3216C lux and W25Q64 SPI flash. Extra fitted inputs/interfaces are inventoried below as documented exclusions; microSD card read remains pending a card.**
Photographs: `evidence/2026-12-17_board_front.png` (front silkscreen
"RT-Spark 星火①号") and `evidence/2026-12-17_board_back.png` (back silkscreen
"HW: V1.1", "24/23", www.rt-thread.org). Register, SWD, boot-scan and live-test
details are in `evidence/2026-12-17_board-identity.txt`.

| Component/resource | Intended use | Mapping / evidence | Status |
|---|---|---|---|
| RT-Spark STM32F407ZGT6 | Firmware target | Spark-1 HW V1.1; ST-Link SWD DPIDR `0x2ba01477`, DBGMCU_IDCODE `0x101f6413` (DEV_ID `0x413`, 1 MiB flash); HSE 8 MHz PLL -> 168 MHz (RCC reads `0x07405408`/`0x0000940a`); upload/verify over ST-Link verified | Verified |
| AHT10/AHT21 | Temperature and relative humidity | Soft I2C3: SCL PE0, SDA PE1, address `0x38`; AHT21 NACKs AHT10 normal-mode command but measures; live T 26.5-27.6 °C, RH 57-67 %; breathing raised RH 62.1 -> 66.1 % | Verified |
| AP3216C | Ambient light and proximity | Soft I2C2: SCL PF1, SDA PF0, address `0x1E`; live `light_raw` 12-15 baseline, cover 0, uncover 30; `proximity_raw` 0 baseline, cover 386/1023, uncover 0; calibrated 2026-12-17: phone Lux Meter 180 lx at raw 390 counts → 6/13 lx/count; live check raw 408 → `lux=188.30` (`evidence/2026-12-17_lux-calibration.txt`) | Verified (raw, proximity, calibrated lux) |
| ICM20608 | Acceleration/gyroscope and fixture movement | Soft I2C2: SCL PF1, SDA PF0, address `0x68`; WHO_AM_I `0xAF`; live pitch/roll and g/dps; tilt to -23.2° pitch set `motion_event` true, level cleared it; detector 15°/0.20 g, 200 ms assert, 500 ms clear | Verified |
| RW007 Wi-Fi module | MQTT transport | SPI2: SCK PB13, MISO PC2, MOSI PC3, CS PF10, RST PG15, INT PG11; MAC `FC:58:4A:A6:E5:06`; joined bench AP (DHCP `192.168.1.210`) and home `PLDT_2.4GHZ` (DHCP `192.168.1.6`) on 2026-12-17; MQTT/TCP verified | Verified |
| User buttons KEY0–KEY2 / WK_UP | Local input inventory | PC0, PC1, PC4, PC5; active-low with internal pull-up; Spark-1 User Manual V1.1.0 ch. 4/33 and BSP; KEY0/PC0 is wired to the LabSentinel indicator toggle (30 ms debounce, verified); KEY1/PC1, KEY2/PC4, WK_UP/PC5 are not configured by this build (no assigned scenario function) | KEY0 verified; PC1/PC4/PC5 documented exclusion |
| User indicator LED (onboard RGB LED) | Local/remote indicator output | Common-anode active-low; manual V1.1 ch. 2/3 documents red PF12 and blue PF11; blue PF11 on GPIOF is open-drain, default OFF (high), and verified ON/OFF; red PF12 is not driven by this build | PF11 verified; PF12 documented exclusion |
| ES8388 audio codec | Onboard microphone capture and level/frequency meter | I2C2 address `0x10`; I2S3 PC7/PA15/PB3/PB5/PB4; DMA1 Streams 0/5; 16 kHz PCM16 capture with 15,701 µs half-buffer period and `errors=0`; live RMS/frequency shown on LCD/serial, no cloud upload | Verified (meter/capture) |
| CN3 external microphone jack | Optional external audio input | PJ-320A 3.5 mm jack on the ES8388 path; onboard M1/ES8388 capture verified in this build; Project 1 test with a 3-conductor headset mic gave no usable signal; CN3 not used for Project 2 | Onboard path verified; external jack documented exclusion |
| IR receiver / transmitter | Optional remote/IR input and output | IR receiver PF8 (`TIM3_CH4`); IR transmitter PB1 (38 kHz NEC per Spark-1 User Manual V1.1.0 ch. 6 and schematic V1.0); not driven by this build (outside the LabSentinel scenario) | Documented exclusion |
| CAN interface | Optional fieldbus | Fitted CAN transceiver on CAN1: CAN_RX PB8, CAN_TX PB9 (manual V1.1 ch. 12); no second CAN node or CAN test in this build | Documented exclusion |
| RS485 interface | Optional fieldbus | USART6: TX PG14, RX PG9, direction/DE PG8 (Spark-1 BSP `BSP_RS485_RTS_PIN` = 104, i.e. PG8); fitted transceiver; not driven by this build | Documented exclusion |
| USB OTG FS device port | Optional USB device interface | PA11 (`USB_OTG_FS_DM`), PA12 (`USB_OTG_FS_DP`) per Spark-1 BSP CubeMX configuration; not driven; upload/console use ST-Link SWD + USART1 VCP | Documented exclusion |
| PMOD expansion headers | Optional external modules | PMOD_CONN1/2 GPIO/SPI/I2C/UART expansion nets from schematic V1.0 (PA4–PA7, PB10/PB11, PD11/PD12, PE2–PE5, PF4–PF7, etc.); no external module fitted/used | Documented exclusion |
| ST7789 240x240 LCD | Optional local dashboard | FSMC bank 3 pins from Spark-1: D0–D7 PD14/PD15/PD0/PD1/PE7–PE10, NOE PD4, NWE PD5, NE3 PG10, A18 PD13, RST PD3, BL PF9; boot `display: ST7789 240x240 ready`; user visually confirmed dashboard values and layout on 2026-12-17 | Verified |
| Buzzer | Local audible feedback | PB0 active-high; boot self-test, motion-edge beep, serial `BEEP` command; mic captured RMS 2,549/2,567 vs 22–63 baseline during BEEP | Verified (mic response) |
| Internal RTC | Optional wall clock | LSE 32.768 kHz X1 on PC14/PC15; LSE ready, `TIME <epoch>` over USART1, `TIME?` readback, time preserved across MCU reset through backup register; UTC clock shown on LCD | Verified |
| SPI flash | Optional persistent boot log | Actual fitted part detected as W25Q64 8 MB, JEDEC `EF4017`, SPI2 SCK PB13/MISO PC2/MOSI PC3/CS PB12, RW007 CS PF10 deselected during probe; last 4 KiB sector used for boot records; boot#7/8/9 persisted across resets with previous boot ID match | Verified |
| microSD/TF card | Optional storage | SDIO 4-bit pins PC8–PC12, PD2; card detect PF3; no card available on 2026-12-17 or 2026-12-18, boot reports `TF card detect=absent` and init timeout `err=0x00000004`; read-only block 0 probe is implemented | Pending physical card (documented limitation) |
| 19-LED matrix | Local status display | PF2 enable (active low), PA7 data (SK6805-class chain); driver ported from verified Spark-1 path; user confirmed green idle/online, blue indicator ON, amber motion, red offline during broker outage | Verified |
| ST-Link VCP serial | Diagnostics, upload and console commands | USART1 PA9/PA10, 115200 8N1, COM7; RX command ring for `TIME <epoch>`, `TIME?`, `BEEP`; health line every 10 s with RTC/audio/stack fields | Verified |

The pin mapping above matches the fitted HW V1.1 board and the Spark-1
documentation; every enabled sensor and indicator was exercised by the
Project 2 firmware on 2026-12-17, and the final build was re-uploaded and
verified on 2026-12-18 (boot diagnostics, live MQTT/InfluxDB/Grafana/UI,
command/authorization trials, network recovery and 30-minute soak). The
complete fitted inventory was cross-checked on 2026-12-18 against the official
`RT-Thread-Studio/sdk-bsp-stm32f407-spark` **User Manual V1.1.0** and
**schematic V1.0**. Unconfigured extra inputs/interfaces above (PC1/PC4/PC5,
PF12 red LED, IR, CAN, RS485, USB OTG FS, PMOD, CN3) are documented exclusions,
not exercised peripherals. No upload is claimed against a different board
revision; the ST-LINK SWD protocol is verified for this board.
The local LCD font is the Project 1 Fredoka raster (SIL Open Font License 1.1)
and the audio capture/ES8388 initialization is ported from the Project 1
Spark-1 path; both are original project code/assets from the same course work.
Dependencies and external attribution are recorded in `docs/ATTRIBUTION.md`.
MicroSD/TF card read remains pending physical card availability.
AP3216C lux is calibrated against a single phone Lux Meter reference
(180 lx at raw 390 counts); consumer-phone spectral/placement uncertainty is
recorded in `evidence/2026-12-17_lux-calibration.txt`.
