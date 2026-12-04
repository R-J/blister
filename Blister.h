#pragma once
#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <time.h>
#include "Config.h"

class Blister {
public:
    static const int SETUP_NONE = 0;
    static const int SETUP_TIME = 1;  // set current clock HH:MM
    static const int SETUP_AUTO = 2;  // set auto-update time HH:MM
    static const int SETUP_MENU = 3;  // menu (not persisted across sleep as active)

    bool filled[PILL_COUNT];
    int last_day;        // YYYYMMDD
    int setup_mode;
    int auto_hour;       // 0-23  auto-update hour
    int auto_min;        // 0-59  auto-update minute
    int time_hour;       // last known clock hour (restored on boot)
    int time_min;        // last known clock minute
    bool time_valid;     // clock was set at least once (RTC may still hold it)

    Blister(const bool* initFilled = nullptr, int lastDay = 0,
            int setupMode = SETUP_NONE,
            int autoHour = DEFAULT_WAKEUP_HOUR, int autoMin = DEFAULT_WAKEUP_MIN,
            int timeHour = DEFAULT_TIME_HOUR, int timeMin = DEFAULT_TIME_MIN,
            bool timeValid = false);

    // slots in column-major order, center skipped; returns count
    int slots(int outRows[PILL_COUNT], int outCols[PILL_COUNT]) const;
    int countFilled() const;
    bool isFull() const;
    bool isEmpty() const;

    int day(const struct tm& t) const;       // YYYYMMDD
    bool autoPassed(const struct tm& t) const;
    bool shouldDecrement(const struct tm& t) const;

    bool decrement();      // one filled -> outlined, or reset 19+1 if empty
    bool press() { return decrement(); }
    void skipDay();        // jump one day: show empty blister, advance last_day
    void nextAutoMinute(); // +1 min on auto time (used by setup)
    void setAutoTime(int hour, int min);
    void setClock(int hour, int min);
};
