# Blister

A battery-powered ESP32 device with an e-ink display that simulates a 20-pill
blister pack. One pill is "consumed" (filled → outlined) each day after a
configurable wakeup hour, so the display doubles as a low-power medication
reminder / day counter.

The firmware is written in **MicroPython** and uses a hardware abstraction
layer so the same application logic runs on real ESP32-S3/C3 hardware, on a
Waveshare e-paper module, or in the Wokwi simulator.

## Features

- Ultra-low-power design: stays in deep sleep most of the time, wakes on a
  button press (RTC GPIO wake) or on a 24-hour RTC timer.
- Daily automatic decrement: once per day, at/after the configured wakeup
  hour, one filled pill becomes outlined.
- Manual control with a single button:
  - **Short press** in normal mode → manually consume one pill.
  - **Long press on wake** (or in normal mode) → enter wakeup-time setup.
- Wakeup-time setup screen: big LCD-style `HH:00` digits; short press adds
  one hour (cycles 0–23), long press saves and exits.
- Periodic time sync over WiFi/NTP (default every 3 months; `0` = every wake).
- Persistent state stored in ESP32 RTC backup memory, so it survives deep
  sleep.
- Automatic rollover: when all 20 pills are outlined, the next decrement
  resets to 19 filled + 1 outlined.

## Blister layout

Pills are arranged in a **7 wide × 3 tall** grid with the center slot
skipped and numbered column by column (top to bottom, then the next
column):

```
A D G J L O R
B E H   M P S
C F I K N Q T
```

That gives `7 × 3 − 1 = 20` pill positions. A **filled** rounded rectangle
means the pill is still active; an **outlined** one means it has been used.

## Project layout

```
blister/
├── main.py                # Firmware entry point; wires up hardware and runs the state machine
├── blister.py             # Blister state logic (pills, day tracking, sync interval)
├── config.py              # User configuration (WiFi, pins, timing, layout, platform)
├── hardware.py            # Interfaces (Button, Display, TimeSource, Storage, Power) + factory
├── hardware_generic.py    # Generic fallback implementations (file storage, no-op display)
├── hardware_esp32c3.py    # ESP32-C3/S3 backend (RTC memory, WiFi/NTP, deep-sleep GPIO wake)
├── hardware_waveshare.py  # SSD1680 2.9" 296x128 e-paper display driver
├── hardware_wokwi.py      # Wokwi backend (simulated clock, file storage, no-op sleep)
├── display.py             # Legacy display driver (kept for reference; not used)
├── diagram.json           # Wokwi simulator wiring diagram
└── blister.zip            # Snapshot of the firmware sources for flashing/deployment
```

## Hardware abstraction

`hardware.py` defines the interfaces the application uses:

| Interface | Purpose |
|-----------|---------|
| `Button` | Read button state, wait for release |
| `Display` | Render blister / wakeup time, clear and show |
| `TimeSource` | Sync time (NTP), get current time |
| `Storage` | Persistent save/load of blister state (survives deep sleep) |
| `Power` | Deep sleep, GPIO wake configuration, reset / wake reason |

A `HardwareFactory` provides the concrete implementations. `main.py` selects
the factory based on `HARDWARE_PLATFORM` in `config.py`:

| `HARDWARE_PLATFORM` | Backend | Display | State storage |
|---------------------|---------|---------|---------------|
| `"wokwi"` (default) | Wokwi simulation | SSD1680 e-paper | file (`blister_state.dat`) |
| `"esp32s3"` | ESP32-S3 | SSD1680 e-paper | RTC backup memory |
| `"waveshare"` | ESP32 + Waveshare | SSD1680 e-paper | RTC backup memory |
| `"esp32c3"` | ESP32-C3 | no-op (generic) | RTC backup memory |
| `"generic"` | generic MicroPython | no-op | file (`blister_state.dat`) |

## Configuration

All user-specific settings live in `config.py`:

```python
WIFI_SSID = "YOUR_WIFI_SSID"
WIFI_PASSWORD = "YOUR_WLAN_PASSWORD"

DEFAULT_WAKEUP_HOUR = 6      # 0-23; daily change hour
SYNC_INTERVAL_MONTHS = 3     # 0 = sync on every wake
NTP_SERVER = "pool.ntp.org"
NTP_PORT = 123

SLEEP_DURATION_MS = 24 * 60 * 60 * 1000   # 24 h deep sleep
SLEEP_GPIO_WAKE = True                    # wake on button press
LONG_PRESS_MS = 2500                      # long-press threshold
BTN_PIN = 6                               # active low with pull-up
BTN_ACTIVE_LOW = True

PILL_COUNT = 20
BLISTER_COLS = 7
BLISTER_ROWS = 3
CENTER_SKIP_ROW = 1
CENTER_SKIP_COL = 3

HARDWARE_PLATFORM = "wokwi"   # "wokwi" | "esp32s3" | "esp32c3" | "waveshare" | "generic"
```

### E-paper pins and options

The Waveshare driver reads these from `config.py`:

```python
EPD_WIDTH = 296                # visible (landscape) width
EPD_HEIGHT = 128               # visible (landscape) height
EPD_NATIVE_WIDTH = 128         # controller RAM width (portrait)
EPD_NATIVE_HEIGHT = 296        # controller RAM height (portrait)
EPD_ROTATION = 90              # visible -> native RAM rotation (0/90/180/270)
EPD_UPDATE_SEQ = 0xC0          # 0xC0 = Wokwi immediate, 0xF7 = real SSD1680

EPD_SPI_BUS = 1                # ESP32-S3/C3 FSPI/SPI2
EPD_SCK = 12
EPD_MOSI = 11
EPD_MISO = 13
EPD_DC = 9
EPD_CS = 10
EPD_RST = 8
EPD_BUSY = 7

EPD_CS_PER_BYTE = True         # Wokwi ws29v2 chip needs one CS pulse per byte
EPD_BUSY_TIMEOUT_MS = 15000
EPD_WAIT_AFTER_UPDATE = False  # Wokwi: keep the button loop responsive
EPD_DEBUG = True               # print refresh timing / BUSY timeouts
```

The driver targets SSD1680 controllers over 4 MHz SPI, with a 5×7 font
scaled up for the `HH:00` setup screen and dynamically sized pills to fit
the grid.

> **Wokwi note:** `board-epaper-2in9` is implemented by the ws29v2 custom
> chip. That chip has a one-byte SPI buffer and does not re-arm while CS
> stays low, so it only latches the first byte of a block write. The
> Waveshare reference driver pulses CS for every byte, and this driver does
> the same when `EPD_CS_PER_BYTE = True`. On a real SSD1680 panel you can
> set it to `False` for faster block writes.

## Persistent state

On ESP32-C3/S3, state is stored in 9 bytes of RTC backup memory:

| Bytes | Content |
|-------|---------|
| 0–2 | Pill bitmask (20 bits, LSB first) |
| 3 | Setup mode (`0` none, `1` wakeup, `2` pill) |
| 4–6 | Last decrement day (`YYYYMMDD`) |
| 7 | Wakeup hour (`0`–`23`) |
| 8 | Last sync month (`year × 12 + month`) |

The generic/Wokwi platforms use an equivalent 9-byte file,
`blister_state.dat`.

## Building and flashing

1. Install MicroPython on your ESP32-S3 (or ESP32-C3).
2. In `config.py`, set `WIFI_SSID` / `WIFI_PASSWORD`.
3. Set `HARDWARE_PLATFORM` to `"esp32s3"` (or `"esp32c3"`) and adjust the
   pins for your board.
4. Copy the `.py` files to the device (e.g. with `rshell`, `ampy`, or
   WebREPL).
5. Reset the device. It renders the blister, enters interactive mode, and
   then returns to deep sleep.

On real SSD1680 hardware use `EPD_UPDATE_SEQ = 0xF7`; on Wokwi keep `0xC0`.

## Running in the Wokwi simulator

`diagram.json` contains a ready-to-run Wokwi diagram using an
ESP32-S3-DevKitC-1 and a 2.9" e-paper module:

| ESP32-S3-DevKitC-1 | e-Paper module / button | Note |
|--------------------|-------------------------|------|
| `3V3.1` | `VCC` | power |
| `GND.1` | `GND` | ground |
| `11` | `DIN` | SPI MOSI |
| `12` | `CLK` | SPI clock |
| `10` | `CS` | chip select |
| `9` | `DC` | data/command |
| `8` | `RST` | reset |
| `7` | `BUSY` | busy input |
| `6` | button terminal 1 | active-low button |
| `GND.2` | button terminal 2 | button to ground |

Keep `HARDWARE_PLATFORM = "wokwi"`. The serial monitor prints startup,
short-press and long-press events, plus one `[epd] show: … ms` line per
refresh so you can see how long a panel update takes.

## Power consumption

- Deep sleep: ~10–20 µA (ESP32-S3/C3) plus display sleep current.
- Active wake: ~50–100 mA for ~2–5 s (WiFi + NTP + display refresh).
- With a 3-month sync interval and one daily wake: roughly 2–5 years on a
  2000 mAh LiFePO₄ cell.

These are estimates; actual life depends on the panel, regulator, and
battery characteristics.
