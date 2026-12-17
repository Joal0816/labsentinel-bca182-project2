# Hardware Inventory and Bring-up Record

**Status: VERIFIED on the fitted RT-Spark Spark-1 board, HW V1.1 (2026-12-17).**
Photographs: `evidence/2026-12-17_board_front.png` (front silkscreen
"RT-Spark 星火①号") and `evidence/2026-12-17_board_back.png` (back silkscreen
"HW: V1.1", "24/23", www.rt-thread.org). Register, SWD, boot-scan and live-test
details are in `evidence/2026-12-17_board-identity.txt`.

| Component/resource | Intended use | Mapping / evidence | Status |
|---|---|---|---|
| RT-Spark STM32F407ZGT6 | Firmware target | Spark-1 HW V1.1; ST-Link SWD DPIDR `0x2ba01477`, DBGMCU_IDCODE `0x101f6413` (DEV_ID `0x413`, 1 MiB flash); HSE 8 MHz PLL -> 168 MHz (RCC reads `0x07405408`/`0x0000940a`); upload/verify over ST-Link verified | Verified |
| AHT10/AHT21 | Temperature and relative humidity | Soft I2C3: SCL PE0, SDA PE1, address `0x38`; AHT21 NACKs AHT10 normal-mode command but measures; live T 26.5-27.6 °C, RH 57-67 %; breathing raised RH 62.1 -> 66.1 % | Verified |
| AP3216C | Ambient light and proximity | Soft I2C2: SCL PF1, SDA PF0, address `0x1E`; live `light_raw` 12-15 baseline, cover 0, uncover 30; `proximity_raw` 0 baseline, cover 386/1023, uncover 0; `light_lux` stays null until calibrated against a reference meter | Verified (raw + proximity); lux withheld |
| ICM20608 | Acceleration/gyroscope and fixture movement | Soft I2C2: SCL PF1, SDA PF0, address `0x68`; WHO_AM_I `0xAF`; live pitch/roll and g/dps; tilt to -23.2° pitch set `motion_event` true, level cleared it; detector 15°/0.20 g, 200 ms assert, 500 ms clear | Verified |
| RW007 Wi-Fi module | MQTT transport | SPI2: SCK PB13, MISO PC2, MOSI PC3, CS PF10, RST PG15, INT PG11; joins the configured 2.4 GHz WPA2-Personal AP (SSID/password in ignored `secrets.h`), MAC `FC:58:4A:A6:E5:06`, DHCP `192.168.1.210`, MQTT/TCP verified | Verified |
| User button | Local indicator toggle | PC0, input pull-up, active low; 30 ms debounce, one toggle per press; two user presses toggled output ON then OFF | Verified |
| User indicator LED | Remote ON/OFF output and status | PF11 on GPIOF, common-anode/active low, open-drain output, default OFF (high); user confirmed blue LED ON/OFF | Verified |
| 19-LED matrix | Local status display | PF2 enable (active low), PA7 data (SK6805-class chain); driver ported from verified Spark-1 path; user confirmed green idle/online, blue indicator ON, amber motion, red offline during broker outage | Verified |
| ST-Link VCP serial | Diagnostics and upload | USART1 PA9/PA10, 115200 8N1, COM7; `LABSENTINEL_CONSOLE_UART 1`; health line every 10 s | Verified |
| ES8388 audio codec | Not used in Project 2 | Present on I2C2 at `0x10` (seen in bus scan); audio capture is Project 1 scope | Inventoried, not integrated |
| ST7789 240x240 LCD | Optional display | Fitted on Spark-1 (Project 1); not driven by Project 2 firmware | Documented limitation |
| Buzzer, RTC, SPI flash / microSD | Optional feedback/storage | Fitted per Spark-1 BSP; not used by Project 2 firmware | Documented limitation |

The pin mapping above matches the fitted HW V1.1 board and the Spark-1
documentation; every enabled sensor and indicator was exercised by the
Project 2 firmware on 2026-12-17. No upload is claimed against a different
board revision. The ST-LINK protocol is verified for this board over SWD.
