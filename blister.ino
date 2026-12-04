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

// Events captured while the e-paper is BUSY (so presses are never lost).
static volatile int  g_queuedShort = 0;
static volatile bool g_queuedLong  = false;
static bool g_pollLastPressed = false;
static uint32_t g_pollPressStart = 0;
static bool g_pollLongFired = false;

static void pollButtonDuringBusy() {
    bool pressed = button.isPressed();
    uint32_t now = millis();
    if (pressed && !g_pollLastPressed) {
        g_pollPressStart = now;
        g_pollLongFired = false;
    }
    if (pressed && !g_pollLongFired && (now - g_pollPressStart) >= (uint32_t)LONG_PRESS_MS) {
        g_queuedLong = true;
        g_pollLongFired = true;
    }
    if (!pressed && g_pollLastPressed) {
        uint32_t held = now - g_pollPressStart;
        if (!g_pollLongFired && held > BTN_DEBOUNCE_MS && held < (uint32_t)LONG_PRESS_MS) {
            g_queuedShort++;
        }
        g_pollLongFired = false;
    }
    g_pollLastPressed = pressed;
}

static void flushQueuedButton() {
    g_queuedShort = 0;
    g_queuedLong = false;
    g_pollLastPressed = false;
    g_pollLongFired = false;
}

// Waits for one short or long press (or idle timeout).
// Returns: 0 = short, 1 = long, 2 = timeout.
static int waitPress(uint32_t longMs, uint32_t idleMs) {
    // consume presses that arrived during the previous display refresh
    if (g_queuedLong) { flushQueuedButton(); return 1; }
    if (g_queuedShort > 0) { flushQueuedButton(); return 0; }

    uint32_t idleStart = millis();
    bool holdActive = false;
    uint32_t holdStart = 0;
    while (true) {
        // presses queued while we were not in this loop (shouldn't happen, but safe)
        if (g_queuedLong) { flushQueuedButton(); return 1; }
        if (g_queuedShort > 0) { flushQueuedButton(); return 0; }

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
                flushQueuedButton();
                return 1;
            }
            if (!pressed) {
                if (held < longMs) {
                    flushQueuedButton();
                    return 0;
                }
                holdActive = false;
                idleStart = now;
                flushQueuedButton();
                return 0;
            }
        }
        if (idleMs && (now - idleStart) >= idleMs) {
            return 2;
        }
        delay(5);
    }
}

// --- setup screens --------------------------------------------------------

static void runClockSetup() {
    Serial.println("[setup] clock HH:MM");
    button.waitForRelease();
    flushQueuedButton();
    int h = blisterState.time_hour;
    int m = blisterState.time_min;
    bool editMin = false;
    display.renderTime(h, m, editMin, "UHRZEIT");
    display.show(true); // partial — no flash

    while (true) {
        int r = waitPress(LONG_PRESS_MS, MENU_IDLE_SLEEP_MS);
        if (r == 2) {
            Serial.println("[setup] clock idle timeout");
            return;
        }
        if (r == 0) {
            if (!editMin) h = (h + 1) % 24;
            else m = (m + 1) % 60;
            display.renderTime(h, m, editMin, "UHRZEIT");
            display.show(true);
        } else if (r == 1) {
            if (!editMin) {
                editMin = true;
                display.renderTime(h, m, editMin, "UHRZEIT");
                display.show(true);
            } else {
                blisterState.setClock(h, m);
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
                // result stays on screen (the time we just saved)
                display.renderTime(h, m, false, "UHRZEIT");
                display.show(true);
                return;
            }
        }
    }
}

static void runAutoSetup() {
    Serial.println("[setup] auto time HH:MM");
    button.waitForRelease();
    flushQueuedButton();
    int h = blisterState.auto_hour;
    int m = blisterState.auto_min;
    bool editMin = false;
    display.renderTime(h, m, editMin, "UMSTELLUNG");
    display.show(true);

    while (true) {
        int r = waitPress(LONG_PRESS_MS, MENU_IDLE_SLEEP_MS);
        if (r == 2) {
            Serial.println("[setup] auto idle timeout");
            return;
        }
        if (r == 0) {
            if (!editMin) h = (h + 1) % 24;
            else m = (m + 1) % 60;
            display.renderTime(h, m, editMin, "UMSTELLUNG");
            display.show(true);
        } else if (r == 1) {
            if (!editMin) {
                editMin = true;
                display.renderTime(h, m, editMin, "UMSTELLUNG");
                display.show(true);
            } else {
                blisterState.setAutoTime(h, m);
                storage.save(blisterState);
                Serial.printf("[setup] auto saved %02d:%02d\n", h, m);
                display.renderTime(h, m, false, "UMSTELLUNG");
                display.show(true);
                return;
            }
        }
    }
}

// Menu: short = next item, long = select. Idle -> exit.
static void runMenu() {
    Serial.println("[menu] open");
    button.waitForRelease();
    flushQueuedButton();
    int sel = 0;
    display.renderMenu(sel);
    display.show(true);

    while (true) {
        int r = waitPress(LONG_PRESS_MS, MENU_IDLE_SLEEP_MS);
        if (r == 2) {
            Serial.println("[menu] idle timeout");
            return;
        }
        if (r == 0) {
            sel = (sel + 1) % 2;
            display.renderMenu(sel);
            display.show(true);
        } else if (r == 1) {
            if (sel == 0) {
                runClockSetup();
            } else {
                runAutoSetup();
            }
            // back to menu after sub-setup
            display.renderMenu(sel);
            display.show(true);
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
            display.show(true); // immediate, no flash
        } else if (r == 1) {
            Serial.println("[blister] long press: menu");
            runMenu();
            display.renderBlister(blisterState);
            display.show(true);
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.printf("[blister] starting, platform: esp32 lilygo-t5-2.13 (C++)\n");
    display.begin();
    display.setBusyPoll(pollButtonDuringBusy);
    button = Button(BTN_PIN, BTN_ACTIVE_LOW);
    flushQueuedButton();

    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    bool coldBoot  = (cause == ESP_SLEEP_WAKEUP_UNDEFINED);
    bool timerWake = (cause == ESP_SLEEP_WAKEUP_TIMER);
    bool keyWake   = (cause == ESP_SLEEP_WAKEUP_EXT0);

    storage.loadBlister(blisterState);
    applyStoredClock();

    bool didClockSetup = false;
    // first boot or lost clock -> force time setup
    if (!blisterState.time_valid || time(nullptr) < 1600000000) {
        if (time(nullptr) >= 1600000000) {
            persistClockFromRtc();
            storage.save(blisterState);
        } else {
            Serial.println("[blister] clock unset -> time setup");
            runClockSetup();
            blisterState.setup_mode = Blister::SETUP_NONE;
            storage.save(blisterState);
            didClockSetup = true;
        }
    }

    struct tm now;
    getNow(now);

    persistClockFromRtc();
    if (blisterState.last_day == 0) blisterState.last_day = blisterState.day(now);

    // Warm wake: the panel still shows the last frame. Capture it as the
    // previous frame so the next update can be a flash-free partial refresh.
    if (!coldBoot && !didClockSetup) {
        display.renderBlister(blisterState);
        display.seedPrevious();
    }

    bool due = blisterState.shouldDecrement(now);

    // button was the wake source: short -> pill, long (>=2.5s) -> menu
    if (keyWake && !didClockSetup) {
        flushQueuedButton();
        uint32_t wakeStart = millis();
        bool still = true;
        while ((millis() - wakeStart) < (uint32_t)LONG_PRESS_MS) {
            if (!button.isPressed()) { still = false; break; }
            delay(10);
        }
        if (still) {
            // opening the menu still counts the new day's automatic dose
            if (due) {
                blisterState.decrement();
                blisterState.last_day = blisterState.day(now);
                storage.save(blisterState);
                Serial.println("[blister] daily auto decrement");
            }
            runMenu();
        } else {
            // a short press is the pill for today; do NOT also auto-decrement
            blisterState.decrement();
            blisterState.last_day = blisterState.day(now);
            storage.save(blisterState);
            Serial.println("[blister] short press -> one pill");
        }
        display.renderBlister(blisterState);
        display.show(true); // partial if the previous frame is known
    } else {
        if (due) {
            blisterState.decrement();
            blisterState.last_day = blisterState.day(now);
            storage.save(blisterState);
            Serial.println("[blister] daily auto decrement");
        }
        display.renderBlister(blisterState);
        if (timerWake) {
            display.show(false); // daily full clean-up, user is not watching
        } else {
            // partial if a valid base image exists, otherwise a full refresh
            display.show(display.hasPrevious());
        }
    }

    runNormalMode();

    display.renderBlister(blisterState);
    display.show(true);
    enterDeepSleep();
}

void loop() {
    // never reached - setup handles deep sleep
}
