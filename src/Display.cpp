#include "Display.h"
#include <M5Unified.h>

static constexpr int BEAD        = 9;
static constexpr int GAP         = 12;
static constexpr int FALL_FRAMES = 4;
static constexpr int BOUNCE      = 8;
static constexpr int HEADER_H    = 60;   // top area (battery row + large mask name)

static int perRow(int W)  { int r = (W - 12) / GAP; return r < 1 ? 1 : r; }
static int headerBottom() { return HEADER_H; }
static uint16_t c565(int r,int g,int b){ return M5.Display.color565(r,g,b); }

// Largest text size (1..cap) whose rendered width fits maxW. Default font = 6px/char.
static int fitText(const char* s, int maxW, int cap) {
  int len = (int)strlen(s); if (len < 1) len = 1;
  for (int sz = cap; sz >= 1; sz--) if (len * 6 * sz <= maxW) return sz;
  return 1;
}

static void slot(int i, int W, int H, int& x, int& y) {
  int col = i % perRow(W), row = i / perRow(W);
  x = 6 + col*GAP;
  y = (H - 6 - BEAD) - row*GAP;
}

// Bead view: large white mask name, larger battery + bolt (top-right), and the
// bead pile climbing from the bottom. No count — beads just accumulate.
static void drawScene(const Store& store, int maskIndex, bool skipLast) {
  auto& d = M5.Display;
  int W = d.width(), H = d.height();
  d.fillScreen(c565(14,12,20));

  // battery %, top-right, size 2 — colour-coded on the dark background (high contrast)
  int batt = M5.Power.getBatteryLevel();
  char bs[8]; snprintf(bs, sizeof(bs), "%d%%", batt);
  const int BSZ = 2;
  int bw = (int)strlen(bs) * 6 * BSZ;
  uint16_t bcol = (batt > 50) ? c565(120,200,130) : (batt > 20) ? c565(224,184,86) : c565(224,90,90);
  d.setTextSize(BSZ); d.setTextColor(bcol); d.setCursor(W - 6 - bw, 6); d.print(bs);

  // charging bolt (scaled up), left of the %, only on external power
  if (M5.Power.getVBUSVoltage() > 4000) {
    int gx = W - 6 - bw - 15, gy = 6;
    uint16_t gc = c565(255, 210, 90);
    d.fillTriangle(gx + 7, gy,      gx,      gy + 10, gx + 5, gy + 10, gc);
    d.fillTriangle(gx + 5, gy + 8,  gx + 10, gy + 8,  gx + 3, gy + 18, gc);
  }

  // mask name — large + WHITE, full width, below the battery row
  const Store::Mask& m = store.mask(maskIndex);
  int msz = fitText(m.name, W - 12, 3);
  d.setTextSize(msz); d.setTextColor(c565(255,255,255)); d.setCursor(6, 30); d.print(m.name);

  // the pile
  int hb = headerBottom();
  int n = store.beadCount();
  int last = skipLast ? n - 2 : n - 1;
  for (int i = 0; i <= last; i++) {
    int r,g,b; store.beadColor(i, r, g, b);
    int x, y; slot(i, W, H, x, y);
    if (y > hb) d.fillRect(x, y, BEAD, BEAD, c565(r,g,b));
  }
}

void Display::begin() {
  M5.Display.setTextWrap(false);
  M5.Display.setTextDatum(top_left);
}

void Display::drawPile(const Store& store, int maskIndex) {
  drawScene(store, maskIndex, false);
}

// Full-screen mask picker: the mask's colour fills the screen, its name shown
// LARGE and centred in WHITE (high contrast, legible on any hue). Shown while
// switching, then main.cpp returns to the bead view 1.5s after the last tap.
void Display::drawMaskPicker(const Store& store, int maskIndex) {
  auto& d = M5.Display;
  int W = d.width(), H = d.height();
  const Store::Mask& m = store.mask(maskIndex);
  d.fillScreen(c565(m.r, m.g, m.b));
  int sz = fitText(m.name, W - 12, 5);
  int tw = (int)strlen(m.name) * 6 * sz, th = 8 * sz;
  d.setTextSize(sz); d.setTextColor(c565(255,255,255));
  d.setCursor((W - tw) / 2, (H - th) / 2);
  d.print(m.name);
}

void Display::drawFill(const Store& store, int maskIndex, float frac) {
  auto& d = M5.Display;
  int W = d.width(), H = d.height();
  const Store::Mask& m = store.mask(maskIndex);
  d.fillScreen(c565(14,12,20));
  int fh = (int)(H * frac);
  if (fh > 0) d.fillRect(0, H - fh, W, fh, c565(m.r,m.g,m.b));
  int sz = fitText(m.name, W - 12, 3);
  d.setTextSize(sz); d.setTextColor(c565(255,255,255)); d.setCursor(6, 6); d.print(m.name);
}

void Display::playMintAnimation(const Store& store, int maskIndex) {
  auto& d = M5.Display;
  const Store::Mask& m = store.mask(maskIndex);
  int W = d.width(), H = d.height();
  d.fillScreen(c565((m.r+255)/2, (m.g+255)/2, (m.b+255)/2));
  M5.Speaker.tone(1400, 120);
  delay(120);
  int n = store.beadCount();
  if (n <= 0) return;
  int fx, fy; slot(n - 1, W, H, fx, fy);
  int yStart = headerBottom();
  int r, g, b; store.beadColor(n - 1, r, g, b);
  const int LAST = FALL_FRAMES + 2;
  for (int f = 1; f <= LAST; f++) {
    int y;
    if (f <= FALL_FRAMES) { float t = (float)f / FALL_FRAMES; y = (int)(yStart + (fy - yStart) * (t * t)); }
    else if (f == FALL_FRAMES + 1) y = fy - BOUNCE;
    else y = fy;
    drawScene(store, maskIndex, true);
    d.fillRect(fx, y, BEAD, BEAD, c565(r, g, b));
    delay(30);
  }
}
