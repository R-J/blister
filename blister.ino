// Blister firmware - Arduino/C++ port
// ESP32-S3 + SSD1680 296x128 + button on GPIO6. Behaviour matches main.py.
#include <Arduino.h>
#include <WiFi.h>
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
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED) return false;
    // On deep sleep wake, check if wake was timer vs gpio. For generic,
    // treat ext0/ext1/gpio as key wake if button is still pressed at boot.
    // Wokwi maps button to RTC GPIO; esp_sleep_get_ext1_wakeup_status etc.
    // Simplification: any non-timer wake with button pressed is a key wake.
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    if (cause == ESP_SLEEP_WAKEUP_TIMER) return false;
    // give pin a moment to settle
    delay(10);
    return button.isPressed();
}

static bool syncTime() {
    struct tm tm;
    if (String(WIFI_SSID).length() == 0 || String(WIFI_SSID) == "Wokwi-GUEST") {
        // Wokwi has no real WiFi/NTP; just use local RTC / Wokwi clock.
        // In simulation we keep whatever time we have.
        Serial.println("[time] skip NTP (Wokwi)");
        return false;
    }
    Serial.printf("[time] connecting to %s\n", WIFI_SSID);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < 10000) delay(200);
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[time] WiFi failed");
        return false;
    }
    configTime(0, 0, NTP_SERVER);
    // wait for NTP
    for (int i = 0; i < 20; i++) {
        time_t now = time(nullptr);
        if (now > 1600000000) {
            struct tm ti;
            gmtime_r(&now, &ti);
            Serial.printf("[time] synced %04d-%02d-%02d %02d:%02d:%02d\n",
                ti.tm_year+1900, ti.tm_mon+1, ti.tm_mday, ti.tm_hour, ti.tm_min, ti.tm_sec);
            WiFi.disconnect(true);
            return true;
        }
        delay(500);
    }
    Serial.println("[time] NTP timeout");
    WiFi.disconnect(true);
    return false;
}

static void getNow(struct tm &out) {
    time_t now = time(nullptr);
    // If no time set, fall back to a known Wokwi-like time: 2026-01-01 12:00
    if (now < 1600000000) {
        out.tm_year = 2026-1900; out.tm_mon = 0; out.tm_mday = 1;
        out.tm_hour = 12; out.tm_min = 0; out.tm_sec = 0;
        out.tm_wday = 3;
    } else {
        localtime_r(&now, &out);
    }
}

static void enterDeepSleep() {
    Serial.printf("[power] deep sleep %u ms\n", (unsigned)SLEEP_DURATION_MS);
    display.sleep();
    if (SLEEP_GPIO_WAKE) {
        // Wake on button low (active low). Use ext0 for single pin.
        esp_sleep_enable_ext0_wakeup((gpio_num_t)BTN_PIN, 0);
    }
    esp_sleep_enable_timer_wakeup((uint64_t)SLEEP_DURATION_MS * 1000ULL);
    esp_deep_sleep_start();
}

static void runWakeupSetup() {
    Serial.println("[blister] wakeup setup");
    // Wait for the long-press that entered setup to be released
    button.waitForRelease();
    display.renderWakeupTime(blisterState.wakeup_hour);
    display.show();

    uint32_t lastActivity = millis();
    bool holdActive = false;
    uint32_t holdStart = 0;

    while (true) {
        bool pressed = button.isPressed();
        uint32_t now = millis();
        if (pressed && !holdActive) { holdActive = true; holdStart = now; lastActivity = now; Serial.println("[blister] button down"); }
        if (holdActive) {
            uint32_t held = now - holdStart;
            if (pressed && held >= (uint32_t)LONG_PRESS_MS) {
                Serial.printf("[blister] wakeup hour saved: %d\n", blisterState.wakeup_hour);
                storage.save(blisterState);
                return;
            }
            if (!pressed) {
                if (held < (uint32_t)LONG_PRESS_MS) {
                    blisterState.nextWakeupHour();
                    Serial.printf("[blister] wakeup hour: %d\n", blisterState.wakeup_hour);
                    storage.save(blisterState);
                    display.renderWakeupTime(blisterState.wakeup_hour);
                    display.show();
                }
                holdActive = false;
                lastActivity = now;
            }
        }
        if ((now - lastActivity) >= POST_INTERACTION_SLEEP_MS) {
            Serial.println("[blister] idle timeout in setup, going to sleep");
            return;
        }
        delay(10);
    }
}

static void runNormalMode() {
    uint32_t lastActivity = millis();
    bool holdActive = false;
    uint32_t holdStart = 0;

    while (true) {
        bool pressed = button.isPressed();
        uint32_t now = millis();
        if (pressed && !holdActive) { holdActive = true; holdStart = now; lastActivity = now; Serial.println("[blister] button down"); }
        if (holdActive) {
            uint32_t held = now - holdStart;
            if (pressed && held >= (uint32_t)LONG_PRESS_MS) {
                Serial.println("[blister] long press: wakeup setup");
                blisterState.setup_mode = Blister::SETUP_WAKEUP;
                storage.save(blisterState);
                runWakeupSetup();
                return;
            }
            if (!pressed) {
                if (held < (uint32_t)LONG_PRESS_MS) {
                    blisterState.decrement();
                    Serial.printf("[blister] short press, pills left: %d\n", blisterState.countFilled());
                    storage.save(blisterState);
                    display.renderBlister(blisterState);
                    display.show();
                }
                holdActive = false;
                lastActivity = now;
            }
        }
        if ((now - lastActivity) >= POST_INTERACTION_SLEEP_MS) {
            Serial.println("[blister] idle timeout, going to sleep");
            return;
        }
        delay(10);
    }
}

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.printf("[blister] starting, platform: esp32 lilygo-t5-2.13 (C++)\n");
    display.begin();
    button = Button(BTN_PIN, BTN_ACTIVE_LOW);

    storage.loadBlister(blisterState);

    if (blisterState.setup_mode == Blister::SETUP_WAKEUP) {
        syncTime();
        runWakeupSetup();
        blisterState.setup_mode = Blister::SETUP_NONE;
        storage.save(blisterState);
    }

    struct tm now;
    getNow(now);

    // periodic NTP sync
    if (blisterState.shouldSync(now)) {
        if (syncTime()) {
            getNow(now);
            blisterState.markSynced(now);
            storage.save(blisterState);
        }
    }

    if (blisterState.last_day == 0) blisterState.last_day = blisterState.day(now);

    if (blisterState.shouldDecrement(now)) {
        blisterState.decrement();
        blisterState.last_day = blisterState.day(now);
        storage.save(blisterState);
    }

    // long-press detection on wake (button held since boot)
    if (isKeyWake()) {
        uint32_t wakeStart = millis();
        // wait up to LONG_PRESS_MS to see if it's a long press
        while ((millis() - wakeStart) < (uint32_t)LONG_PRESS_MS) {
            if (!button.isPressed()) {
                // short press at wake
                blisterState.decrement();
                storage.save(blisterState);
                display.renderBlister(blisterState);
                display.show();
                enterDeepSleep();
                return; // never reached
            }
            delay(10);
        }
        blisterState.setup_mode = Blister::SETUP_WAKEUP;
        storage.save(blisterState);
        runWakeupSetup();
        blisterState.setup_mode = Blister::SETUP_NONE;
        storage.save(blisterState);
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
