#include "Storage.h"
#include "Config.h"
#include <Arduino.h>
#include <esp_sleep.h>

// RTC slow memory survives deep sleep on ESP32-S3
RTC_DATA_ATTR static uint8_t rtc_store[10];
RTC_DATA_ATTR static bool rtc_valid = false;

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
    rtc_store[7] = (uint8_t)b.wakeup_hour;
    rtc_store[8] = (b.last_sync_month >> 8) & 0xFF;
    rtc_store[9] = b.last_sync_month & 0xFF;
    rtc_valid = true;
}

bool Storage::load(bool outFilled[PILL_COUNT], int &setupMode, int &lastDay,
                   int &wakeupHour, int &lastSyncMonth) {
    if (!rtc_valid) {
        for (int i = 0; i < PILL_COUNT; i++) outFilled[i] = true;
        setupMode = Blister::SETUP_NONE;
        lastDay = 0;
        wakeupHour = DEFAULT_WAKEUP_HOUR;
        lastSyncMonth = 0;
        return false;
    }
    uint32_t mask = ((uint32_t)rtc_store[0] << 16) | ((uint32_t)rtc_store[1] << 8) | rtc_store[2];
    for (int i = 0; i < PILL_COUNT; i++) outFilled[i] = (mask >> i) & 1;
    setupMode = rtc_store[3];
    lastDay = rtc_store[4] * 10000 + rtc_store[5] * 100 + rtc_store[6];
    wakeupHour = rtc_store[7];
    if (wakeupHour < 0 || wakeupHour > 23) wakeupHour = DEFAULT_WAKEUP_HOUR;
    lastSyncMonth = ((int)rtc_store[8] << 8) | rtc_store[9];
    return true;
}

void Storage::loadBlister(Blister &b) {
    bool f[PILL_COUNT];
    int sm, ld, wh, lsm;
    load(f, sm, ld, wh, lsm);
    for (int i = 0; i < PILL_COUNT; i++) b.filled[i] = f[i];
    b.setup_mode = sm;
    b.last_day = ld;
    b.wakeup_hour = wh;
    b.last_sync_month = lsm;
}
