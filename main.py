"""Blister firmware entry point.

Battery powered ESP32 with e-ink display simulating a 20 pill blister.

Behaviour:

  - stays in deep sleep most of the time
  - wakes on button press (GPIO wake) or 24h timer (deep sleep RTC timer)
  - on wake: syncs time over WLAN (every SYNC_INTERVAL_MONTHS months),
    applies the daily decrement (one pill filled -> outlined) once per day
    at/after the configured wakeup hour
  - renders the blister to the e-ink display and goes back to deep sleep
  - LONG PRESS on wake: fetches current time and enters WAKEUP TIME setup mode
    - display shows current wakeup time (HH:00, full hour)
    - each SHORT PRESS adds 1 hour (cycles 0-23)
    - another LONG PRESS saves and exits setup
  - SHORT PRESS in normal mode: manually turns one filled pill into outlined
  - when all pills are outlined, next decrement resets to 19 filled + 1 outlined
"""

import machine
import time
import config
import blister

# Import hardware abstraction
import hardware
from hardware_generic import GenericFactory

# Set up hardware factory based on config
if config.HARDWARE_PLATFORM == "wokwi":
    from hardware_wokwi import WokwiFactory
    hardware.set_factory(WokwiFactory())
elif config.HARDWARE_PLATFORM == "esp32c3":
    from hardware_esp32c3 import ESP32C3Factory
    hardware.set_factory(ESP32C3Factory())
elif config.HARDWARE_PLATFORM in ("esp32s3", "waveshare", "waveshare_264x176"):
    from hardware_esp32c3 import ESP32C3Factory
    from hardware_waveshare import WaveshareFactory
    # Use the ESP32 backend (RTC mem, WiFi/NTP, deep sleep) with the
    # Waveshare SSD1680 display.  Works on ESP32-S3 and ESP32-C3.
    class WaveshareESP32C3Factory(ESP32C3Factory):
        def create_display(self):
            return WaveshareFactory.create_display()
    hardware.set_factory(WaveshareESP32C3Factory())
else:
    hardware.set_factory(GenericFactory())


def _is_key_wake(power) -> bool:
    if power.reset_cause() != power.DEEPSLEEP_RESET():
        return False
    return power.wake_reason() == power.WAKEUP_PIN()


def _save(storage, b):
    storage.save(b)


def _enter_deep_sleep(power):
    power.deep_sleep(config.SLEEP_DURATION_MS)


def _run_wakeup_setup(b, display, storage, power, time_source):
    """Wakeup time setup mode: show HH:00, short press = +1h, long press = save & exit."""
    btn = hardware.create_button()
    hold_start = None
    last_activity = time.ticks_ms()

    # We normally enter this mode from a long press, so the button is still
    # held.  Wait for that press to end, otherwise its release would be
    # mistaken for a short press and add an hour immediately.
    btn.wait_for_release()

    # Initial render
    display.render_wakeup_time(b.wakeup_hour)
    display.show()

    while True:
        pressed = btn.is_pressed()
        now_ms = time.ticks_ms()
        if pressed and hold_start is None:
            hold_start = now_ms
            last_activity = now_ms
            print("[blister] button down")
        if hold_start is not None:
            held_ms = time.ticks_diff(now_ms, hold_start)
            if pressed and held_ms >= config.LONG_PRESS_MS:
                # Long press: save and exit
                print("[blister] wakeup hour saved:", b.wakeup_hour)
                _save(storage, b)
                return
            if not pressed:
                if held_ms < config.LONG_PRESS_MS:
                    # Short press: add 1 hour
                    b.next_wakeup_hour()
                    print("[blister] wakeup hour:", b.wakeup_hour)
                    _save(storage, b)
                    display.render_wakeup_time(b.wakeup_hour)
                    display.show()
                hold_start = None
                last_activity = now_ms

        # Idle timeout: exit setup mode and go back to deep sleep.
        if time.ticks_diff(now_ms, last_activity) >= config.POST_INTERACTION_SLEEP_MS:
            print("[blister] idle timeout in setup, going to sleep")
            return

        machine.idle()


def _run_normal_mode(b, display, storage, power, time_source):
    """Normal mode: wait for short press (manual decrement) or long press (wakeup setup)."""
    btn = hardware.create_button()
    hold_start = None
    last_activity = time.ticks_ms()

    while True:
        pressed = btn.is_pressed()
        now_ms = time.ticks_ms()
        if pressed and hold_start is None:
            hold_start = now_ms
            last_activity = now_ms
            print("[blister] button down")
        if hold_start is not None:
            held_ms = time.ticks_diff(now_ms, hold_start)
            if pressed and held_ms >= config.LONG_PRESS_MS:
                # Long press: enter wakeup time setup
                print("[blister] long press: wakeup setup")
                b.setup_mode = blister.Blister.SETUP_WAKEUP
                _save(storage, b)
                _run_wakeup_setup(b, display, storage, power, time_source)
                return  # Will re-render and sleep after setup
            if not pressed:
                if held_ms < config.LONG_PRESS_MS:
                    # Short press: manual decrement
                    b.decrement()
                    print("[blister] short press, pills left:", b.count_filled())
                    _save(storage, b)
                    display.render_blister(b)
                    display.show()
                hold_start = None
                last_activity = now_ms

        # Idle timeout: exit button loop and go back to deep sleep.
        if time.ticks_diff(now_ms, last_activity) >= config.POST_INTERACTION_SLEEP_MS:
            print("[blister] idle timeout, going to sleep")
            return

        machine.idle()


def main():
    print("[blister] starting, platform:", config.HARDWARE_PLATFORM)

    # Initialize hardware abstractions
    storage = hardware.create_storage()
    display = hardware.create_display()
    time_source = hardware.create_time_source()
    power = hardware.create_power()

    # Load state from persistent storage
    filled, setup_mode, last_day, wakeup_hour, last_sync_month = storage.load()
    b = blister.Blister(
        filled=filled,
        last_day=last_day,
        setup_mode=setup_mode,
        wakeup_hour=wakeup_hour,
        last_sync_month=last_sync_month,
    )

    # If we were in wakeup setup mode, continue it (shouldn't happen on wake)
    if b.setup_mode == blister.Blister.SETUP_WAKEUP:
        time_source.sync()
        _run_wakeup_setup(b, display, storage, power, time_source)

    # Check if time sync is needed
    now = time_source.now()
    if b.should_sync(now):
        time_source.sync()
        now = time_source.now()
        b.mark_synced(now)

    if b.last_day == 0:
        b.last_day = b.day(now)

    # Daily automatic decrement at wakeup hour
    if b.should_decrement(now):
        b.decrement()
        b.last_day = b.day(now)
        _save(storage, b)

    # Check if this wake was from a long button press (enter wakeup setup)
    if _is_key_wake(power):
        # Measure how long the button has been held since wake
        wake_start = time.ticks_ms()
        btn = hardware.create_button()
        # Wait a bit to see if it's a long press
        while time.ticks_diff(time.ticks_ms(), wake_start) < config.LONG_PRESS_MS:
            if not btn.is_pressed():
                # Released before long press - treat as short press
                b.decrement()
                _save(storage, b)
                display.render_blister(b)
                display.show()
                _enter_deep_sleep(power)
                return
            machine.idle()
        # If we get here, button still held -> long press -> wakeup setup
        b.setup_mode = blister.Blister.SETUP_WAKEUP
        _save(storage, b)
        _run_wakeup_setup(b, display, storage, power, time_source)

    # Render current blister state
    display.render_blister(b)
    display.show()

    # Enter normal interactive mode (wait for presses)
    _run_normal_mode(b, display, storage, power, time_source)

    # After normal mode interaction, render and sleep
    display.render_blister(b)
    display.show()
    _enter_deep_sleep(power)


main()