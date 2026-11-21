#pragma once
#include <Arduino.h>
#include <time.h>
#include "Config.h"

class Blister {
public:
    static const int SETUP_NONE = 0;
    static const int SETUP_WAKEUP = 1;
    static const int SETUP_PILL = 2;

    bool filled[PILL_COUNT];
    int last_day;        // YYYYMMDD
    int setup_mode;
    int wakeup_hour;     // 0-23
    int last_sync_month; // year*12+month

    Blister(const bool* initFilled = nullptr, int lastDay = 0,
            int setupMode = SETUP_NONE, int wakeHour = DEFAULT_WAKEUP_HOUR,
            int lastSyncMonth = 0);

    // slots in column-major order, center skipped; returns count
    int slots(int outRows[PILL_COUNT], int outCols[PILL_COUNT]) const;
    int countFilled() const;
    bool isFull() const;
    bool isEmpty() const;

    int day(const struct tm& t) const;       // YYYYMMDD
    int monthKey(const struct tm& t) const;  // year*12+month
    bool wakeupPassed(const struct tm& t) const;
    bool shouldDecrement(const struct tm& t) const;
    bool shouldSync(const struct tm& t) const;

    bool decrement();      // one filled -> outlined, or reset 19+1 if empty
    bool press() { return decrement(); }
    int  nextWakeupHour();
    void markSynced(const struct tm& t);
};
