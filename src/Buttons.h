#pragma once
#include <Arduino.h>

// Explicit-GPIO buttons on the S3's front (11) + side (12) pins. Active-low
// (idle HIGH, pressed LOW) — confirmed from the boot logs. Fixed polarity (not
// idle-sampled) so it stays correct even when a button is HELD at boot, which is
// exactly the case on a deep-sleep button-wake.
class Buttons {
public:
  Buttons(uint8_t pinFront, uint8_t pinSide) : _pin{pinFront, pinSide} {}
  void begin();
  void update();                  // call each loop
  bool pressed(uint8_t pin);      // true once per press (debounced edge)
  uint32_t heldMs(uint8_t pin);   // 0 if idle, else ms since press-down
private:
  int idx(uint8_t pin) const { return pin==_pin[0]?0:pin==_pin[1]?1:-1; }
  uint8_t  _pin[2];
  bool     _down[2]   = {false, false};
  uint32_t _downAt[2] = {0, 0};
  bool     _edge[2]   = {false, false};
};
