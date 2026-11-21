"""SSD1680 e-Paper display implementation for the blister device.

This driver targets the 2.9" 296x128 black/white e-Paper module (SSD1680
controller), which is also the panel emulated by Wokwi's
``board-epaper-2in9`` part.

The controller RAM is portrait (128 x 296 by default).  The application
draws in landscape (296 x 128); the buffer is rotated into the native RAM
layout in :meth:`show`.  Geometry and rotation are configured in
``config.py``:

    EPD_WIDTH / EPD_HEIGHT                visible (landscape) size
    EPD_NATIVE_WIDTH / EPD_NATIVE_HEIGHT  controller RAM (portrait) size
    EPD_ROTATION                          90 (default), 0, 180 or 270

Pinout used by the Wokwi diagram (ESP32-S3-DevKitC-1):

    SCK   GPIO12
    DIN   GPIO11 (MOSI)
    CS    GPIO10
    DC    GPIO9
    RST   GPIO8
    BUSY  GPIO7
    VCC   3V3
    GND   GND

Adjust the pins in ``config.py`` for your own board.

Wokwi's ``board-epaper-2in9`` is implemented by the ws29v2 custom chip.
That chip has a one-byte SPI buffer and does not re-arm the transaction
while CS stays low, so it only latches the *first* byte of a block write.
The Waveshare reference driver therefore pulses CS for every byte
(``digitalWrite(CS_PIN, LOW); SPI.transfer(data); digitalWrite(CS_PIN, HIGH);``)
and this driver does the same when ``EPD_CS_PER_BYTE`` is true (default).
Set it to ``False`` on real hardware if you prefer faster block writes.
"""

import machine
import time
import config
from hardware import Display


# SSD1680 command set (same commands used by Waveshare's epd2in9_V2 demo
# and by Wokwi's ws29v2 e-paper chip model).
CMD_DRIVER_OUTPUT = 0x01
CMD_DEEP_SLEEP = 0x10
CMD_DATA_ENTRY = 0x11
CMD_SW_RESET = 0x12
CMD_MASTER_ACTIVATION = 0x20
CMD_DISPLAY_UPDATE_CTL = 0x21
CMD_DISPLAY_UPDATE_SEQ = 0x22
CMD_WRITE_RAM_BW = 0x24
CMD_WRITE_RAM_RED = 0x26
CMD_WRITE_VCOM = 0x2C
CMD_BORDER_WAVEFORM = 0x3C
CMD_WRITE_RAM_X = 0x44
CMD_WRITE_RAM_Y = 0x45
CMD_WRITE_RAM_X_PTR = 0x4E
CMD_WRITE_RAM_Y_PTR = 0x4F


class WaveshareEPD(Display):
    """SSD1680 e-Paper display driver (black/white, full refresh)."""

    BLACK = 0
    WHITE = 1

    def __init__(self, width: int = None, height: int = None):
        self.width = width if width is not None else config.EPD_WIDTH
        self.height = height if height is not None else config.EPD_HEIGHT
        self.native_width = getattr(config, "EPD_NATIVE_WIDTH", self.width)
        self.native_height = getattr(config, "EPD_NATIVE_HEIGHT", self.height)
        self.rotation = getattr(config, "EPD_ROTATION", 90) % 360
        self.update_seq = getattr(config, "EPD_UPDATE_SEQ", 0xF7) & 0xFF
        # Wokwi's ws29v2 chip latches one byte per CS pulse.  Real SSD1680
        # panels accept a whole block with CS held low.
        self.cs_per_byte = getattr(config, "EPD_CS_PER_BYTE", True)
        self.busy_timeout = getattr(config, "EPD_BUSY_TIMEOUT_MS", 15000)
        self.wait_before_update = getattr(config, "EPD_WAIT_BEFORE_UPDATE", False)
        self.wait_after_update = getattr(config, "EPD_WAIT_AFTER_UPDATE", False)
        self.debug = getattr(config, "EPD_DEBUG", False)
        self._one = bytearray(1)

        # Visible framebuffer, 1 bit per pixel, MSB = leftmost pixel.
        self.stride = (self.width + 7) // 8
        self.buf = bytearray(self.stride * self.height)

        # SPI pins from config.
        self.spi_bus = getattr(config, "EPD_SPI_BUS", 2)
        self.sck_pin = getattr(config, "EPD_SCK", 18)
        self.mosi_pin = getattr(config, "EPD_MOSI", 23)
        self.miso_pin = getattr(config, "EPD_MISO", 19)
        self.dc_pin = getattr(config, "EPD_DC", 17)
        self.cs_pin = getattr(config, "EPD_CS", 5)
        self.rst_pin = getattr(config, "EPD_RST", 16)
        self.busy_pin = getattr(config, "EPD_BUSY", 4)

        self.spi = machine.SPI(
            self.spi_bus,
            baudrate=4000000,
            polarity=0,
            phase=0,
            sck=machine.Pin(self.sck_pin),
            mosi=machine.Pin(self.mosi_pin),
            miso=machine.Pin(self.miso_pin),
        )
        self.dc = machine.Pin(self.dc_pin, machine.Pin.OUT)
        self.cs = machine.Pin(self.cs_pin, machine.Pin.OUT, value=1)
        self.rst = machine.Pin(self.rst_pin, machine.Pin.OUT, value=1)
        self.busy = machine.Pin(self.busy_pin, machine.Pin.IN)

        self._init_display()

    # ------------------------------------------------------------------ init
    def _init_display(self):
        """Reset and configure the controller."""
        self.rst.value(0)
        time.sleep_ms(20)
        self.rst.value(1)
        time.sleep_ms(20)
        self._wait_busy()

        self._cmd(CMD_SW_RESET)
        self._wait_busy()

        # Driver output control: 296 gate lines.
        self._cmd(CMD_DRIVER_OUTPUT, bytes([0x27, 0x01, 0x00]))
        # Data entry mode: increment X then Y.
        self._cmd(CMD_DATA_ENTRY, b"\x03")

        # RAM window covers the whole native panel.  X is in bytes.
        self._cmd(
            CMD_WRITE_RAM_X,
            bytes([0x00, (self.native_width // 8) - 1]),
        )
        y_max = self.native_height - 1
        self._cmd(
            CMD_WRITE_RAM_Y,
            bytes([0x00, 0x00, y_max & 0xFF, (y_max >> 8) & 0xFF]),
        )

        self._cmd(CMD_BORDER_WAVEFORM, b"\x05")
        self._cmd(CMD_DISPLAY_UPDATE_CTL, b"\x00\x80")
        self._cmd(CMD_WRITE_RAM_X_PTR, b"\x00")
        self._cmd(CMD_WRITE_RAM_Y_PTR, b"\x00\x00")
        self._wait_busy()

    def _wait_busy(self, timeout_ms: int = None):
        """Wait for BUSY to go low (controller ready)."""
        if timeout_ms is None:
            timeout_ms = self.busy_timeout
        start = time.ticks_ms()
        while self.busy.value():
            if time.ticks_diff(time.ticks_ms(), start) >= timeout_ms:
                if self.debug:
                    print("[epd] BUSY timeout after {} ms".format(timeout_ms))
                return False
            time.sleep_ms(10)
        return True

    # --------------------------------------------------------------- SPI I/O
    def _write_bytes(self, data):
        """Send bytes to the controller.

        With ``cs_per_byte`` each byte gets its own CS pulse, which is what
        Wokwi's ws29v2 chip requires (it has a one-byte SPI buffer and does
        not re-arm while CS is low).
        """
        if not self.cs_per_byte:
            self.cs.value(0)
            self.spi.write(data)
            self.cs.value(1)
            return
        one = self._one
        for b in data:
            one[0] = b
            self.cs.value(0)
            self.spi.write(one)
            self.cs.value(1)

    def _cmd(self, cmd: int, data: bytes = None):
        self.dc.value(0)
        self._write_bytes(bytes([cmd]))
        if data:
            self.dc.value(1)
            self._write_bytes(data)

    # -------------------------------------------------------------- drawing
    def clear(self):
        """Clear the visible buffer to white."""
        self.buf[:] = b"\xFF" * len(self.buf)

    def _set(self, x: int, y: int, color: int):
        """Set a visible pixel.  color: 0 = black, 1 = white."""
        if 0 <= x < self.width and 0 <= y < self.height:
            idx = y * self.stride + (x >> 3)
            bit = 0x80 >> (x & 7)
            if color == self.BLACK:
                self.buf[idx] &= ~bit
            else:
                self.buf[idx] |= bit

    def fill_rect(self, x: int, y: int, w: int, h: int, color: int):
        for py in range(y, y + h):
            for px in range(x, x + w):
                self._set(px, py, color)

    def fill_rounded(self, x: int, y: int, w: int, h: int, r: int, color: int):
        self.fill_rect(x, y, w, h, color)
        # Knock out the four corner squares to fake rounded corners.
        corners = [
            (x, y, r, r),
            (x + w - r, y, r, r),
            (x, y + h - r, r, r),
            (x + w - r, y + h - r, r, r),
        ]
        for (cx, cy, cw, ch) in corners:
            self.fill_rect(cx, cy, cw, ch, self.WHITE)

    def outline_rounded(self, x: int, y: int, w: int, h: int, r: int,
                        color: int, t: int = 1, bg=None):
        bg = self.WHITE if bg is None else bg
        self.fill_rounded(x, y, w, h, r, color)
        self.fill_rounded(x + t, y + t, w - 2 * t, h - 2 * t,
                          max(r - t, 0), bg)

    # ------------------------------------------------------------- rotation
    def _native_buffer(self):
        """Rotate the visible buffer into the controller's portrait RAM."""
        nw = self.native_width
        nh = self.native_height
        nstride = (nw + 7) // 8
        out = bytearray(b"\xFF" * (nstride * nh))
        rot = self.rotation

        for ny in range(nh):
            row = ny * nstride
            for nx in range(nw):
                if rot == 90:
                    vx = ny
                    vy = nw - 1 - nx
                elif rot == 270:
                    vx = nh - 1 - ny
                    vy = nx
                elif rot == 180:
                    vx = nw - 1 - nx
                    vy = nh - 1 - ny
                else:
                    vx = nx
                    vy = ny

                if 0 <= vx < self.width and 0 <= vy < self.height:
                    vidx = vy * self.stride + (vx >> 3)
                    if not (self.buf[vidx] & (0x80 >> (vx & 7))):
                        # Visible pixel is black -> clear native RAM bit.
                        out[row + (nx >> 3)] &= ~(0x80 >> (nx & 7))
        return out

    # -------------------------------------------------------------- output
    def show(self):
        """Send the buffer to the display and refresh it."""
        started = time.ticks_ms()
        # Only wait for BUSY to go low if explicitly configured to do so.
        # Wokwi's ws29v2 chip drives BUSY on an internal timer and a long
        # wait here blocks the button loop for up to busy_timeout ms.
        if self.wait_before_update:
            self._wait_busy()
        native = self._native_buffer()
        self._cmd(CMD_WRITE_RAM_BW, native)
        self._cmd(CMD_DISPLAY_UPDATE_SEQ, bytes([self.update_seq]))
        self._cmd(CMD_MASTER_ACTIVATION)
        if self.wait_after_update:
            busy_ok = self._wait_busy()
            state = "ok" if busy_ok else "BUSY timeout"
        else:
            state = "async"
        if self.debug:
            print("[epd] show: {} ms ({})".format(
                time.ticks_diff(time.ticks_ms(), started), state))

    def sleep(self):
        """Put the controller into deep sleep."""
        self._cmd(CMD_DEEP_SLEEP, b"\x01")

    # ------------------------------------------------------------- screens
    def render_blister(self, blister_state):
        """Render the 7x3 blister grid (center skipped = 20 pills)."""
        self.clear()
        slots = blister_state.slots()

        cols = config.BLISTER_COLS
        rows = config.BLISTER_ROWS
        gap = config.PILL_GAP
        margin = config.PILL_MARGIN
        radius = config.PILL_RADIUS

        avail_w = self.width - 2 * margin
        avail_h = self.height - 2 * margin
        pill_w = (avail_w - (cols - 1) * gap) // cols
        pill_h = (avail_h - (rows - 1) * gap) // rows

        grid_w = cols * (pill_w + gap) - gap
        grid_h = rows * (pill_h + gap) - gap
        x0 = (self.width - grid_w) // 2
        y0 = (self.height - grid_h) // 2

        for i, (row, col) in enumerate(slots):
            x = x0 + col * (pill_w + gap)
            y = y0 + row * (pill_h + gap)
            if blister_state.filled[i]:
                self.fill_rounded(x, y, pill_w, pill_h, radius, self.BLACK)
            else:
                self.outline_rounded(x, y, pill_w, pill_h, radius, self.BLACK)

    def render_wakeup_time(self, hour: int):
        """Render the wakeup time as big LCD-style HH:00."""
        self.clear()
        time_str = "{:02d}:00".format(hour)

        scale = max(1, self.height // 30)
        char_w = 5 * scale + scale
        char_h = 7 * scale
        total_w = len(time_str) * char_w - scale
        x0 = (self.width - total_w) // 2
        y0 = (self.height - char_h) // 2

        for i, ch in enumerate(time_str):
            x = x0 + i * char_w
            self._draw_big_char(x, y0, ch, self.BLACK, scale)

    def _draw_big_char(self, x: int, y: int, ch: str, color: int, scale: int):
        """Draw a character from a scaled 5x7 font."""
        font = {
            '0': [0x3E, 0x51, 0x49, 0x45, 0x3E],
            '1': [0x00, 0x42, 0x7F, 0x40, 0x00],
            '2': [0x42, 0x61, 0x51, 0x49, 0x46],
            '3': [0x21, 0x41, 0x45, 0x4B, 0x31],
            '4': [0x18, 0x14, 0x12, 0x7F, 0x10],
            '5': [0x27, 0x45, 0x45, 0x45, 0x39],
            '6': [0x3C, 0x4A, 0x49, 0x49, 0x30],
            '7': [0x01, 0x71, 0x09, 0x05, 0x03],
            '8': [0x36, 0x49, 0x49, 0x49, 0x36],
            '9': [0x06, 0x49, 0x49, 0x29, 0x1E],
            ':': [0x00, 0x36, 0x36, 0x00, 0x00],
        }
        glyph = font.get(ch, [0, 0, 0, 0, 0])
        for col in range(5):
            bits = glyph[col]
            for row in range(7):
                if bits & (1 << row):
                    self.fill_rect(x + col * scale, y + row * scale,
                                   scale, scale, color)


class WaveshareFactory:
    """Factory for the SSD1680 display."""

    @staticmethod
    def create_display() -> Display:
        return WaveshareEPD(config.EPD_WIDTH, config.EPD_HEIGHT)
