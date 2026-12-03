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
| Power | LiPo + ETA6098 charger, power path Q2/Q3/Q4 | Battery voltage via divider (200k/100k) on GPIO0 (BAT_ADC). GPIO0 is ADC1 channel 0 on the C6 (Waveshare's original mapping missed it, B-043). No charge-status pin: charging is inferred from the voltage. Charging runs from USB independently of the power key. `bsp_power_manager.c` |
| Buttons | 3 | BOOT = GPIO9, PLUS = GPIO18. The third (middle, Key2) is the power key: wired only to U3 (ECJ23001 push-button on/off controller), whose OUTH switches P-MOSFET Q5 between VDD and VSYS (feeds the 3V3 regulator). Hold = off, press = on. Pure hardware: the ESP32 cannot read it or stop a power-off. |

Pins taken from the factory example `examples/ESP32-C6-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp` (Waveshare repo, commit ac1aee9, 2026-11-19). Verify against the schematic before relying on a pin not listed here.

### Factory firmware
- Official image: `firmware/ESP32-C6-Touch-LCD-1.54_FactoryOnly_20260529.bin` in the Waveshare repo (1.4 MB merged image, written at offset 0x0). The user's board may carry an older build.
- A read-back of the user's own flash may contain the Wi-Fi password entered in the factory demo (NVS). Such a backup stays on the user's Mac and is **never** committed.

### Memory budget (planning figures, to be measured)
No PSRAM, so everything shares ~512 KB. Rough plan: Wi-Fi ~60–80 KB, one TLS session ~40–50 KB, LVGL with partial draw buffers (2 × 240×20 px) ~20 KB, audio ring buffers ~16–32 KB. No full frame buffer (115 KB) and no buffering of whole recordings in RAM: audio is streamed. Evidence that it fits: the open-source xiaozhi-esp32 assistant (MIT) ships a build for this exact board with wake word + Opus over WebSocket.

## ESP-Mosaico (ESP32-S31) — ordered, long lead time
Will live in its own folder in this repo. Nothing planned yet (F-013).
