"""Wokwi simulation backend.

This backend is selected with ``HARDWARE_PLATFORM = "wokwi"`` and is meant
to run the firmware on wokwi.com against the hardware described in
``diagram.json``:

  - ESP32-S3-DevKitC-1
  - 2.9" e-Paper module (SSD1680, 296x128)
  - push button on GPIO6

Differences from the real-hardware backends:

  - the clock is a fixed, simulated RTC instead of WiFi/NTP, so the
    simulation is deterministic and does not need network access;
  - state is stored in a file instead of RTC backup memory;
  - ``deep_sleep`` is a no-op so the simulation (and the e-paper image)
    stays alive after the firmware would normally go to sleep.
"""

import machine
import config
from hardware import Button, Display, TimeSource, Storage, Power, HardwareFactory
from hardware_generic import GenericButton, GenericStorage
from hardware_waveshare import WaveshareEPD


class WokwiTimeSource(TimeSource):
    """Fixed simulated clock; no network sync."""

    def __init__(self):
        self.rtc = machine.RTC()
        # Start from a known time so the daily/wakeup logic is repeatable.
        self.rtc.datetime(config.WOKWI_RTC_START)

    def sync(self):
        # Nothing to sync in the simulator.
        return self.rtc.datetime()

    def now(self):
        return self.rtc.datetime()

    def should_sync(self, last_sync_month: int) -> bool:
        return False


class WokwiPower(Power):
    """Power management that keeps the simulation running."""

    def deep_sleep(self, duration_ms: int):
        # A real deep sleep stops the simulated firmware and hides the
        # result.  Just log it instead; the e-paper keeps its image.
        print("[wokwi] simulated deep sleep for {} ms".format(duration_ms))

    def configure_wakeup_pin(self, pin, level_low: bool):
        pass

    def reset_cause(self) -> int:
        return machine.reset_cause()

    def wake_reason(self) -> int:
        try:
            return machine.wake_reason()
        except AttributeError:
            return 0

    def DEEPSLEEP_RESET(self) -> int:
        return getattr(machine, "DEEPSLEEP_RESET", 4)

    def WAKEUP_PIN(self) -> int:
        return getattr(machine, "PIN_WAKE", 3)


class WokwiFactory(HardwareFactory):
    def create_button(self) -> Button:
        return GenericButton(config.BTN_PIN, config.BTN_ACTIVE_LOW)

    def create_display(self) -> Display:
        return WaveshareEPD(config.EPD_WIDTH, config.EPD_HEIGHT)

    def create_time_source(self) -> TimeSource:
        return WokwiTimeSource()

    def create_storage(self) -> Storage:
        return GenericStorage()

    def create_power(self) -> Power:
        return WokwiPower()
