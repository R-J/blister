#pragma once
#include "Blister.h"

// Persistent storage that survives deep sleep via RTC slow memory.
// Layout:
// 0-2  pill bitmask (20 bits)
// 3    setup_mode
// 4-6  last_day YYYYMMDD split
// 7    auto_hour
// 8    auto_min
// 9    time_hour
// 10   time_min
// 11   flags: bit0 = time_valid
// 12-13 reserved / legacy last_sync (unused)
struct BlisterStore {
    uint8_t data[14];
};

class Storage {
public:
    void save(const Blister& b);
    // returns true if valid data was loaded
    bool load(bool outFilled[PILL_COUNT], int &setupMode, int &lastDay,
              int &autoHour, int &autoMin,
              int &timeHour, int &timeMin, bool &timeValid);
    void loadBlister(Blister &b);
};
