// Host unit test for Blister logic (no Arduino dependency beyond Config.h constants)
// Build: g++ -std=c++17 -I. -DUNIT_TEST Blister.cpp test_blister.cpp -o /tmp/test_blister && /tmp/test_blister
#include <cassert>
#include <cstdio>
#include <cstring>
#include "Blister.h"

static int failures = 0;
static void check(bool cond, const char* msg) {
    if (!cond) { fprintf(stderr, "FAIL: %s\n", msg); failures++; }
    else printf("OK: %s\n", msg);
}

int main() {
    // layout
    Blister b;
    int rows[PILL_COUNT], cols[PILL_COUNT];
    int n = b.slots(rows, cols);
    check(n == 20, "20 slots");
    check(rows[0]==0 && cols[0]==0, "slot 0 = A (0,0)");
    check(rows[1]==1 && cols[1]==0, "slot 1 = B (1,0)");
    check(rows[2]==2 && cols[2]==0, "slot 2 = C (2,0)");
    // center skip 1,3 skipped, so after F (2,2) should be I? Let's check count
    // count filled / decrement
    Blister b2;
    check(b2.countFilled()==20, "all filled");
    b2.decrement();
    check(b2.countFilled()==19 && !b2.filled[0], "decrement one");
    Blister b3;
    for(int i=0;i<20;i++) b3.filled[i]=false;
    b3.decrement();
    check(b3.countFilled()==19 && !b3.filled[0] && b3.filled[1], "empty reset -> 19+1");

    // next wakeup hour
    Blister b4(nullptr,0,0,23,0);
    check(b4.nextWakeupHour()==0, "wrap 23->0");
    check(b4.nextWakeupHour()==1, "0->1");

    // day / shouldDecrement
    struct tm t{};
    t.tm_year = 2026-1900; t.tm_mon=0; t.tm_mday=1; t.tm_hour=12; t.tm_min=0; t.tm_sec=0;
    Blister b5;
    b5.last_day = b5.day(t);
    t.tm_mday = 2;
    check(b5.shouldDecrement(t), "next day after wakeup -> decrement");
    t.tm_hour = 5;
    check(!b5.shouldDecrement(t), "before wakeup hour -> no decrement");
    b5.last_day = b5.day(t);
    check(!b5.shouldDecrement(t), "same day -> no decrement");

    // shouldSync
    Blister b6;
    b6.last_sync_month = b6.monthKey(t); // Jan 2026
    struct tm t2 = t; t2.tm_mon = 1; // Feb
    check(!b6.shouldSync(t2), "1 month < 3 -> no sync");
    t2.tm_mon = 3; // Apr (3 months later)
    check(b6.shouldSync(t2), "3 months -> sync");
    t2.tm_year = 2027-1900; t2.tm_mon=0;
    check(b6.shouldSync(t2), "next year -> sync");

    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    printf("ALL BLISTER TESTS PASSED\n");
    return 0;
}
