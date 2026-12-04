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
    check(rows[2]==2 && cols[2]==0, "slot 2 = C (1,0)");

    // count filled / decrement
    Blister b2;
    check(b2.countFilled()==20, "all filled");
    b2.decrement();
    check(b2.countFilled()==19 && !b2.filled[0], "decrement one");
    Blister b3;
    for(int i=0;i<20;i++) b3.filled[i]=false;
    b3.decrement();
    check(b3.countFilled()==19 && !b3.filled[0] && b3.filled[1], "empty reset -> 19+1");

    // auto time minute increment / wrap
    Blister b4(nullptr,0,0,23,59,12,0,true);
    b4.nextAutoMinute();
    check(b4.auto_hour==0 && b4.auto_min==0, "auto 23:59 -> 00:00");
    b4.setAutoTime(6, 30);
    check(b4.auto_hour==6 && b4.auto_min==30, "setAutoTime");

    // day / shouldDecrement
    struct tm t{};
    t.tm_year = 2026-1900; t.tm_mon=0; t.tm_mday=1; t.tm_hour=12; t.tm_min=0; t.tm_sec=0;
    Blister b5;
    b5.setAutoTime(6, 30);
    b5.last_day = b5.day(t);
    t.tm_mday = 2;
    check(b5.shouldDecrement(t), "next day after auto time -> decrement");
    t.tm_hour = 5; t.tm_min = 0;
    check(!b5.shouldDecrement(t), "before auto time -> no decrement");
    t.tm_hour = 6; t.tm_min = 30;
    check(b5.shouldDecrement(t), "at auto 06:30 -> decrement");
    t.tm_hour = 6; t.tm_min = 0;
    check(!b5.shouldDecrement(t), "at 06:00 before 06:30 -> no");
    b5.last_day = b5.day(t);
    t.tm_hour = 12; t.tm_min = 0;
    check(!b5.shouldDecrement(t), "same day -> no decrement");

    // skipDay: empty + advance date
    Blister b6;
    b6.last_day = 20260101;
    b6.skipDay();
    check(b6.isEmpty(), "skipDay -> empty blister");
    check(b6.last_day == 20260102, "skipDay Jan1 -> Jan2");
    b6.last_day = 20260131;
    b6.skipDay();
    check(b6.last_day == 20260201, "skipDay Jan31 -> Feb1");
    b6.last_day = 20261231;
    b6.skipDay();
    check(b6.last_day == 20270101, "skipDay Dec31 -> next year");

    // setClock / time_valid
    Blister b7;
    check(!b7.time_valid, "fresh clock invalid");
    b7.setClock(8, 45);
    check(b7.time_valid && b7.time_hour==8 && b7.time_min==45, "setClock");

    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    printf("ALL BLISTER TESTS PASSED\n");
    return 0;
}
