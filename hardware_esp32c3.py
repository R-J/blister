"""ESP32-C3 hardware implementation for the blister device.

ESP32-C3 specific features:
- RTC GPIO pins for deep sleep wakeup
- RTC backup memory for state persistence across deep sleep
- ESP32-specific wake_on_gpio
- NTP time sync via WiFi
"""

import machine
import time
import socket
import network
import esp32
import config
from hardware import Button, Display, TimeSource, Storage, Power, HardwareFactory
from hardware_generic import GenericDisplay


class ESP32C3Button(Button):
    def __init__(self, pin_num: int, active_low: bool):
        # ESP32-C3 RTC GPIOs: 0-5, 10-17, 19-21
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


class ESP32C3TimeSource(TimeSource):
    def __init__(self):
        self.wlan = None
        self._last_sync_month = 0

    def connect_wlan(self):
        if self.wlan is None:
            self.wlan = network.WLAN()
            self.wlan.active(True)
        if not self.wlan.isconnected():
            self.wlan.connect(config.WIFI_SSID, config.WIFI_PASSWORD)
            while not self.wlan.isconnected():
                time.sleep_ms(50)
        return self.wlan

    def fetch_unix_time(self):
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.settimeout(10)
        # Resolve NTP host from config
        addr = socket.getaddrinfo(config.NTP_SERVER, config.NTP_PORT)[0][-1]
        request = b"\x23\x00\x00\x00\x00\x00\x00\x00" + b"\x00\x00\x00\x00\x00\x00\x00\x00"
        sock.sendto(request, addr)
        data, _ = sock.recvfrom(1024)
        # Server transmit timestamp (T3), seconds since NTP epoch (1900)
        t3 = (data[16] << 24) | (data[17] << 16) | (data[18] << 8) | data[19]
        unix_time = t3 - 2208988800
        sock.close()
        return int(unix_time)

    def sync(self):
        self.connect_wlan()
        unix_time = self.fetch_unix_time()
        # Set RTC
        rtc = machine.RTC()
        rtc.datetime(time.localtime(unix_time))
        return rtc.datetime()

    def now(self):
        rtc = machine.RTC()
        return rtc.datetime()

    def should_sync(self, last_sync_month: int) -> bool:
        if config.SYNC_INTERVAL_MONTHS <= 0:
            return True
        now = self.now()
        current_month = now[0] * 12 + now[1]  # year * 12 + month
        return (current_month - last_sync_month) >= config.SYNC_INTERVAL_MONTHS


class ESP32C3Storage(Storage):
    """Uses ESP32 RTC backup memory (survives deep sleep)."""

    def __init__(self):
        try:
            self.mem = machine.mem_backup()
        except AttributeError:
            # Older ports / chips: use the classic ESP32 RTC slow memory.
            import esp32
            self.mem = esp32.RTC_SLOW_MEM

    def save(self, blister_state):
        mask = 0
        for i, filled in enumerate(blister_state.filled):
            if filled:
                mask |= (1 << i)
        self.mem[0] = (mask >> 16) & 0xFF
        self.mem[1] = (mask >> 8) & 0xFF
        self.mem[2] = mask & 0xFF
        self.mem[3] = blister_state.setup_mode
        self.mem[4] = (blister_state.last_day // 10000) & 0xFF
        self.mem[5] = ((blister_state.last_day // 100) % 100) & 0xFF
        self.mem[6] = blister_state.last_day % 100
        self.mem[7] = blister_state.wakeup_hour
        self.mem[8] = (blister_state.last_sync_month >> 8) & 0xFF
        self.mem[9] = blister_state.last_sync_month & 0xFF

    def load(self):
        mask = (self.mem[0] << 16) | (self.mem[1] << 8) | self.mem[2]
        filled = [(mask >> i) & 1 == 1 for i in range(config.PILL_COUNT)]
        setup_mode = self.mem[3]
        last_day = self.mem[4] * 10000 + self.mem[5] * 100 + self.mem[6]
        wakeup_hour = self.mem[7] if self.mem[7] <= 23 else config.DEFAULT_WAKEUP_HOUR
        last_sync_month = (self.mem[8] << 8) | self.mem[9]
        return (filled, setup_mode, last_day, wakeup_hour, last_sync_month)


class ESP32C3Power(Power):
    def __init__(self):
        self.btn_pin = config.BTN_PIN

    def deep_sleep(self, duration_ms: int):
        btn = machine.Pin(self.btn_pin, machine.Pin.IN, machine.Pin.PULL_UP)
        if config.SLEEP_GPIO_WAKE:
            try:
                # ESP32-C3/S2/S3 style API.
                esp32.wake_on_gpio((btn,), esp32.WAKEUP_ALL_LOW)
            except AttributeError:
                # Classic ESP32 style API.
                esp32.wake_on_ext0(btn, esp32.WAKEUP_ALL_LOW)
        machine.deepsleep(duration_ms)

    def configure_wakeup_pin(self, pin, level_low: bool):
        level = esp32.WAKEUP_ALL_LOW if level_low else esp32.WAKEUP_ANY_HIGH
        try:
            esp32.wake_on_gpio((pin,), level)
        except AttributeError:
            esp32.wake_on_ext0(pin, level)

    def reset_cause(self) -> int:
        return machine.reset_cause()

    def wake_reason(self) -> int:
        return machine.wake_reason()

    def DEEPSLEEP_RESET(self) -> int:
        return machine.DEEPSLEEP_RESET

    def WAKEUP_PIN(self) -> int:
        # MicroPython calls this constant PIN_WAKE (not WAKEUP_PIN).
        return getattr(machine, "PIN_WAKE", 3)


class ESP32C3Factory(HardwareFactory):
    def create_button(self) -> Button:
        return ESP32C3Button(config.BTN_PIN, config.BTN_ACTIVE_LOW)

    def create_display(self) -> Display:
        return GenericDisplay(config.EPD_WIDTH, config.EPD_HEIGHT)

    def create_time_source(self) -> TimeSource:
        return ESP32C3TimeSource()

    def create_storage(self) -> Storage:
        return ESP32C3Storage()

    def create_power(self) -> Power:
        return ESP32C3Power()