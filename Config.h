#pragma once
// Blister device configuration
// Target: LILYGO T5 2.13" e-Paper (ESP32 + SSD1680/DEPG0213BN 122x250)
// USB: CH9102, Board: "ESP32 Dev Module"
#ifdef ARDUINO
#include <Arduino.h>
#else
#include <cstdint>
#endif

// --- deep sleep ---
static const uint32_t SLEEP_DURATION_MS = 24ULL * 60 * 60 * 1000; // 24h
static const bool     SLEEP_GPIO_WAKE = true;

// --- default times (overridden by setup / RTC) ---
static const int DEFAULT_WAKEUP_HOUR = 0; // auto-update at midnight
static const int DEFAULT_WAKEUP_MIN  = 0;
static const int DEFAULT_TIME_HOUR   = 12;
static const int DEFAULT_TIME_MIN    = 0;

// --- button: T5 Button 1 (GPIO39, active low, board pull-up) ---
static const int  LONG_PRESS_MS = 4000;
static const int  BTN_PIN = 39;
static const bool BTN_ACTIVE_LOW = true;
static const uint32_t POST_INTERACTION_SLEEP_MS = 5000;
static const uint32_t MENU_IDLE_SLEEP_MS = 15000;
static const uint32_t BTN_DEBOUNCE_MS = 30;

// --- blister layout: 7x3 minus center -> 20 pills ---
static const int PILL_COUNT = 20;
static const int BLISTER_COLS = 7;
static const int BLISTER_ROWS = 3;
static const int CENTER_SKIP_ROW = 1;
static const int CENTER_SKIP_COL = 3;

// --- e-ink: SSD1680 DEPG0213BN, native portrait 128x250 (122 visible) ---
// visible = landscape 250x122 after rotation; +180° from previous 90 → 270
static const int EPD_WIDTH = 250;
static const int EPD_HEIGHT = 122;
static const int EPD_NATIVE_WIDTH = 128;
static const int EPD_NATIVE_HEIGHT = 250;
static const int EPD_VISIBLE_WIDTH = 122; // WIDTH_VISIBLE along native X
static const int EPD_ROTATION = 270;
static const uint8_t EPD_UPDATE_SEQ = 0xF7;         // full Mode 1 (occasional clean-up)
static const uint8_t EPD_UPDATE_SEQ_PARTIAL = 0xCC; // differential partial, no white flash

// LilyGO T5 pin map (official)
static const int EPD_SCK  = 18;
static const int EPD_MOSI = 23;
static const int EPD_MISO = -1; // not connected
static const int EPD_DC   = 17;
static const int EPD_CS   = 5;
static const int EPD_RST  = 16;
static const int EPD_BUSY = 4;
static const int EPD_PWR  = 12; // panel power enable (T5 V2.4); harmless if unused

static const bool EPD_CS_PER_BYTE = false;           // real HW block transfer
static const uint32_t EPD_BUSY_TIMEOUT_MS = 15000;
static const bool EPD_WAIT_BEFORE_UPDATE = true;
static const bool EPD_WAIT_AFTER_UPDATE  = true;
static const bool EPD_DEBUG = true;

// DEPG0213BN (GxEPD2_213_BN) uses gate count 0x0127; 250-line panels use 0x00F9
static const uint8_t EPD_GATE_HIGH = 0x27;
static const uint8_t EPD_GATE_LOW  = 0x01;

static const int PILL_W = 10;
static const int PILL_H = 14;
static const int PILL_GAP = 2;
static const int PILL_MARGIN = 6;
static const int PILL_RADIUS = 3;
static const int PILL_OUTLINE = 3; // stroke thickness for empty (outlined) pills
