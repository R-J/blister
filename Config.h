#pragma once
// Blister device configuration (ported from config.py)
// Wokwi wiring: ESP32-S3-DevKitC-1 + 2.9" SSD1680 296x128 + button on GPIO6
#include <Arduino.h>

// --- WLAN / NTP ---
static const char WIFI_SSID[] = "Wokwi-GUEST";
static const char WIFI_PASSWORD[] = "";
static const char NTP_SERVER[] = "pool.ntp.org";
static const int  NTP_PORT = 123;

// --- deep sleep ---
static const uint32_t SLEEP_DURATION_MS = 24ULL * 60 * 60 * 1000; // 24h
static const bool     SLEEP_GPIO_WAKE = true;

// --- wakeup time ---
static const int DEFAULT_WAKEUP_HOUR = 6; // 0-23
static const int SYNC_INTERVAL_MONTHS = 3; // 0 = every wake

// --- button ---
static const int  LONG_PRESS_MS = 2500;
static const int  BTN_PIN = 6;
static const bool BTN_ACTIVE_LOW = true;
static const uint32_t POST_INTERACTION_SLEEP_MS = 5000;

// --- blister layout: 7x3 minus center -> 20 pills ---
static const int PILL_COUNT = 20;
static const int BLISTER_COLS = 7;
static const int BLISTER_ROWS = 3;
static const int CENTER_SKIP_ROW = 1;
static const int CENTER_SKIP_COL = 3;

// --- e-ink display (SSD1680, Wokwi board-epaper-2in9) ---
// visible = landscape 296x128, native = portrait 128x296, rotation 90
static const int EPD_WIDTH = 296;
static const int EPD_HEIGHT = 128;
static const int EPD_NATIVE_WIDTH = 128;
static const int EPD_NATIVE_HEIGHT = 296;
static const int EPD_ROTATION = 90;
static const uint8_t EPD_UPDATE_SEQ = 0xC0; // 0xC0 Wokwi, 0xF7 real HW

static const int EPD_SPI_BUS = 1; // FSPI/SPI2 on S3
static const int EPD_SCK  = 12;
static const int EPD_MOSI = 11;
static const int EPD_MISO = 13;
static const int EPD_DC   = 9;
static const int EPD_CS   = 10;
static const int EPD_RST  = 8;
static const int EPD_BUSY = 7;

static const bool EPD_CS_PER_BYTE = true;            // Wokwi ws29v2 needs it
static const uint32_t EPD_BUSY_TIMEOUT_MS = 15000;
static const bool EPD_WAIT_BEFORE_UPDATE = false;
static const bool EPD_WAIT_AFTER_UPDATE  = false;
static const bool EPD_DEBUG = true;

static const int PILL_W = 10; // legacy (actual size computed dynamically)
static const int PILL_H = 14;
static const int PILL_GAP = 2;
static const int PILL_MARGIN = 6;
static const int PILL_RADIUS = 3;
