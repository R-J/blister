#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "Config.h"

class Blister; // forward

class DisplaySSD1680 {
public:
    static const uint8_t BLACK = 0;
    static const uint8_t WHITE = 1;

    DisplaySSD1680(int w = EPD_WIDTH, int h = EPD_HEIGHT);
    void begin();

    void clear();
    // full: clean refresh (may flash). partial: fast UI update, no full-screen flash.
    // Falls back to a full refresh automatically when no previous frame exists.
    void show(bool partial = false);
    void sleep();

    // Capture the current framebuffer as the previously displayed image without
    // touching the panel (used after wake to enable flash-free partial updates).
    void seedPrevious();
    bool hasPrevious() const { return _hasPrev; }

    // polled while waiting for BUSY so button presses are not lost
    typedef void (*BusyPollFn)();
    void setBusyPoll(BusyPollFn fn) { _busyPoll = fn; }

    void renderBlister(const Blister& b);
    void renderTime(int hour, int min, bool editMin, const char* title);
    void renderMenu(int index);
    void renderEmptyHint();

    // low level drawing in visible (landscape) coords
    void setPixel(int x, int y, uint8_t color);
    void fillRect(int x, int y, int w, int h, uint8_t color);
    void fillRounded(int x, int y, int w, int h, int r, uint8_t color);
    void outlineRounded(int x, int y, int w, int h, int r, uint8_t color, int t = 1);
    void fillCircle(int cx, int cy, int r, uint8_t color);
    void outlineCircle(int cx, int cy, int r, uint8_t color, int t = 1);

private:
    int _width, _height;
    int _nativeW, _nativeH;
    int _rotation;
    uint8_t _updateSeq;
    bool _csPerByte;
    uint32_t _busyTimeout;
    bool _waitBefore;
    bool _waitAfter;
    bool _debug;
    bool _partialReady = false;
    bool _hasPrev = false;
    uint8_t* _prev = nullptr; // previous native frame for differential partial

    int _stride;
    uint8_t* _buf;
    SPIClass* _spi;
    uint8_t _one[1];
    BusyPollFn _busyPoll = nullptr;

    void initDisplay();
    bool waitBusy(uint32_t timeoutMs = 0);
    void writeBytes(const uint8_t* data, size_t len);
    void sendCmd(uint8_t cmd, const uint8_t* data = nullptr, size_t len = 0);
    void nativeBuffer(uint8_t* out) const;
    void drawBigChar(int x, int y, char ch, uint8_t color, int scale);
    void drawBigText(int x, int y, const char* s, uint8_t color, int scale);
    int bigTextWidth(const char* s, int scale) const;
    void panelPower(bool on);
    void setRamWindow();
    void ensurePartialLut();
    void writeRamBw(const uint8_t* data, size_t len);
    void writeRamPrev(const uint8_t* data, size_t len);
};
