#pragma once
#include "Store.h"

// All drawing, ported from the Lua draw functions to M5GFX (M5.Display).
// The fill/seal/drop-settle maths is a direct translation of the Lua.
class Display {
public:
  void begin();
  void drawPile(const Store& store, int maskIndex);              // resting: large mask name, battery, bead pile
  void drawMaskPicker(const Store& store, int maskIndex);        // full-screen picker: colour fill, big white name
  void drawFill(const Store& store, int maskIndex, float frac);  // rising flood during the hold
  void playMintAnimation(const Store& store, int maskIndex);     // seal flash -> drop -> settle (blocking, ~1s)
};
