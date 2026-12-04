#pragma once
#include <Arduino.h>
#include "Config.h"

class Button {
public:
    Button(int pin = BTN_PIN, bool activeLow = BTN_ACTIVE_LOW)
        : _pin(pin), _activeLow(activeLow) {
        // GPIO34-39 are input-only with no internal pull-up on ESP32;
        // LilyGO T5 Button 1 (GPIO39) has an external pull-up on the board.
        if (_pin >= 34 && _pin <= 39) pinMode(_pin, INPUT);
        else pinMode(_pin, INPUT_PULLUP);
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
