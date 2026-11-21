"""E-ink (epaper) display driver for the blister device."""

import machine
from machine import SPI, Pin

import config


# 5x7 pixel font for digits 0-9 and colon (base font)
FONT_5X7 = {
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


class EPD:
    INK = 0x00
    WHITE = 0xFF

    def __init__(self, width, height, bus, sck, mosi, miso, dc, cs):
        self.width = width
        self.height = height
        self.pill_w = config.PILL_W
        self.pill_h = config.PILL_H
        self.pill_gap = config.PILL_GAP
        self.pill_margin = config.PILL_MARGIN
        self.radius = config.PILL_RADIUS
        self.spi = SPI(bus, baudrate=1000000, sck=sck, mosi=mosi, miso=miso)
        self.spi.init(baudrate=1000000)
        self.dc = Pin(dc, Pin.OUT)
        self.cs = Pin(cs, Pin.OUT)
        self.buf = bytearray()
        for _i in range(width * height):
            self.buf.append(255)
        self.init()

    def _transfer(self, is_data, payload):
        self.cs.value(0)
        self.dc.value(1 if is_data else 0)
        self.spi.write(payload)
        self.cs.value(1)

    def _command(self, payload):
        self._transfer(0, payload)

    def _data(self, payload):
        self._transfer(1, payload)

    def init(self):
        # Panel specific init sequence - tune to the attached e-ink panel.
        self._command(b"\x00\x0f")
        self._command(b"\x00\x0f")
        self._data(b"\x00")

    def clear(self):
        for i in range(len(self.buf)):
            self.buf[i] = 255

    def show(self):
        self._transfer(1, self.buf)

    def _set(self, x, y, color):
        if 0 <= x < self.width and 0 <= y < self.height:
            self.buf[y * self.width + x] = color

    def fill_rect(self, x, y, w, h, color):
        for px in range(x, x + w):
            for py in range(y, y + h):
                self._set(px, py, color)

    def fill_rounded(self, x, y, w, h, r, color):
        self.fill_rect(x, y, w, h, color)
        corners = [
            (x, y, r, r),
            (x + w - r, y, r, r),
            (x, y + h - r, r, r),
            (x + w - r, y + h - r, r, r),
        ]
        for (cx, cy, cw, ch) in corners:
            self.fill_rect(cx, cy, cw, ch, self.WHITE)

    def outline_rounded(self, x, y, w, h, r, color, t=1, bg=WHITE):
        self.fill_rounded(x, y, w, h, r, color)
        self.fill_rounded(x + t, y + t, w - (2 * t), h - (2 * t), max(r - t, 0), bg)

    def render(self, b):
        self.clear()
        slots = b.slots()
        cols = config.BLISTER_COLS
        rows = config.BLISTER_ROWS
        grid_w = cols * (self.pill_w + self.pill_gap) - self.pill_gap
        grid_h = rows * (self.pill_h + self.pill_gap) - self.pill_gap
        x0 = int((self.width - grid_w) / 2)
        y0 = int((self.height - grid_h) / 2)
        for i in range(len(slots)):
            row = slots[i][0]
            col = slots[i][1]
            x = x0 + (col * (self.pill_w + self.pill_gap))
            y = y0 + (row * (self.pill_h + self.pill_gap))
            if b.filled[i]:
                self.fill_rounded(x, y, self.pill_w, self.pill_h, self.radius, self.INK)
            else:
                self.outline_rounded(x, y, self.pill_w, self.pill_h, self.radius, self.INK)
        self.show()

    def render_wakeup_time(self, hour):
        """Render wakeup time setup screen: HH:00 with big LCD-style numbers."""
        self.clear()
        time_str = "{:02d}:00".format(hour)
        # Scale factor for big numbers (3x = 15x21 per char)
        scale = 3
        char_w = 5 * scale + scale  # 5 cols + 1 col spacing
        total_w = len(time_str) * char_w - scale
        x0 = int((self.width - total_w) / 2)
        y0 = int((self.height - 7 * scale) / 2)
        for i, ch in enumerate(time_str):
            x = x0 + i * char_w
            self._draw_big_char(x, y0, ch, self.INK, scale)
        self.show()

    def _draw_big_char(self, x, y, ch, color, scale):
        """Draw a character scaled up by 'scale' factor (LCD style)."""
        glyph = FONT_5X7.get(ch, [0, 0, 0, 0, 0])
        for col in range(5):
            bits = glyph[col]
            for row in range(7):
                if bits & (1 << row):
                    # Draw a scale x scale block for each pixel
                    self.fill_rect(
                        x + col * scale,
                        y + row * scale,
                        scale,
                        scale,
                        color
                    )
