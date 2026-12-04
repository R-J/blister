#include "Display.h"
#include "Blister.h"

// SSD1680 commands
#define CMD_DRIVER_OUTPUT     0x01
#define CMD_DEEP_SLEEP        0x10
#define CMD_DATA_ENTRY        0x11
#define CMD_SW_RESET          0x12
#define CMD_MASTER_ACTIVATION 0x20
#define CMD_DISPLAY_UPDATE_CTL 0x21
#define CMD_DISPLAY_UPDATE_SEQ 0x22
#define CMD_WRITE_RAM_BW      0x24
#define CMD_WRITE_RAM_PREV    0x26
#define CMD_WRITE_VCOM        0x2C
#define CMD_BORDER_WAVEFORM   0x3C
#define CMD_WRITE_LUT         0x32
#define CMD_WRITE_RAM_X       0x44
#define CMD_WRITE_RAM_Y       0x45
#define CMD_WRITE_RAM_X_PTR   0x4E
#define CMD_WRITE_RAM_Y_PTR   0x4F

// DEPG0213BN partial LUT (GxEPD2_213_BN / TTGO DKE)
static const uint8_t kPartialLut[] = {
    0x0, 0x40, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x80, 0x80, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x40, 0x40, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x80, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0A, 0x0, 0x0, 0x0, 0x0, 0x0, 0x2,
    0x1, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x1, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x0, 0x0, 0x0,
};

DisplaySSD1680::DisplaySSD1680(int w, int h)
    : _width(w), _height(h),
      _nativeW(EPD_NATIVE_WIDTH), _nativeH(EPD_NATIVE_HEIGHT),
      _rotation(EPD_ROTATION % 360), _updateSeq(EPD_UPDATE_SEQ),
      _csPerByte(EPD_CS_PER_BYTE), _busyTimeout(EPD_BUSY_TIMEOUT_MS),
      _waitBefore(EPD_WAIT_BEFORE_UPDATE), _waitAfter(EPD_WAIT_AFTER_UPDATE),
      _debug(EPD_DEBUG) {
    _stride = (_width + 7) / 8;
    _buf = (uint8_t*)malloc(_stride * _height);
    if (_buf) memset(_buf, 0xFF, _stride * _height);
    int nstride = (_nativeW + 7) / 8;
    _prev = (uint8_t*)malloc(nstride * _nativeH);
    if (_prev) memset(_prev, 0xFF, nstride * _nativeH);
    _spi = &SPI;
}

void DisplaySSD1680::panelPower(bool on) {
    if (EPD_PWR < 0) return;
    pinMode(EPD_PWR, OUTPUT);
    digitalWrite(EPD_PWR, on ? HIGH : LOW);
    if (on) delay(10);
}

void DisplaySSD1680::begin() {
    panelPower(true);
    pinMode(EPD_DC, OUTPUT);
    pinMode(EPD_CS, OUTPUT);
    pinMode(EPD_RST, OUTPUT);
    pinMode(EPD_BUSY, INPUT);
    digitalWrite(EPD_CS, HIGH);
    digitalWrite(EPD_RST, HIGH);

    SPI.begin(EPD_SCK, EPD_MISO, EPD_MOSI, EPD_CS);
    SPI.setFrequency(4000000);
    initDisplay();
}

void DisplaySSD1680::initDisplay() {
    digitalWrite(EPD_RST, LOW);
    delay(20);
    digitalWrite(EPD_RST, HIGH);
    delay(20);
    waitBusy();

    sendCmd(CMD_SW_RESET);
    delay(10);
    waitBusy();

    uint8_t d1[] = {EPD_GATE_HIGH, EPD_GATE_LOW, 0x00};
    sendCmd(CMD_DRIVER_OUTPUT, d1, 3);
    uint8_t d2[] = {0x03};
    sendCmd(CMD_DATA_ENTRY, d2, 1);

    uint8_t dx[] = {0x00, (uint8_t)((_nativeW / 8) - 1)};
    sendCmd(CMD_WRITE_RAM_X, dx, 2);
    int yMax = _nativeH - 1;
    uint8_t dy[] = {0x00, 0x00, (uint8_t)(yMax & 0xFF), (uint8_t)((yMax >> 8) & 0xFF)};
    sendCmd(CMD_WRITE_RAM_Y, dy, 4);

    uint8_t db[] = {0x05};
    sendCmd(CMD_BORDER_WAVEFORM, db, 1);
    uint8_t du[] = {0x00, 0x80};
    sendCmd(CMD_DISPLAY_UPDATE_CTL, du, 2);
    uint8_t ts[] = {0x80};
    sendCmd(0x18, ts, 1); // read built-in temperature sensor
    uint8_t px[] = {0x00};
    sendCmd(CMD_WRITE_RAM_X_PTR, px, 1);
    uint8_t py[] = {0x00, 0x00};
    sendCmd(CMD_WRITE_RAM_Y_PTR, py, 2);
    waitBusy();
}

bool DisplaySSD1680::waitBusy(uint32_t timeoutMs) {
    if (timeoutMs == 0) timeoutMs = _busyTimeout;
    uint32_t start = millis();
    while (digitalRead(EPD_BUSY) == HIGH) {
        if ((millis() - start) >= timeoutMs) {
            if (_debug) Serial.printf("[epd] BUSY timeout after %u ms\n", (unsigned)timeoutMs);
            return false;
        }
        if (_busyPoll) _busyPoll();
        delay(5);
    }
    return true;
}

void DisplaySSD1680::writeBytes(const uint8_t* data, size_t len) {
    if (!_csPerByte) {
        digitalWrite(EPD_CS, LOW);
        // transfer(void*) can scribble the source; copy if it might be in flash
        if ((uintptr_t)data >= 0x3F400000 && (uintptr_t)data < 0x40000000) {
            uint8_t* tmp = (uint8_t*)malloc(len);
            if (tmp) {
                memcpy(tmp, data, len);
                _spi->transfer(tmp, len);
                free(tmp);
            } else {
                _spi->transfer((void*)data, len);
            }
        } else {
            _spi->transfer((void*)data, len);
        }
        digitalWrite(EPD_CS, HIGH);
        return;
    }
    for (size_t i = 0; i < len; i++) {
        _one[0] = data[i];
        digitalWrite(EPD_CS, LOW);
        _spi->transfer(_one, 1);
        digitalWrite(EPD_CS, HIGH);
    }
}

void DisplaySSD1680::sendCmd(uint8_t cmd, const uint8_t* data, size_t len) {
    digitalWrite(EPD_DC, LOW);
    writeBytes(&cmd, 1);
    if (data && len) {
        digitalWrite(EPD_DC, HIGH);
        writeBytes(data, len);
    }
}

void DisplaySSD1680::clear() {
    memset(_buf, 0xFF, _stride * _height);
}

void DisplaySSD1680::setPixel(int x, int y, uint8_t color) {
    if (x < 0 || x >= _width || y < 0 || y >= _height) return;
    int idx = y * _stride + (x >> 3);
    uint8_t bit = 0x80 >> (x & 7);
    if (color == BLACK) _buf[idx] &= ~bit;
    else _buf[idx] |= bit;
}

void DisplaySSD1680::fillRect(int x, int y, int w, int h, uint8_t color) {
    for (int py = y; py < y + h; py++)
        for (int px = x; px < x + w; px++)
            setPixel(px, py, color);
}

void DisplaySSD1680::fillRounded(int x, int y, int w, int h, int r, uint8_t color) {
    fillRect(x, y, w, h, color);
    fillRect(x, y, r, r, WHITE);
    fillRect(x + w - r, y, r, r, WHITE);
    fillRect(x, y + h - r, r, r, WHITE);
    fillRect(x + w - r, y + h - r, r, r, WHITE);
}

void DisplaySSD1680::outlineRounded(int x, int y, int w, int h, int r, uint8_t color, int t) {
    fillRounded(x, y, w, h, r, color);
    fillRounded(x + t, y + t, w - 2*t, h - 2*t, (r > t ? r - t : 0), WHITE);
}

void DisplaySSD1680::fillCircle(int cx, int cy, int r, uint8_t color) {
    if (r <= 0) return;
    int rr = r * r;
    for (int dy = -r; dy <= r; dy++) {
        int dx = (int)__builtin_sqrtf((float)(rr - dy * dy));
        fillRect(cx - dx, cy + dy, 2 * dx + 1, 1, color);
    }
}

void DisplaySSD1680::outlineCircle(int cx, int cy, int r, uint8_t color, int t) {
    if (r <= 0) return;
    if (t < 1) t = 1;
    if (t >= r) { fillCircle(cx, cy, r, color); return; }
    int outer = r;
    int inner = r - t;
    int outerSq = outer * outer;
    int innerSq = inner * inner;
    for (int dy = -outer; dy <= outer; dy++) {
        int y2 = dy * dy;
        int dxOuter = (int)__builtin_sqrtf((float)(outerSq - y2));
        int dxInner = (innerSq >= y2) ? (int)__builtin_sqrtf((float)(innerSq - y2)) : 0;
        if (innerSq < y2) dxInner = 0;
        for (int dx = -dxOuter; dx <= -dxInner; dx++)
            setPixel(cx + dx, cy + dy, color);
        for (int dx = dxInner; dx <= dxOuter; dx++)
            setPixel(cx + dx, cy + dy, color);
    }
}

void DisplaySSD1680::nativeBuffer(uint8_t* out) const {
    int nstride = (_nativeW + 7) / 8;
    memset(out, 0xFF, nstride * _nativeH);
    int visibleNativeW = EPD_VISIBLE_WIDTH;
    for (int ny = 0; ny < _nativeH; ny++) {
        int row = ny * nstride;
        for (int nx = 0; nx < _nativeW; nx++) {
            int vx, vy;
            if (_rotation == 90) {
                vx = ny;
                vy = (visibleNativeW - 1) - nx;
            } else if (_rotation == 270) {
                vx = _nativeH - 1 - ny;
                vy = nx;
            } else if (_rotation == 180) {
                vx = _nativeW - 1 - nx;
                vy = _nativeH - 1 - ny;
            } else {
                vx = nx;
                vy = ny;
            }
            if (vx < 0 || vx >= _width || vy < 0 || vy >= _height) continue;
            int vidx = vy * _stride + (vx >> 3);
            if (!(_buf[vidx] & (0x80 >> (vx & 7)))) {
                out[row + (nx >> 3)] &= ~(0x80 >> (nx & 7));
            }
        }
    }
}

void DisplaySSD1680::setRamWindow() {
    uint8_t dx[] = {0x00, (uint8_t)((_nativeW / 8) - 1)};
    sendCmd(CMD_WRITE_RAM_X, dx, 2);
    int yMax = _nativeH - 1;
    uint8_t dy[] = {0x00, 0x00, (uint8_t)(yMax & 0xFF), (uint8_t)((yMax >> 8) & 0xFF)};
    sendCmd(CMD_WRITE_RAM_Y, dy, 4);
    uint8_t px[] = {0x00};
    sendCmd(CMD_WRITE_RAM_X_PTR, px, 1);
    uint8_t py[] = {0x00, 0x00};
    sendCmd(CMD_WRITE_RAM_Y_PTR, py, 2);
}

void DisplaySSD1680::ensurePartialLut() {
    if (_partialReady) return;
    // SPI.transfer(void*) may write into the buffer — LUT must live in RAM, not flash
    uint8_t lut[sizeof(kPartialLut)];
    memcpy(lut, kPartialLut, sizeof(kPartialLut));
    sendCmd(CMD_WRITE_LUT, lut, sizeof(lut));
    // power on for partial (GxEPD2 _PowerOn)
    uint8_t on[] = {0xF8};
    sendCmd(CMD_DISPLAY_UPDATE_SEQ, on, 1);
    sendCmd(CMD_MASTER_ACTIVATION);
    waitBusy();
    _partialReady = true;
}

void DisplaySSD1680::writeRamBw(const uint8_t* data, size_t len) {
    setRamWindow();
    sendCmd(CMD_WRITE_RAM_BW, data, len);
}

void DisplaySSD1680::writeRamPrev(const uint8_t* data, size_t len) {
    setRamWindow();
    sendCmd(CMD_WRITE_RAM_PREV, data, len);
}

void DisplaySSD1680::seedPrevious() {
    if (!_prev) return;
    nativeBuffer(_prev);
    _hasPrev = true;
}

void DisplaySSD1680::show(bool partial) {
    uint32_t started = millis();
    if (_waitBefore) waitBusy();
    int nstride = (_nativeW + 7) / 8;
    size_t nbytes = nstride * _nativeH;
    uint8_t* native = (uint8_t*)malloc(nbytes);
    if (!native) return;
    nativeBuffer(native);

    // A differential partial update is only valid if we know the previous
    // frame. Otherwise the controller sees "no change" and leaves the old
    // image on the panel -> ghosting. Fall back to a clean full refresh.
    bool usePartial = partial && _prev && _hasPrev;

    const char* state = "async";
    if (usePartial) {
        ensurePartialLut();
        // differential: previous frame in 0x26, new in 0x24
        writeRamPrev(_prev, nbytes);
        writeRamBw(native, nbytes);
        uint8_t seq = EPD_UPDATE_SEQ_PARTIAL;
        sendCmd(CMD_DISPLAY_UPDATE_SEQ, &seq, 1);
        sendCmd(CMD_MASTER_ACTIVATION);
        if (_waitAfter) {
            bool ok = waitBusy();
            state = ok ? "partial" : "BUSY timeout";
        }
        memcpy(_prev, native, nbytes);
        _hasPrev = true;
    } else {
        // full Mode 1 — cleans ghosting; may flash once
        writeRamBw(native, nbytes);
        if (_prev) {
            writeRamPrev(native, nbytes);
            memcpy(_prev, native, nbytes);
            _hasPrev = true;
        }
        // a full update reloads the OTP waveform; partial LUT must be rewritten
        _partialReady = false;
        uint8_t seq = _updateSeq;
        sendCmd(CMD_DISPLAY_UPDATE_SEQ, &seq, 1);
        sendCmd(CMD_MASTER_ACTIVATION);
        if (_waitAfter) {
            bool ok = waitBusy();
            state = ok ? "full" : "BUSY timeout";
        }
    }
    free(native);
    if (_debug) {
        Serial.printf("[epd] show %s: %u ms (%s)\n",
                      usePartial ? "partial" : "full",
                      (unsigned)(millis() - started), state);
    }
}

void DisplaySSD1680::sleep() {
    uint8_t d = 0x01;
    sendCmd(CMD_DEEP_SLEEP, &d, 1);
    panelPower(false);
}

void DisplaySSD1680::renderBlister(const Blister& b) {
    clear();
    int rows[PILL_COUNT], cols[PILL_COUNT];
    int n = b.slots(rows, cols);
    int gap = PILL_GAP;
    int margin = PILL_MARGIN;
    int availW = _width - 2*margin;
    int availH = _height - 2*margin;
    int cellW = (availW - (BLISTER_COLS - 1)*gap) / BLISTER_COLS;
    int cellH = (availH - (BLISTER_ROWS - 1)*gap) / BLISTER_ROWS;
    int gridW = BLISTER_COLS * (cellW + gap) - gap;
    int gridH = BLISTER_ROWS * (cellH + gap) - gap;
    int x0 = (_width - gridW)/2;
    int y0 = (_height - gridH)/2;
    int diam = min(cellW, cellH);
    if (diam < 4) diam = 4;
    int r = diam / 2;
    for (int i = 0; i < n; i++) {
        int cellX = x0 + cols[i]*(cellW+gap);
        int cellY = y0 + rows[i]*(cellH+gap);
        int cx = cellX + cellW/2;
        int cy = cellY + cellH/2;
        if (b.filled[i]) fillCircle(cx, cy, r, BLACK);
        else outlineCircle(cx, cy, r, BLACK, PILL_OUTLINE);
    }
}

int DisplaySSD1680::bigTextWidth(const char* s, int scale) const {
    int n = (int)strlen(s);
    if (n <= 0) return 0;
    return n * (5 * scale + scale) - scale;
}

void DisplaySSD1680::drawBigText(int x, int y, const char* s, uint8_t color, int scale) {
    int charW = 5 * scale + scale;
    for (size_t i = 0; i < strlen(s); i++) {
        drawBigChar(x + (int)i * charW, y, s[i], color, scale);
    }
}

void DisplaySSD1680::renderTime(int hour, int min, bool editMin, const char* title) {
    clear();
    char timeStr[6];
    snprintf(timeStr, sizeof(timeStr), "%02d:%02d", hour, min);
    int scale = max(1, _height / 30);
    int charW = 5 * scale + scale;
    int totalW = (int)strlen(timeStr) * charW - scale;
    int x0 = (_width - totalW) / 2;
    int y0 = (_height - 7 * scale) / 2 + (title ? -scale : 0);
    drawBigText(x0, y0, timeStr, BLACK, scale);

    // underline the field being edited
    int fieldW = 2 * charW - scale; // "HH" or "MM"
    int underlineY = y0 + 7 * scale + 2;
    int ux = editMin ? (x0 + 3 * charW - scale) : x0;
    // colon is at position 2: x0 + 2*charW .. +5*scale
    fillRect(ux, underlineY, fieldW, 2, BLACK);

    if (title) {
        int tscale = max(1, _height / 50);
        int tw = bigTextWidth(title, tscale);
        // small labels use same big font; place above
        int ty = 4;
        if (ty + 7 * tscale < y0 - 2)
            drawBigText((_width - tw) / 2, ty, title, BLACK, tscale);
    }
}

void DisplaySSD1680::renderMenu(int index) {
    clear();
    // two settings: clock time and the daily switch-over time
    const char* items[] = {"1 UHRZEIT", "2 UMSTELLUNG"};
    const int count = 2;
    int scale = max(1, _height / 40);
    int rowH = 7 * scale + 8;
    int y = (_height - count * rowH) / 2 + 2;
    for (int i = 0; i < count; i++) {
        int tw = bigTextWidth(items[i], scale);
        int x = (_width - tw) / 2;
        drawBigText(x, y + i * rowH, items[i], BLACK, scale);
        if (i == index) {
            // selection bar left of text
            fillRect(x - 8, y + i * rowH, 4, 7 * scale, BLACK);
            fillRect(x - 8, y + i * rowH + 7 * scale + 2, tw + 8, 2, BLACK);
        }
    }
}

void DisplaySSD1680::renderEmptyHint() {
    clear();
    const char* s = "LEER";
    int scale = max(2, _height / 20);
    int tw = bigTextWidth(s, scale);
    drawBigText((_width - tw) / 2, (_height - 7 * scale) / 2, s, BLACK, scale);
}

void DisplaySSD1680::drawBigChar(int x, int y, char ch, uint8_t color, int scale) {
    const struct { char c; uint8_t g[5]; } font[] = {
        {'0', {0x3E,0x51,0x49,0x45,0x3E}},
        {'1', {0x00,0x42,0x7F,0x40,0x00}},
        {'2', {0x42,0x61,0x51,0x49,0x46}},
        {'3', {0x21,0x41,0x45,0x4B,0x31}},
        {'4', {0x18,0x14,0x12,0x7F,0x10}},
        {'5', {0x27,0x45,0x45,0x45,0x39}},
        {'6', {0x3C,0x4A,0x49,0x49,0x30}},
        {'7', {0x01,0x71,0x09,0x05,0x03}},
        {'8', {0x36,0x49,0x49,0x49,0x36}},
        {'9', {0x06,0x49,0x49,0x29,0x1E}},
        {':', {0x00,0x36,0x36,0x00,0x00}},
        {' ', {0x00,0x00,0x00,0x00,0x00}},
        {'Z', {0x41,0x61,0x51,0x49,0x46}},
        {'E', {0x7F,0x49,0x49,0x49,0x41}},
        {'I', {0x00,0x41,0x7F,0x41,0x00}},
        {'T', {0x01,0x01,0x7F,0x01,0x01}},
        {'A', {0x7E,0x11,0x11,0x11,0x7E}},
        {'U', {0x3F,0x40,0x40,0x40,0x3F}},
        {'O', {0x3E,0x41,0x41,0x41,0x3E}},
        {'H', {0x7F,0x08,0x08,0x08,0x7F}},
        {'M', {0x7F,0x02,0x0C,0x02,0x7F}},
        {'S', {0x46,0x49,0x49,0x49,0x31}},
        {'N', {0x7F,0x04,0x08,0x10,0x7F}},
        {'+', {0x08,0x08,0x3E,0x08,0x08}},
        {'G', {0x3E,0x41,0x49,0x49,0x7A}},
        {'1', {0x00,0x42,0x7F,0x40,0x00}},
        {'2', {0x42,0x61,0x51,0x49,0x46}},
        {'3', {0x21,0x41,0x45,0x4B,0x31}},
        {'L', {0x7F,0x40,0x40,0x40,0x40}},
        {'R', {0x7F,0x09,0x19,0x29,0x46}},
    };
    const uint8_t* glyph = nullptr;
    for (auto &f: font) if (f.c == ch) { glyph = f.g; break; }
    static const uint8_t empty[5]={0,0,0,0,0};
    if (!glyph) glyph = empty;
    for (int col=0; col<5; col++) {
        uint8_t bits = glyph[col];
        for (int row=0; row<7; row++) if (bits & (1<<row)) {
            fillRect(x + col*scale, y + row*scale, scale, scale, color);
        }
    }
}
