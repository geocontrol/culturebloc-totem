#include "Buttons.h"

static constexpr uint32_t DEBOUNCE_MS = 25;

void Buttons::begin() {
  for (int i = 0; i < 2; i++) pinMode(_pin[i], INPUT_PULLUP);
}

void Buttons::update() {
  uint32_t now = millis();
  for (int i = 0; i < 2; i++) {
    bool active = (digitalRead(_pin[i]) == LOW);      // active-low: pressed = LOW
    if (active && !_down[i]) {
      if (now - _downAt[i] > DEBOUNCE_MS) { _down[i] = true; _downAt[i] = now; _edge[i] = true; }
    } else if (!active && _down[i]) {
      _down[i] = false;
    }
  }
}

bool Buttons::pressed(uint8_t pin) {
  int i = idx(pin); if (i < 0) return false;
  bool e = _edge[i]; _edge[i] = false; return e;
}

uint32_t Buttons::heldMs(uint8_t pin) {
  int i = idx(pin); if (i < 0 || !_down[i]) return 0;
  return millis() - _downAt[i];
}
