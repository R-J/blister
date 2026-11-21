#pragma once
#include "Blister.h"

// Persistent storage that survives deep sleep via RTC slow memory.
// Layout matches the MicroPython version (10 bytes):
// 0-2 mask (20 bits), 3 setup_mode, 4-6 YYYYMMDD split, 7 wakeup_hour, 8-9 last_sync_month
struct BlisterStore {
    uint8_t data[10];
};

class Storage {
public:
    void save(const Blister& b);
    // returns true if valid data was loaded
    bool load(bool outFilled[PILL_COUNT], int &setupMode, int &lastDay,
              int &wakeupHour, int &lastSyncMonth);
    void loadBlister(Blister &b);
};
