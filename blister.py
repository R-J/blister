"""Blister state logic.

A blister holds PILL_COUNT pills.  Pills live in a grid of
BLISTER_COLS x BLISTER_ROWS with the center slot skipped, which gives
7 x 3 - 1 = 20 pill positions.  Pills are numbered column by column:

    A D G J L O R
    B E H   M P S
    C F I K N Q T

A pill is either filled (still active) or outlined (already used / pending).
"""

import config


def mask_to_filled(mask):
    filled = []
    for i in range(config.PILL_COUNT):
        filled.append(((mask >> i) & 1) == 1)
    return filled


def filled_to_mask(filled):
    mask = 0
    for i in range(len(filled)):
        if filled[i]:
            mask = mask | (1 << i)
    return mask


class Blister:
    SETUP_NONE = 0
    SETUP_WAKEUP = 1
    SETUP_PILL = 2

    def __init__(self, filled=None, last_day=None, setup_mode=False,
                 wakeup_hour=None, last_sync_month=None):
        if filled is None:
            filled = [True] * config.PILL_COUNT
        self.filled = list(filled)
        self.last_day = last_day if last_day is not None else 0
        self.setup_mode = setup_mode
        self.wakeup_hour = wakeup_hour if wakeup_hour is not None else config.DEFAULT_WAKEUP_HOUR
        self.last_sync_month = last_sync_month if last_sync_month is not None else 0

    def slots(self):
        """Return the (row, col) grid positions in column-major pill order.

        Pill 0 is the top-left slot, pill 1 the one below it, and so on, so
        the physical order is A B C in the first column, D E F in the
        second, etc.  The center slot is skipped.
        """
        slots = []
        for col in range(config.BLISTER_COLS):
            for row in range(config.BLISTER_ROWS):
                if row == config.CENTER_SKIP_ROW and col == config.CENTER_SKIP_COL:
                    continue
                slots.append((row, col))
        return slots

    def count_filled(self):
        total = 0
        for i in range(len(self.filled)):
            if self.filled[i]:
                total = total + 1
        return total

    def is_full(self):
        return self.count_filled() >= config.PILL_COUNT

    def is_empty(self):
        return self.count_filled() == 0

    def day(self, t):
        # YYYYMMDD key of the day
        return t[0] * 10000 + t[1] * 100 + t[2]

    def month_key(self, t):
        # Year*12 + month for sync interval tracking
        return t[0] * 12 + t[1]

    def wakeup_passed(self, t):
        now_seconds = t[3] * 3600 + t[4] * 60 + t[5]
        wakeup_seconds = self.wakeup_hour * 3600
        return now_seconds >= wakeup_seconds

    def should_decrement(self, t):
        # Once per day, after the wakeup hour has passed, consume one pill.
        return self.day(t) != self.last_day and self.wakeup_passed(t)

    def should_sync(self, t):
        # Check if time sync is needed
        if config.SYNC_INTERVAL_MONTHS <= 0:
            return True
        current_month = self.month_key(t)
        return (current_month - self.last_sync_month) >= config.SYNC_INTERVAL_MONTHS

    def decrement(self):
        """Turn one filled pill into an outlined pill.
        If all pills are already outlined, reset to 19 filled (one outlined).
        Returns True if state changed."""
        if self.is_empty():
            # Reset: 19 filled, 1 outlined (the first pill)
            for i in range(len(self.filled)):
                self.filled[i] = True
            self.filled[0] = False
            return True
        for i in range(len(self.filled)):
            if self.filled[i]:
                self.filled[i] = False
                return True
        return False

    def press(self):
        """Manual (setup mode) step: turn one filled pill into an outlined pill.
        If empty, reset to 19 filled."""
        return self.decrement()

    def next_wakeup_hour(self):
        """Cycle wakeup hour by +1 (0-23)."""
        self.wakeup_hour = (self.wakeup_hour + 1) % 24
        return self.wakeup_hour

    def mark_synced(self, t):
        """Mark time as synced for this month."""
        self.last_sync_month = self.month_key(t)