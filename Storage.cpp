#include "Storage.h"
#include "Config.h"
#ifdef ARDUINO
#include <Arduino.h>
#include <esp_sleep.h>
#endif

// RTC slow memory survives deep sleep on ESP32
#ifdef ARDUINO
RTC_DATA_ATTR static uint8_t rtc_store[14];
RTC_DATA_ATTR static bool rtc_valid = false;
#else
static uint8_t rtc_store[14];
static bool rtc_valid = false;
#endif

void Storage::save(const Blister& b) {
    uint32_t mask = 0;
    for (int i = 0; i < PILL_COUNT; i++) if (b.filled[i]) mask |= (1u << i);
    rtc_store[0] = (mask >> 16) & 0xFF;
    rtc_store[1] = (mask >> 8) & 0xFF;
    rtc_store[2] = mask & 0xFF;
    rtc_store[3] = (uint8_t)b.setup_mode;
    rtc_store[4] = (b.last_day / 10000) & 0xFF;
    rtc_store[5] = ((b.last_day / 100) % 100) & 0xFF;
    rtc_store[6] = (b.last_day % 100) & 0xFF;
    rtc_store[7] = (uint8_t)b.auto_hour;
    rtc_store[8] = (uint8_t)b.auto_min;
    rtc_store[9] = (uint8_t)b.time_hour;
    rtc_store[10] = (uint8_t)b.time_min;
    rtc_store[11] = b.time_valid ? 0x01 : 0x00;
    rtc_store[12] = 0;
    rtc_store[13] = 0;
    rtc_valid = true;
}

bool Storage::load(bool outFilled[PILL_COUNT], int &setupMode, int &lastDay,
                   int &autoHour, int &autoMin,
                   int &timeHour, int &timeMin, bool &timeValid) {
    if (!rtc_valid) {
        for (int i = 0; i < PILL_COUNT; i++) outFilled[i] = true;
        setupMode = Blister::SETUP_NONE;
        lastDay = 0;
        autoHour = DEFAULT_WAKEUP_HOUR;
        autoMin = DEFAULT_WAKEUP_MIN;
        timeHour = DEFAULT_TIME_HOUR;
        timeMin = DEFAULT_TIME_MIN;
        timeValid = false;
        return false;
    }
    uint32_t mask = ((uint32_t)rtc_store[0] << 16) | ((uint32_t)rtc_store[1] << 8) | rtc_store[2];
    for (int i = 0; i < PILL_COUNT; i++) outFilled[i] = (mask >> i) & 1;
    setupMode = rtc_store[3];
    lastDay = rtc_store[4] * 10000 + rtc_store[5] * 100 + rtc_store[6];
    autoHour = rtc_store[7];
    autoMin = rtc_store[8];
    timeHour = rtc_store[9];
    timeMin = rtc_store[10];
    timeValid = (rtc_store[11] & 0x01) != 0;
    if (autoHour < 0 || autoHour > 23) autoHour = DEFAULT_WAKEUP_HOUR;
    if (autoMin < 0 || autoMin > 59) autoMin = DEFAULT_WAKEUP_MIN;
    if (timeHour < 0 || timeHour > 23) timeHour = DEFAULT_TIME_HOUR;
    if (timeMin < 0 || timeMin > 59) timeMin = DEFAULT_TIME_MIN;
    return true;
}

void Storage::loadBlister(Blister &b) {
    bool f[PILL_COUNT];
    int sm, ld, ah, am, th, tm;
    bool tv;
    load(f, sm, ld, ah, am, th, tm, tv);
    for (int i = 0; i < PILL_COUNT; i++) b.filled[i] = f[i];
    b.setup_mode = sm;
    b.last_day = ld;
    b.auto_hour = ah;
    b.auto_min = am;
    b.time_hour = th;
    b.time_min = tm;
    b.time_valid = tv;
}
