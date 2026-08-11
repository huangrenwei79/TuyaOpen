# soil_sensor — T5AI + MST soil sensor · "Yaya" plant-companion firmware

A plant-cultivation demo on **T5AI-EVB**: read a 3-in-1 soil sensor over Modbus, render a living plant-pet ("Yaya") on a 240×240 screen with 6 mood states, and report data points to the Tuya Cloud. The on-screen character art is shared with the mini-program panel; the device also evaluates care advice locally when offline.

- **MCU**: T5AI-EVB (Beken BK7258), ST7789 240×240 square LCD
- **Sensor**: MST 3-in-1 soil sensor (temperature / moisture / EC), RS485 · Modbus-RTU · 9600 8N1 (no light)
- **SDK**: TuyaOpen (this repo) + LVGL v9
- **PID**: `qwzgscyuonauskhh` (generic category)

中文说明见 [README_CN.md](./README_CN.md)。

## ⚠️ Two steps required before building

**1) Apply the UART1 platform patch** — without it, UART1 is treated as the log port and the sensor reads 0 bytes:

```bash
cd platform/T5AI
git apply ../../apps/tuya_cloud/soil_sensor/patches/tkl_uart_uart1_fix.patch
cd ../..
```

**2) Fill in your authorization code** (never commit real secrets):

```bash
cd apps/tuya_cloud/soil_sensor/src
cp tuya_config_secrets.h.example tuya_config_secrets.h
#   edit tuya_config_secrets.h → UUID / AUTHKEY / PRODUCT_ID
```

> `tuya_config_secrets.h` is git-ignored. Get a TuyaOpen authorization code from the Tuya developer platform (Purchase → TuyaOpen auth code, generic category).

## Build & flash

```bash
. ./export.sh
cd apps/tuya_cloud/soil_sensor
tos.py build      # -> dist/soil_sensor_1.0.0/soil_sensor_QIO_1.0.0.bin
tyutool_cli write -d t5ai -b 1500000 -f dist/soil_sensor_1.0.0/soil_sensor_QIO_1.0.0.bin
```

Flash over UART0 (3.3V USB-TTL, e.g. CH340) **plus a reset line** so tyutool can auto-reset via DTR/RTS. Log baud is 115200 (not the 1500000 flash baud).

## Wiring

- Sensor on **UART1** (header GPIO0/1 = TX1/RX1), direction control on **P22**; log/flash on UART0.
- Sensor power **5V**, RS485 module VCC **3.3V**, **common ground**; TXD/RXD wired **same-name** (not crossed).
- Poll frame `01 03 00 0B 00 03 74 09` → 11-byte reply (temp×10 / moisture×10 / EC×100), CRC-16/MODBUS.

## Data points

| DP  | code | dir | notes |
| --- | ---- | --- | ----- |
| 5   | temp_current | ↑ | ×10 °C (standard DP5) |
| 101 | soil_humidity | ↑ | integer % |
| 102 | soil_ec | ↑ | ×1000 mS/cm |
| 15  | battery_percentage | ↑ | integer % (USB-powered demo, currently mocked 100) |
| 120 | pet_mood | ↓ | happy/thirsty/cold/dark/sick/sleep — cloud-driven |
| 150 | growth_stage | ↓ | cloud-driven |
| 140 | diagnose_result | ↓ | care tip string — cloud-driven |

- **Low power**: report only when a reading crosses its deadband (0.2 °C / 1% / 0.02 mS/cm) or on the 5-min heartbeat.
- **Local self-assessment**: offline, the device picks a mood sprite and a Chinese care tip from live readings, no cloud needed.
