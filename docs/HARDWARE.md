# Hardware

## Waveshare ESP32-C6-Touch-LCD-1.54 (in hand)

Bought from Electrokit. Sources: [Waveshare wiki](https://docs.waveshare.com/ESP32-C6-Touch-LCD-1.54), [Waveshare repo (Apache-2.0)](https://github.com/waveshareteam/ESP32-C6-Touch-LCD-1.54) — examples for ESP-IDF 5.5.1, schematic, prebuilt firmware.

| Part | Chip | Notes |
|---|---|---|
| SoC | ESP32-C6, single-core RISC-V 160 MHz | 512 KB HP SRAM, **no PSRAM**, 16 MB flash. Native USB Serial/JTAG (GPIO12 D−, GPIO13 D+), no USB-UART bridge |
| Display | ST7789V2, 240×240 SPI | SCLK GPIO1 (shared with SD), DC GPIO3, RST GPIO4, CS GPIO11, BL GPIO6 |
| Touch | CST816 (I2C) | INT GPIO5 |
| Mic ADC | ES7210 (2 mics, I2C + I2S/TDM) | untested by user |
| Speaker DAC | ES8311 (I2C + I2S) + NS4150B amp | PA enable GPIO15; untested by user |
| I2S (shared, one controller) | | MCLK 19, BCLK 20, LRCK 22, DOUT 23, DIN 21; factory demo runs 16 kHz |
| IMU | QMI8658 (I2C) | |
| Storage | micro-SD (SPI, shares SCLK) | |
| Power | LiPo + charger | power manager in BSP (`bsp_power_manager.c`) |
| Buttons | 3 | GPIO9 = BOOT; others: see BSP `02_button_example` |

Pins taken from the factory example `examples/ESP32-C6-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp` (Waveshare repo, commit ac1aee9, 2026-11-19). Verify against the schematic before relying on a pin not listed here.

### Factory firmware
- Official image: `firmware/ESP32-C6-Touch-LCD-1.54_FactoryOnly_20260529.bin` in the Waveshare repo (1.4 MB merged image, written at offset 0x0). The user's board may carry an older build.
- A read-back of the user's own flash may contain the Wi-Fi password entered in the factory demo (NVS). Such a backup stays on the user's Mac and is **never** committed.

### Memory budget (planning figures, to be measured)
No PSRAM, so everything shares ~512 KB. Rough plan: Wi-Fi ~60–80 KB, one TLS session ~40–50 KB, LVGL with partial draw buffers (2 × 240×20 px) ~20 KB, audio ring buffers ~16–32 KB. No full frame buffer (115 KB) and no buffering of whole recordings in RAM: audio is streamed. Evidence that it fits: the open-source xiaozhi-esp32 assistant (MIT) ships a build for this exact board with wake word + Opus over WebSocket.

## ESP-Mosaico (ESP32-S31) — ordered, long lead time
Will live in its own folder in this repo. Nothing planned yet (F-013).
