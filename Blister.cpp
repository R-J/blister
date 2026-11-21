#include "Blister.h"

Blister::Blister(const bool* initFilled, int lastDay, int setupMode,
                 int wakeHour, int lastSyncMonth)
    : last_day(lastDay), setup_mode(setupMode),
      wakeup_hour(wakeHour), last_sync_month(lastSyncMonth) {
    if (initFilled) {
        for (int i = 0; i < PILL_COUNT; i++) filled[i] = initFilled[i];
    } else {
        for (int i = 0; i < PILL_COUNT; i++) filled[i] = true;
    }
    if (wakeup_hour < 0 || wakeup_hour > 23) wakeup_hour = DEFAULT_WAKEUP_HOUR;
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
int Blister::monthKey(const struct tm& t) const {
    return (t.tm_year + 1900) * 12 + (t.tm_mon + 1);
}
bool Blister::wakeupPassed(const struct tm& t) const {
    int nowSec = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
    return nowSec >= wakeup_hour * 3600;
}
bool Blister::shouldDecrement(const struct tm& t) const {
    return day(t) != last_day && wakeupPassed(t);
}
bool Blister::shouldSync(const struct tm& t) const {
    if (SYNC_INTERVAL_MONTHS <= 0) return true;
    int cur = monthKey(t);
    return (cur - last_sync_month) >= SYNC_INTERVAL_MONTHS;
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
int Blister::nextWakeupHour() {
    wakeup_hour = (wakeup_hour + 1) % 24;
    return wakeup_hour;
}
void Blister::markSynced(const struct tm& t) {
    last_sync_month = monthKey(t);
}
