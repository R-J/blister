#include "Blister.h"

Blister::Blister(const bool* initFilled, int lastDay, int setupMode,
                 int autoHour, int autoMin,
                 int timeHour, int timeMin, bool timeValid)
    : last_day(lastDay), setup_mode(setupMode),
      auto_hour(autoHour), auto_min(autoMin),
      time_hour(timeHour), time_min(timeMin), time_valid(timeValid) {
    if (initFilled) {
        for (int i = 0; i < PILL_COUNT; i++) filled[i] = initFilled[i];
    } else {
        for (int i = 0; i < PILL_COUNT; i++) filled[i] = true;
    }
    if (auto_hour < 0 || auto_hour > 23) auto_hour = DEFAULT_WAKEUP_HOUR;
    if (auto_min < 0 || auto_min > 59) auto_min = DEFAULT_WAKEUP_MIN;
    if (time_hour < 0 || time_hour > 23) time_hour = DEFAULT_TIME_HOUR;
    if (time_min < 0 || time_min > 59) time_min = DEFAULT_TIME_MIN;
}

int Blister::slots(int outRows[PILL_COUNT], int outCols[PILL_COUNT]) const {
    int n = 0;
    for (int col = 0; col < BLISTER_COLS; col++) {
        for (int row = 0; row < BLISTER_ROWS; row++) {
            if (row == CENTER_SKIP_ROW && col == CENTER_SKIP_COL) continue;
            outRows[n] = row;
            outCols[n] = col;
            n++;
        }
    }
    return n;
}

int Blister::countFilled() const {
    int c = 0;
    for (int i = 0; i < PILL_COUNT; i++) if (filled[i]) c++;
    return c;
}
bool Blister::isFull() const { return countFilled() >= PILL_COUNT; }
bool Blister::isEmpty() const { return countFilled() == 0; }

int Blister::day(const struct tm& t) const {
    return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}

bool Blister::autoPassed(const struct tm& t) const {
    int nowSec = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
    int autoSec = auto_hour * 3600 + auto_min * 60;
    return nowSec >= autoSec;
}

bool Blister::shouldDecrement(const struct tm& t) const {
    return day(t) != last_day && autoPassed(t);
}

bool Blister::decrement() {
    if (isEmpty()) {
        for (int i = 0; i < PILL_COUNT; i++) filled[i] = true;
        filled[0] = false;
        return true;
    }
    for (int i = 0; i < PILL_COUNT; i++) {
        if (filled[i]) { filled[i] = false; return true; }
    }
    return false;
}

void Blister::skipDay() {
    for (int i = 0; i < PILL_COUNT; i++) filled[i] = false;
    // advance last_day by one day via civil-from-days style arithmetic
    struct tm t {};
    // last_day is YYYYMMDD; convert to days since epoch-ish using timegm-free math
    int y = last_day / 10000;
    int m = (last_day / 100) % 100;
    int d = last_day % 100;
    if (y < 1970 || m < 1 || m > 12 || d < 1 || d > 31) {
        // unknown base: just stamp a marker day = 0 so next auto sets it
        last_day = 0;
        return;
    }
    // days in month
    static const int mdays[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int dim = mdays[m - 1];
    bool leap = (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
    if (m == 2 && leap) dim = 29;
    d += 1;
    if (d > dim) {
        d = 1;
        m += 1;
        if (m > 12) { m = 1; y += 1; }
    }
    last_day = y * 10000 + m * 100 + d;
}

void Blister::nextAutoMinute() {
    auto_min += 1;
    if (auto_min > 59) {
        auto_min = 0;
        auto_hour = (auto_hour + 1) % 24;
    }
}

void Blister::setAutoTime(int hour, int min) {
    if (hour >= 0 && hour <= 23) auto_hour = hour;
    if (min >= 0 && min <= 59) auto_min = min;
}

void Blister::setClock(int hour, int min) {
    if (hour >= 0 && hour <= 23) time_hour = hour;
    if (min >= 0 && min <= 59) time_min = min;
    time_valid = true;
}
