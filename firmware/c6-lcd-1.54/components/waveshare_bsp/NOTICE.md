# waveshare_bsp

Board support code copied from Waveshare's ESP32-C6-Touch-LCD-1.54 examples
(https://github.com/waveshareteam/ESP32-C6-Touch-LCD-1.54, commit ac1aee9,
`examples/ESP32-C6-Touch-LCD-1.54-demo/ESP-IDF-5.5.1/01_factory/components/esp_bsp`),
licensed under the Apache License 2.0 (see LICENSE).

Changes for prylen:
- `bsp_codec.c/.h`: recording/playing return the codec result instead of printing,
  added getters for the codec handles, removed the self-test function.
- `bsp_qmi8658.c/.h` (F-023): WHO_AM_I failure is logged instead of aborting; the printing test task is removed.
- `bsp_power_manager.c` (B-043): the ADC channel is looked up with `adc_oneshot_io_to_channel`
  (the original mapping skipped GPIO0 on ESP32-C6); an unreadable voltage returns 0 instead of 4.2 V.
