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
#define CMD_WRITE_VCOM        0x2C
#define CMD_BORDER_WAVEFORM   0x3C
#define CMD_WRITE_RAM_X       0x44
#define CMD_WRITE_RAM_Y       0x45
#define CMD_WRITE_RAM_X_PTR   0x4E
#define CMD_WRITE_RAM_Y_PTR   0x4F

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
    // Use FSPI (SPI2) on S3; Arduino SPI defaults to FSPI if we begin with custom pins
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
        delay(10);
    }
    return true;
}

void DisplaySSD1680::writeBytes(const uint8_t* data, size_t len) {
    if (!_csPerByte) {
        digitalWrite(EPD_CS, LOW);
        _spi->transfer((void*)data, len);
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
    // knock out corners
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
    int outer = r;
    int inner = r - t;
    int outerSq = outer * outer;
    int innerSq = (inner > 0) ? inner * inner : -1;
    for (int dy = -outer; dy <= outer; dy++) {
        int y2 = dy * dy;
        int dxOuter = (int)__builtin_sqrtf((float)(outerSq - y2));
        int dxInner = 0;
        if (innerSq >= 0) dxInner = (int)__builtin_sqrtf((float)(innerSq - y2));
        // left and right ring segments
        for (int dx = -dxOuter; dx <= -dxInner; dx++)
            setPixel(cx + dx, cy + dy, color);
        for (int dx = dxInner; dx <= dxOuter; dx++)
            setPixel(cx + dx, cy + dy, color);
        if (innerSq < 0) {
            // t >= r: solid disk already covered by both loops overlapping
        }
    }
    if (innerSq < 0) fillCircle(cx, cy, outer, color);
}

void DisplaySSD1680::nativeBuffer(uint8_t* out) const {
    int nstride = (_nativeW + 7) / 8;
    memset(out, 0xFF, nstride * _nativeH);
    int visibleNativeW = EPD_VISIBLE_WIDTH; // 122 of 128 controller columns
    for (int ny = 0; ny < _nativeH; ny++) {
        int row = ny * nstride;
        for (int nx = 0; nx < _nativeW; nx++) {
            int vx, vy;
            if (_rotation == 90) {
                // landscape: x <- native y, y <- visible native x (dead cols 122..127)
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

void DisplaySSD1680::show() {
    uint32_t started = millis();
    if (_waitBefore) waitBusy();
    int nstride = (_nativeW + 7) / 8;
    size_t nbytes = nstride * _nativeH;
    uint8_t* native = (uint8_t*)malloc(nbytes);
    if (!native) return;
    nativeBuffer(native);
    sendCmd(CMD_WRITE_RAM_BW, native, nbytes);
    free(native);
    uint8_t seq = _updateSeq;
    sendCmd(CMD_DISPLAY_UPDATE_SEQ, &seq, 1);
    sendCmd(CMD_MASTER_ACTIVATION);
    const char* state = "async";
    if (_waitAfter) {
        bool ok = waitBusy();
        state = ok ? "ok" : "BUSY timeout";
    }
    if (_debug) {
        Serial.printf("[epd] show: %u ms (%s)\n", (unsigned)(millis() - started), state);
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

void DisplaySSD1680::renderWakeupTime(int hour) {
    clear();
    char timeStr[6];
    snprintf(timeStr, sizeof(timeStr), "%02d:00", hour);
    int scale = max(1, _height / 30);
    int charW = 5*scale + scale;
    //int charH = 7*scale;
    int totalW = (int)strlen(timeStr) * charW - scale;
    int x0 = (_width - totalW)/2;
    int y0 = (_height - 7*scale)/2;
    for (size_t i = 0; i < strlen(timeStr); i++) {
        int x = x0 + i*charW;
        drawBigChar(x, y0, timeStr[i], BLACK, scale);
    }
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
