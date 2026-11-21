# Blister — C++ (Arduino) port

A battery-powered ESP32 device with an e-ink display that simulates a 20-pill
blister pack. One pill is "consumed" (filled → outlined) each day after a
configurable wakeup hour, so the display doubles as a low-power medication
reminder / day counter.

This branch is the **Arduino/C++ port** (ESP32-S3, `arduino-cli` + `esp32` core).
The original MicroPython version lives on the `micropython` branch.

## Features

- Ultra-low-power: deep sleep most of the time, wakes on button (RTC GPIO) or 24 h timer.
- Daily decrement once per day at/after `DEFAULT_WAKEUP_HOUR`.
- Single button:
  - Short press → consume one pill.
  - Long press (≥2.5 s) on wake or in normal mode → enter wakeup-time setup.
- Wakeup-time setup: big `HH:00` digits; short press +1 h (0–23), long press save & exit.
- Periodic NTP sync (default every 3 months; `0` = every wake).
- State in RTC slow memory (`RTC_DATA_ATTR`, survives deep sleep).
- Rollover: when all outlined, next decrement resets to 19 filled + 1 outlined.
- After any interaction, 5 s idle timeout before going back to deep sleep (keeps device responsive, avoids rapid wake/sleep).

## Blister layout

7 wide × 3 tall, center slot skipped, column-major A–T:

```
A D G J L O R
B E H   M P S
C F I K N Q T
```

`7*3-1 = 20` positions. Filled = active, outlined = used.

## Project layout (cpp branch)

```
blister/
├── blister.ino   # Arduino sketch entry (setup/loop, state machine)
├── Config.h      # WiFi, pins, timing, geometry, platform
├── Blister.h/.cpp# Blister logic (pill state, day/month, decrement)
├── Display.h/.cpp# SSD1680 2.9" 296x128 driver (per-byte CS for Wokwi)
├── Storage.h/.cpp# RTC_DATA_ATTR persistence (10-byte layout)
├── Button.h      # GPIO6 active-low button
├── diagram.json  # Wokwi wiring (ESP32-S3-DevKitC-1 + epaper 2.9" + button)
└── README.md
```

## Configuration

Edit `Config.h`:

```cpp
static const char WIFI_SSID[] = "YOUR_WIFI_SSID";
static const char WIFI_PASSWORD[] = "YOUR_PASSWORD";
static const char NTP_SERVER[] = "pool.ntp.org";

static const int DEFAULT_WAKEUP_HOUR = 6;
static const int SYNC_INTERVAL_MONTHS = 3;

// E-paper pins + options
static const int EPD_WIDTH = 296, EPD_HEIGHT = 128;
static const int EPD_NATIVE_WIDTH = 128, EPD_NATIVE_HEIGHT = 296;
static const int EPD_ROTATION = 90;
static const uint8_t EPD_UPDATE_SEQ = 0xC0; // 0xC0 Wokwi, 0xF7 real HW
static const int EPD_SCK=12, EPD_MOSI=11, EPD_MISO=13, EPD_DC=9, EPD_CS=10, EPD_RST=8, EPD_BUSY=7;
static const bool EPD_CS_PER_BYTE = true;   // Wokwi ws29v2 needs one CS pulse per byte
static const bool EPD_WAIT_BEFORE_UPDATE = false;
static const bool EPD_WAIT_AFTER_UPDATE  = false;
```

On real SSD1680 hardware set `EPD_UPDATE_SEQ = 0xF7` and `EPD_CS_PER_BYTE = false` for faster block writes.

> **Wokwi note:** `board-epaper-2in9` uses the `ws29v2` custom chip with a 1-byte SPI buffer that does not re-arm while CS is low — only the first byte of a block write is latched. The driver pulses CS per byte when `EPD_CS_PER_BYTE` is true (like the Waveshare reference `SpiTransfer`).

## Persistent state (RTC)

10 bytes in `RTC_DATA_ATTR`:

| Bytes | Content |
|-------|---------|
| 0–2 | Pill bitmask (20 bits) |
| 3 | Setup mode (0 none, 1 wakeup) |
| 4–6 | Last day YYYYMMDD split |
| 7 | Wakeup hour 0–23 |
| 8–9 | Last sync month `year*12+month` |

## Building and flashing (minimal dependencies)

Install only `arduino-cli` (no full IDE):

```bash
# install arduino-cli
curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | sh
sudo mv bin/arduino-cli /usr/local/bin/

arduino-cli config init
arduino-cli core update-index
arduino-cli core install esp32:esp32   # Espressif ESP32 core (includes S3)

# compile for ESP32-S3 DevKitC-1
arduino-cli compile --fqbn esp32:esp32:esp32s3 --build-property build.partitions=huge_app .

# flash (adjust port)
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32s3 .

# monitor
arduino-cli monitor -p /dev/ttyUSB0 -c baudrate=115200
```

No external libraries required — the SSD1680 driver is included.

## Host tests (no hardware)

Blister logic is pure C++ and can be unit-tested natively:

```bash
g++ -std=c++17 -I. -DUNIT_TEST Blister.cpp test_blister.cpp -o /tmp/test_blister && /tmp/test_blister
```

## Wokwi simulator

`diagram.json` wires:

| ESP32-S3 | e-Paper / button |
|----------|------------------|
| 3V3.1 | VCC |
| GND.1 | GND |
| 11 | DIN (MOSI) |
| 12 | CLK |
| 10 | CS |
| 9  | DC |
| 8  | RST |
| 7  | BUSY |
| 6  | button → GND |

Import `diagram.json` + sketch files into wokwi.com (ESP32-S3-DevKitC-1). Serial prints startup, button, and `[epd] show: N ms` lines.

## Power

- Deep sleep ~10–20 µA + display sleep
- Active ~50–100 mA for 2–5 s
- ~2–5 years on 2000 mAh LiFePO₄ at daily wake + 3-month sync (estimate)
