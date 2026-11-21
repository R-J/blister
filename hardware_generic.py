"""Generic/default hardware implementations.

These are fallback implementations that work on any MicroPython port
with basic machine module support. Platform-specific implementations
should override these for better functionality.
"""

import machine
import time
import config
from hardware import Button, Display, TimeSource, Storage, Power, HardwareFactory


class GenericButton(Button):
    def __init__(self, pin_num: int, active_low: bool):
        self.pin = machine.Pin(pin_num, machine.Pin.IN, machine.Pin.PULL_UP)
        self.active_low = active_low

    def is_pressed(self) -> bool:
        return self.pin.value() == (0 if self.active_low else 1)

    def wait_for_release(self, timeout_ms: int = 0) -> bool:
        start = time.ticks_ms()
        while self.is_pressed():
            if timeout_ms and time.ticks_diff(time.ticks_ms(), start) >= timeout_ms:
                return False
            machine.idle()
        return True


class GenericDisplay(Display):
    """Minimal display - does nothing. Override for real displays."""
    def __init__(self, width: int, height: int):
        self.width = width
        self.height = height

    def clear(self):
        pass

    def show(self):
        pass

    def render_blister(self, blister_state):
        pass

    def render_wakeup_time(self, hour: int):
        pass


class GenericTimeSource(TimeSource):
    def __init__(self):
        self._last_sync_month = 0

    def sync(self):
        # No network - just return RTC time
        rtc = machine.RTC()
        return rtc.datetime()

    def now(self):
        rtc = machine.RTC()
        return rtc.datetime()

    def should_sync(self, last_sync_month: int) -> bool:
        # Never sync in generic implementation
        return False


class GenericStorage(Storage):
    """Uses a file for storage (not deep-sleep persistent)."""
    def __init__(self, filename: str = "blister_state.dat"):
        self.filename = filename

    def save(self, blister_state):
        try:
            mask = 0
            for i, filled in enumerate(blister_state.filled):
                if filled:
                    mask |= (1 << i)
            data = bytes([
                (mask >> 16) & 0xFF, (mask >> 8) & 0xFF, mask & 0xFF,
                blister_state.setup_mode,
                (blister_state.last_day // 10000) & 0xFF,
                ((blister_state.last_day // 100) % 100) & 0xFF,
                blister_state.last_day % 100,
                blister_state.wakeup_hour,
                (blister_state.last_sync_month >> 8) & 0xFF,
                blister_state.last_sync_month & 0xFF,
            ])
            with open(self.filename, "wb") as f:
                f.write(data)
        except OSError:
            pass

    def load(self):
        try:
            with open(self.filename, "rb") as f:
                data = f.read()
            if len(data) >= 10:
                mask = (data[0] << 16) | (data[1] << 8) | data[2]
                filled = [(mask >> i) & 1 == 1 for i in range(config.PILL_COUNT)]
                return (
                    filled,
                    data[3],
                    data[4] * 10000 + data[5] * 100 + data[6],
                    data[7],
                    (data[8] << 8) | data[9],
                )
        except OSError:
            pass
        return ([True] * config.PILL_COUNT, 0, 0, config.DEFAULT_WAKEUP_HOUR, 0)


class GenericPower(Power):
    def deep_sleep(self, duration_ms: int):
        machine.deepsleep(duration_ms)

    def configure_wakeup_pin(self, pin, level_low: bool):
        # Generic - no-op
        pass

    def reset_cause(self) -> int:
        return machine.reset_cause()

    def wake_reason(self) -> int:
        return 0  # Not available generically

    def DEEPSLEEP_RESET(self) -> int:
        return getattr(machine, "DEEPSLEEP_RESET", 4)

    def WAKEUP_PIN(self) -> int:
        return 0


class GenericFactory(HardwareFactory):
    def create_button(self) -> Button:
        return GenericButton(config.BTN_PIN, config.BTN_ACTIVE_LOW)

    def create_display(self) -> Display:
        return GenericDisplay(config.EPD_WIDTH, config.EPD_HEIGHT)

    def create_time_source(self) -> TimeSource:
        return GenericTimeSource()

    def create_storage(self) -> Storage:
        return GenericStorage()

    def create_power(self) -> Power:
        return GenericPower()