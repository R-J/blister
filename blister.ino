// Blister firmware - Arduino/C++ port
// LILYGO T5 2.13" (ESP32 + SSD1680) + button on GPIO39.
// No WiFi: clock and auto-update time are set via button menu.
#include <Arduino.h>
#include <time.h>
#include <esp_sleep.h>
#include "Config.h"
#include "Blister.h"
#include "Storage.h"
#include "Display.h"
#include "Button.h"

static Storage storage;
static DisplaySSD1680 display(EPD_WIDTH, EPD_HEIGHT);
static Blister blisterState;
static Button button;

static bool isKeyWake() {
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    if (cause == ESP_SLEEP_WAKEUP_UNDEFINED) return false;
    if (cause == ESP_SLEEP_WAKEUP_TIMER) return false;
    delay(10);
    return button.isPressed();
}

static void getNow(struct tm &out) {
    time_t now = time(nullptr);
    if (now < 1600000000) {
        // clock not set / lost: use last stored wall time as a placeholder
        out.tm_year = 2026 - 1900;
        out.tm_mon = 0;
        out.tm_mday = 1;
        out.tm_hour = blisterState.time_hour;
        out.tm_min = blisterState.time_min;
        out.tm_sec = 0;
        out.tm_wday = 3;
    } else {
        localtime_r(&now, &out);
    }
}

static void applyStoredClock() {
    if (!blisterState.time_valid) return;
    struct tm t {};
    t.tm_year = 2026 - 1900;
    t.tm_mon = 0;
    t.tm_mday = 1;
    t.tm_hour = blisterState.time_hour;
    t.tm_min = blisterState.time_min;
    t.tm_sec = 0;
    t.tm_isdst = 0;
    // Only seed if RTC clock looks unset; otherwise RTC already runs.
    if (time(nullptr) < 1600000000) {
        time_t epoch = mktime(&t);
        if (epoch > 0) {
            struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
            settimeofday(&tv, nullptr);
            Serial.printf("[time] restored %02d:%02d from storage\n",
                          blisterState.time_hour, blisterState.time_min);
        }
    }
}

static void persistClockFromRtc() {
    time_t now = time(nullptr);
    if (now < 1600000000) return;
    struct tm t;
    localtime_r(&now, &t);
    blisterState.time_hour = t.tm_hour;
    blisterState.time_min = t.tm_min;
    blisterState.time_valid = true;
}

static void enterDeepSleep() {
    persistClockFromRtc();
    storage.save(blisterState);
    Serial.printf("[power] deep sleep %u ms\n", (unsigned)SLEEP_DURATION_MS);
    display.sleep();
    if (SLEEP_GPIO_WAKE) {
        esp_sleep_enable_ext0_wakeup((gpio_num_t)BTN_PIN, 0);
    }
    esp_sleep_enable_timer_wakeup((uint64_t)SLEEP_DURATION_MS * 1000ULL);
    esp_deep_sleep_start();
}

// --- button helpers -------------------------------------------------------

// Waits for one short or long press (or idle timeout).
// Returns: 0 = short, 1 = long, 2 = timeout.
// longMs: hold duration for long press. idleMs: give up after this much silence.
static int waitPress(uint32_t longMs, uint32_t idleMs) {
    uint32_t idleStart = millis();
    bool holdActive = false;
    uint32_t holdStart = 0;
    while (true) {
        bool pressed = button.isPressed();
        uint32_t now = millis();
        if (pressed && !holdActive) {
            holdActive = true;
            holdStart = now;
            idleStart = now;
        }
        if (holdActive) {
            uint32_t held = now - holdStart;
            if (pressed && held >= longMs) {
                button.waitForRelease(5000);
                return 1;
            }
            if (!pressed) {
                if (held < longMs) return 0;
                holdActive = false;
                idleStart = now;
                return 0;
            }
        }
        if (idleMs && (now - idleStart) >= idleMs) {
            return 2;
        }
        delay(10);
    }
}

// --- setup screens --------------------------------------------------------

static void runClockSetup() {
    Serial.println("[setup] clock HH:MM");
    button.waitForRelease();
    int h = blisterState.time_hour;
    int m = blisterState.time_min;
    bool editMin = false;
    display.renderTime(h, m, editMin, "ZEIT");
    display.show();

    while (true) {
        int r = waitPress(LONG_PRESS_MS, MENU_IDLE_SLEEP_MS);
        if (r == 2) {
            Serial.println("[setup] clock idle timeout");
            return;
        }
        if (r == 0) {
            if (!editMin) {
                h = (h + 1) % 24;
            } else {
                m = (m + 1) % 60;
            }
            display.renderTime(h, m, editMin, "ZEIT");
            display.show();
        } else if (r == 1) {
            if (!editMin) {
                editMin = true;
                display.renderTime(h, m, editMin, "ZEIT");
                display.show();
            } else {
                blisterState.setClock(h, m);
                // push into system clock if currently unset
                struct tm t {};
                t.tm_year = 2026 - 1900; t.tm_mon = 0; t.tm_mday = 1;
                t.tm_hour = h; t.tm_min = m; t.tm_sec = 0; t.tm_isdst = 0;
                if (time(nullptr) < 1600000000) {
                    time_t epoch = mktime(&t);
                    if (epoch > 0) {
                        struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
                        settimeofday(&tv, nullptr);
                    }
                }
                storage.save(blisterState);
                Serial.printf("[setup] clock saved %02d:%02d\n", h, m);
                return;
            }
        }
    }
}

static void runAutoSetup() {
    Serial.println("[setup] auto time HH:MM");
    button.waitForRelease();
    int h = blisterState.auto_hour;
    int m = blisterState.auto_min;
    bool editMin = false;
    display.renderTime(h, m, editMin, "AUTO");
    display.show();

    while (true) {
        int r = waitPress(LONG_PRESS_MS, MENU_IDLE_SLEEP_MS);
        if (r == 2) {
            Serial.println("[setup] auto idle timeout");
            return;
        }
        if (r == 0) {
            if (!editMin) h = (h + 1) % 24;
            else m = (m + 1) % 60;
            display.renderTime(h, m, editMin, "AUTO");
            display.show();
        } else if (r == 1) {
            if (!editMin) {
                editMin = true;
                display.renderTime(h, m, editMin, "AUTO");
                display.show();
            } else {
                blisterState.setAutoTime(h, m);
                storage.save(blisterState);
                Serial.printf("[setup] auto saved %02d:%02d\n", h, m);
                return;
            }
        }
    }
}

// Menu: short = next item, long = select. Idle -> exit.
static void runMenu() {
    Serial.println("[menu] open");
    button.waitForRelease();
    int sel = 0;
    display.renderMenu(sel);
    display.show();

    while (true) {
        int r = waitPress(LONG_PRESS_MS, MENU_IDLE_SLEEP_MS);
        if (r == 2) {
            Serial.println("[menu] idle timeout");
            return;
        }
        if (r == 0) {
            sel = (sel + 1) % 3;
            display.renderMenu(sel);
            display.show();
        } else if (r == 1) {
            if (sel == 0) {
                runClockSetup();
            } else if (sel == 1) {
                runAutoSetup();
            } else {
                // skip one day -> empty blister, advance date
                blisterState.skipDay();
                storage.save(blisterState);
                Serial.printf("[menu] skip day -> last_day=%d pills=%d\n",
                              blisterState.last_day, blisterState.countFilled());
                display.renderBlister(blisterState);
                display.show();
                return;
            }
            // back to menu after sub-setup
            display.renderMenu(sel);
            display.show();
        }
    }
}

// --- main -----------------------------------------------------------------

static void runNormalMode() {
    while (true) {
        int r = waitPress(LONG_PRESS_MS, POST_INTERACTION_SLEEP_MS);
        if (r == 2) {
            Serial.println("[blister] idle timeout, going to sleep");
            return;
        }
        if (r == 0) {
            blisterState.decrement();
            Serial.printf("[blister] short press, pills left: %d\n", blisterState.countFilled());
            storage.save(blisterState);
            display.renderBlister(blisterState);
            display.show();
        } else if (r == 1) {
            Serial.println("[blister] long press: menu");
            runMenu();
            display.renderBlister(blisterState);
            display.show();
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.printf("[blister] starting, platform: esp32 lilygo-t5-2.13 (C++)\n");
    display.begin();
    button = Button(BTN_PIN, BTN_ACTIVE_LOW);

    storage.loadBlister(blisterState);
    applyStoredClock();

    // first boot or lost clock -> force time setup
    if (!blisterState.time_valid || time(nullptr) < 1600000000) {
        // if RTC already has a valid time (set previously), accept it
        if (time(nullptr) >= 1600000000) {
            persistClockFromRtc();
            storage.save(blisterState);
        } else {
            Serial.println("[blister] clock unset -> time setup");
            runClockSetup();
            blisterState.setup_mode = Blister::SETUP_NONE;
            storage.save(blisterState);
        }
    }

    struct tm now;
    getNow(now);

    // keep stored wall-clock in sync for next cold boot
    persistClockFromRtc();
    if (blisterState.last_day == 0) blisterState.last_day = blisterState.day(now);

    if (blisterState.shouldDecrement(now)) {
        blisterState.decrement();
        blisterState.last_day = blisterState.day(now);
        storage.save(blisterState);
        Serial.println("[blister] daily auto decrement");
    }

    // button held since wake: short -> pill, long -> menu
    if (isKeyWake()) {
        uint32_t wakeStart = millis();
        bool still = true;
        while ((millis() - wakeStart) < (uint32_t)LONG_PRESS_MS) {
            if (!button.isPressed()) { still = false; break; }
            delay(10);
        }
        if (still) {
            runMenu();
        } else {
            blisterState.decrement();
            storage.save(blisterState);
        }
        display.renderBlister(blisterState);
        display.show();
        // fall through into normal mode for further input
    }

    display.renderBlister(blisterState);
    display.show();

    runNormalMode();

    display.renderBlister(blisterState);
    display.show();
    enterDeepSleep();
}

void loop() {
    // never reached - setup handles deep sleep
}
