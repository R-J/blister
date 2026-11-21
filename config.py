"""Blister device configuration.

Everything user specific / hardware specific for the blister device lives
here.  The WLAN credentials are kept in this extra configuration file
(deliberately separated from the firmware source) so they can be edited
without touching any code file.

The defaults below are set up for the Wokwi simulation (ESP32-S3-DevKitC-1 +
2.9" e-Paper module + push button), see diagram.json.  For real hardware
change ``HARDWARE_PLATFORM``, the WLAN credentials and - if needed - the
display geometry / pins.

Hardware assumptions (tune to your board):

  - ESP32-S3 (or another ESP32 variant with RTC capable GPIOs)
  - battery powered
  - e-ink display attached over SPI
  - button on an RTC capable GPIO, active low, internal pull up
"""

# --- WLAN / NTP -------------------------------------------------------------
# "Wokwi-GUEST" is the virtual access point provided by wokwi.com.
# Replace both values with your real network before flashing real hardware.
WIFI_SSID = "Wokwi-GUEST"
WIFI_PASSWORD = ""

NTP_SERVER = "pool.ntp.org"  # NTP server hostname
NTP_PORT = 123               # NTP server port

# --- deep sleep behaviour ---------------------------------------------------
SLEEP_DURATION_MS = 24 * 60 * 60 * 1000  # deep sleep for 24 hours (ms)
SLEEP_GPIO_WAKE = True  # wake on button press

# --- wakeup time (configurable via long-press setup) -----------------------
DEFAULT_WAKEUP_HOUR = 6  # full hour, 0-23, when display changes daily

# --- time sync --------------------------------------------------------------
SYNC_INTERVAL_MONTHS = 3  # months between NTP syncs (0 = every wake)

# --- button / setup mode ---------------------------------------------------
LONG_PRESS_MS = 2500  # how long the button must be held to count as "long"
BTN_PIN = 6  # GPIO wired to GND in diagram.json
BTN_ACTIVE_LOW = True

# How long to stay awake (and polling the button) after the last
# interaction before going back to deep sleep.  This gives the user time
# to press again without going through a full wake cycle.
POST_INTERACTION_SLEEP_MS = 5000

# --- blister layout: 7 wide x 3 tall grid, center slot skipped -> 20 pills ---
# Pills are numbered column by column (top to bottom, then next column):
#   A D G J L O R
#   B E H   M P S
#   C F I K N Q T
PILL_COUNT = 20
BLISTER_COLS = 7
BLISTER_ROWS = 3
CENTER_SKIP_ROW = 1
CENTER_SKIP_COL = 3

# --- e-ink display ---------------------------------------------------------
# Wokwi's board-epaper-2in9 simulates a 2.9" SSD1680 panel.  Its controller
# RAM is 128 x 296 (portrait); the module is used in landscape (296 x 128).
# The driver draws in the visible (landscape) geometry and rotates the
# buffer into the native controller RAM before sending it.
EPD_WIDTH = 296            # visible width
EPD_HEIGHT = 128           # visible height
EPD_NATIVE_WIDTH = 128     # controller RAM width (portrait)
EPD_NATIVE_HEIGHT = 296    # controller RAM height (portrait)
EPD_ROTATION = 90          # rotate visible -> native RAM (0/90/180/270)

# Display update sequence sent with command 0x22.
#   0xF7 = full refresh (real SSD1680 hardware)
#   0xC0 = immediate refresh (what the Wokwi e-paper chip uses)
EPD_UPDATE_SEQ = 0xC0

EPD_SPI_BUS = 1            # ESP32-S3/C3: 1 = FSPI/SPI2 (pins 11/12/13)
EPD_SCK = 12
EPD_MOSI = 11
EPD_MISO = 13              # not connected on the e-paper module
EPD_DC = 9
EPD_CS = 10
EPD_RST = 8
EPD_BUSY = 7

# Wokwi's ws29v2 e-paper chip only latches one byte per CS pulse, so keep
# this True in the simulator.  Real SSD1680 panels accept block writes with
# CS held low; set it to False there for a faster refresh.
EPD_CS_PER_BYTE = True
EPD_BUSY_TIMEOUT_MS = 15000
# Both waits are False for Wokwi so the button loop stays responsive.
# On real hardware you can set these to True if you need to wait for
# the panel's BUSY pin before the next refresh.
EPD_WAIT_BEFORE_UPDATE = False
EPD_WAIT_AFTER_UPDATE = False
EPD_DEBUG = True           # print refresh timing / BUSY timeouts

PILL_W = 10
PILL_H = 14
PILL_GAP = 2
PILL_MARGIN = 6
PILL_RADIUS = 3

# --- Wokwi simulated clock -------------------------------------------------
# (year, month, day, weekday, hour, minute, second, subsecond)
# 12:00 is after DEFAULT_WAKEUP_HOUR, so the daily logic can be exercised.
WOKWI_RTC_START = (2026, 1, 1, 3, 12, 0, 0, 0)

# --- hardware selection ----------------------------------------------------
# Options:
#   "wokwi"             - ESP32-S3 + Wokwi e-paper, simulated clock, file storage
#   "esp32s3"           - real ESP32-S3 + Waveshare/SSD1680 e-paper
#   "esp32c3"           - ESP32-C3 + generic (no-op) display
#   "waveshare"         - real ESP32 + Waveshare/SSD1680 e-paper
#   "generic"           - generic fallback (file storage, no display)
HARDWARE_PLATFORM = "wokwi"
