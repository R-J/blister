"""Hardware abstraction layer for the blister device.

This module defines the interfaces that hardware-specific implementations
must provide.  The main firmware code uses only these interfaces.

MicroPython does not ship the ``abc`` module, so the interfaces are plain
classes with ``NotImplementedError`` stubs instead of ``abc.ABC``.
"""


class Button:
    """Abstract button interface."""

    def is_pressed(self) -> bool:
        """Return True if button is currently pressed."""
        raise NotImplementedError

    def wait_for_release(self, timeout_ms: int = 0) -> bool:
        """Wait for button release. Returns True if released, False on timeout."""
        raise NotImplementedError


class Display:
    """Abstract display interface."""

    def clear(self):
        """Clear the display buffer."""
        raise NotImplementedError

    def show(self):
        """Send buffer to display."""
        raise NotImplementedError

    def render_blister(self, blister_state):
        """Render the blister state (filled/outlined pills)."""
        raise NotImplementedError

    def render_wakeup_time(self, hour: int):
        """Render wakeup time setup screen (HH:00)."""
        raise NotImplementedError


class TimeSource:
    """Abstract time source interface."""

    def sync(self):
        """Sync time from network. Returns local time tuple."""
        raise NotImplementedError

    def now(self):
        """Get current local time tuple without network sync."""
        raise NotImplementedError

    def should_sync(self, last_sync_month: int) -> bool:
        """Check if a sync is needed based on the last sync month."""
        raise NotImplementedError


class Storage:
    """Abstract persistent storage interface."""

    def save(self, blister_state):
        """Save blister state to persistent storage."""
        raise NotImplementedError

    def load(self):
        """Load blister state from persistent storage.
        Returns: (filled_list, setup_mode, last_day, wakeup_hour, last_sync_month)
        """
        raise NotImplementedError


class Power:
    """Abstract power management interface."""

    def deep_sleep(self, duration_ms: int):
        """Enter deep sleep for duration_ms milliseconds."""
        raise NotImplementedError

    def configure_wakeup_pin(self, pin, level_low: bool):
        """Configure GPIO wakeup from deep sleep."""
        raise NotImplementedError

    def reset_cause(self) -> int:
        """Return reset cause constant."""
        raise NotImplementedError

    def wake_reason(self) -> int:
        """Return wake reason constant."""
        raise NotImplementedError

    def DEEPSLEEP_RESET(self) -> int:
        """Constant for deep sleep reset cause."""
        raise NotImplementedError

    def WAKEUP_PIN(self) -> int:
        """Constant for pin wake reason."""
        raise NotImplementedError


class HardwareFactory:
    """Factory for creating hardware-specific implementations."""

    def create_button(self) -> Button:
        raise NotImplementedError

    def create_display(self) -> Display:
        raise NotImplementedError

    def create_time_source(self) -> TimeSource:
        raise NotImplementedError

    def create_storage(self) -> Storage:
        raise NotImplementedError

    def create_power(self) -> Power:
        raise NotImplementedError


# Global factory instance (set by platform-specific code)
_factory = None


def set_factory(factory: HardwareFactory):
    global _factory
    _factory = factory


def get_factory() -> HardwareFactory:
    if _factory is None:
        raise RuntimeError("Hardware factory not initialized. Call set_factory() first.")
    return _factory


def create_button() -> Button:
    return get_factory().create_button()


def create_display() -> Display:
    return get_factory().create_display()


def create_time_source() -> TimeSource:
    return get_factory().create_time_source()


def create_storage() -> Storage:
    return get_factory().create_storage()


def create_power() -> Power:
    return get_factory().create_power()
