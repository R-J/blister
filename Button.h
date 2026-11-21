#pragma once
#include <Arduino.h>
#include "Config.h"

class Button {
public:
    Button(int pin = BTN_PIN, bool activeLow = BTN_ACTIVE_LOW)
        : _pin(pin), _activeLow(activeLow) {
        pinMode(_pin, INPUT_PULLUP);
    }
    bool isPressed() const {
        int v = digitalRead(_pin);
        return _activeLow ? (v == LOW) : (v == HIGH);
    }
    bool waitForRelease(uint32_t timeoutMs = 0) const {
        uint32_t start = millis();
        while (isPressed()) {
            if (timeoutMs && (millis() - start) >= timeoutMs) return false;
            delay(10);
        }
        return true;
    }
private:
    int _pin;
    bool _activeLow;
};
