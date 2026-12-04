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

// Sleep until the next "Umstellung" time so the daily dose is consumed on time.
static uint64_t usUntilNextAuto() {
    time_t now = time(nullptr);
    if (now < 1600000000) return (uint64_t)SLEEP_DURATION_MS * 1000ULL;
    struct tm t;
    localtime_r(&now, &t);
    int nowSec = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
    int autoSec = blisterState.auto_hour * 3600 + blisterState.auto_min * 60;
    int diff = autoSec - nowSec;
    bool targetToday = (diff > 0);
    if (diff <= 0) diff += 24 * 3600;
    // today's dose already taken -> aim for the following switch-over
    if (targetToday && blisterState.last_day == blisterState.day(t)) {
        diff += 24 * 3600;
    }
    if (diff < 5) diff = 5;
    return (uint64_t)diff * 1000000ULL;
}

static void enterDeepSleep() {
    persistClockFromRtc();
    storage.save(blisterState);
    uint64_t sleepUs = usUntilNextAuto();
    Serial.printf("[power] deep sleep %llu s\n",
                  (unsigned long long)(sleepUs / 1000000ULL));
    display.sleep();
    if (SLEEP_GPIO_WAKE) {
        esp_sleep_enable_ext0_wakeup((gpio_num_t)BTN_PIN, 0);
    }
    esp_sleep_enable_timer_wakeup(sleepUs);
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

// --- settings wizard ------------------------------------------------------

// Apply HH:MM to the RTC, keeping the current date (or seeding 2026-01-01).
static void applyClockToRtc(int h, int m) {
    time_t now = time(nullptr);
    struct tm t;
    if (now < 1600000000) {
        t = {};
        t.tm_year = 2026 - 1900; t.tm_mon = 0; t.tm_mday = 1;
        t.tm_isdst = 0;
    } else {
        localtime_r(&now, &t);
    }
    t.tm_hour = h; t.tm_min = m; t.tm_sec = 0;
    time_t epoch = mktime(&t);
    if (epoch > 0) {
        struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
        settimeofday(&tv, nullptr);
    }
}

// Long press in normal mode enters this directly (there is no menu).
// Short press = +1 on the current field, long press = next field.
// Order: Uhrzeit hours -> Uhrzeit minutes -> Umstellung hours -> Umstellung minutes -> save.
static void runSettingsWizard() {
    Serial.println("[setup] wizard");
    button.waitForRelease();
    flushQueuedButton();

    int h  = blisterState.time_hour;
    int m  = blisterState.time_min;
    int ah = blisterState.auto_hour;
    int am = blisterState.auto_min;
    int phase = 0; // 0=time h, 1=time m, 2=auto h, 3=auto m

    auto render = [&]() {
        if (phase < 2) display.renderTime(h, m, phase == 1, "UHRZEIT");
        else           display.renderTime(ah, am, phase == 3, "UMSTELLUNG");
        display.show(true);
    };
    render();

    while (true) {
        int r = waitPress(LONG_PRESS_MS, MENU_IDLE_SLEEP_MS);
        if (r == 2) {
            Serial.println("[setup] wizard idle timeout");
            return;
        }
        if (r == 0) {
            if (phase == 0) h = (h + 1) % 24;
            else if (phase == 1) m = (m + 1) % 60;
            else if (phase == 2) ah = (ah + 1) % 24;
            else am = (am + 1) % 60;
            render();
        } else {
            if (phase == 0) {
                phase = 1;
                render();
            } else if (phase == 1) {
                // commit the clock now so it persists even if auto is skipped
                blisterState.setClock(h, m);
                applyClockToRtc(h, m);
                storage.save(blisterState);
                Serial.printf("[setup] time saved %02d:%02d\n", h, m);
                phase = 2;
                render();
            } else if (phase == 2) {
                phase = 3;
                render();
            } else {
                blisterState.setAutoTime(ah, am);
                storage.save(blisterState);
                Serial.printf("[setup] auto saved %02d:%02d\n", ah, am);
                return;
            }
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
        } else {
            Serial.println("[blister] long press: settings");
            runSettingsWizard();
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

    bool clockValid = (time(nullptr) >= 1600000000);

    // Force the wizard only on a cold boot when the clock was never set.
    // Warm wakes use the stored/RTC time; long-press changes it anytime.
    if (coldBoot && !clockValid) {
        Serial.println("[blister] clock unset -> settings");
        runSettingsWizard();
        clockValid = (time(nullptr) >= 1600000000);
    }
    if (clockValid) {
        persistClockFromRtc();
        storage.save(blisterState);
    }

    struct tm now;
    getNow(now);
    if (blisterState.last_day == 0) blisterState.last_day = blisterState.day(now);

    if (keyWake) {
        // Warm wake: the panel still shows the last frame; seed it so the
        // following update is a flash-free partial refresh.
        display.renderBlister(blisterState);
        display.seedPrevious();

        flushQueuedButton();
        uint32_t wakeStart = millis();
        bool still = true;
        while ((millis() - wakeStart) < (uint32_t)LONG_PRESS_MS) {
            if (!button.isPressed()) { still = false; break; }
            delay(10);
        }
        if (still) {
            // long press: settings only, never consume a pill
            runSettingsWizard();
        } else {
            // short press: exactly one pill (this is today's dose)
            blisterState.decrement();
            blisterState.last_day = blisterState.day(now);
            storage.save(blisterState);
            Serial.println("[blister] short press -> one pill");
        }
        display.renderBlister(blisterState);
        display.show(true);
    } else {
        // cold boot or timer wake: automatic daily dose if due and clock valid
        if (clockValid && blisterState.shouldDecrement(now)) {
            blisterState.decrement();
            blisterState.last_day = blisterState.day(now);
            storage.save(blisterState);
            Serial.println("[blister] daily auto decrement");
        }
        display.renderBlister(blisterState);
        if (timerWake) display.show(false);
        else display.show(display.hasPrevious());
    }

    runNormalMode();

    display.renderBlister(blisterState);
    display.show(true);
    enterDeepSleep();
}

void loop() {
    // never reached - setup handles deep sleep
}
