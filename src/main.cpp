// CultureBloc — Stage 3: RTC clock + power-source mode.
// The power source picks the behaviour: on USB it's "home" (stays awake, syncs
// the clock over WiFi, serves the Studio); on battery it's "field" (deep-sleeps
// between mints). The ESP32 system clock, set once at home, ticks through every
// deep sleep — so beads minted offline get real timestamps, not "?".
#include <M5Unified.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#include <time.h>
#include <sys/time.h>
#include <esp_random.h>
#include "Store.h"
#include "Display.h"
#include "Buttons.h"
#include "Link.h"

#if defined(BOARD_M5STICKS3)
static constexpr uint8_t BTN_MINT = 11, BTN_MASK = 12;
#else  // BOARD_M5STICK_C_PLUS2
static constexpr uint8_t BTN_MINT = 37, BTN_MASK = 39;
#endif

static constexpr uint32_t HOLD_MS = 3000;
static constexpr uint32_t IDLE_MS = 8000;


Store   store;
Display display;
Buttons buttons(BTN_MINT, BTN_MASK);

int  maskIndex   = 0;
bool minting     = false;
bool wasHolding  = false;
bool homeMode    = false;
bool flashSafe   = false;   // side button held at boot => never sleep (flash window)
bool tagged      = false;   // has a mutual tag flashed this hold?
char tagPeerId[33]  = {0};  // the peer captured this hold (for a shared bead)
char tagPeerMask[24]= {0};
char tagMintId[33]  = {0};  // shared mintId from the mutual tag
bool picking     = false;   // mask-picker takeover showing?
uint32_t pickUntil  = 0;    // return to bead view after this (1.5s after last tap)
uint32_t lastActivity = 0;

// --- RTC memory: survives deep sleep, wiped by power loss ---
RTC_DATA_ATTR uint32_t rtcMagic      = 0;
RTC_DATA_ATTR int      rtcMaskIndex  = 0;
static constexpr uint32_t RTC_MAGIC = 0xC0FFEE03;

// External power => home mode. Heuristic on the PMU charge state.
// NOTE: verify on your hardware — a full battery on USB may read "unknown" not
// "charging"; isCharging()'s exact semantics vary by PMU chip.
bool onExternalPower() {
  // USB present = ~5V on VBUS. The truthful signal: unlike charge state, it does
  // not oscillate when a full battery's charger cycles on/off while plugged in.
  return M5.Power.getVBUSVoltage() > 4000;   // millivolts
}

static void randHex128(char* out33) {
  snprintf(out33, 33, "%08x%08x%08x%08x",
           (unsigned)esp_random(), (unsigned)esp_random(),
           (unsigned)esp_random(), (unsigned)esp_random());
}

void goToSleep() {
  Serial.println("[sleep] idle -> deep sleep");
  Serial.flush();
  rtcMaskIndex = maskIndex;
  M5.Display.sleep();
  M5.Display.setBrightness(0);
  rtc_gpio_pullup_en((gpio_num_t)BTN_MINT);
  rtc_gpio_pulldown_dis((gpio_num_t)BTN_MINT);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)BTN_MINT, 0);
  esp_deep_sleep_start();
}

void setup() {
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  Serial.begin(115200);
  if (cause != ESP_SLEEP_WAKEUP_EXT0) delay(2000);   // cold boot: USB-CDC settle

  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setRotation(0);
  store.begin();
  buttons.begin();
  display.begin();

  delay(5);
  flashSafe = (digitalRead(BTN_MASK) == LOW);   // side button held at boot => stay awake for flashing

  // RTC memory: worn mask + clock-valid persist across sleep, reset on power loss
  if (rtcMagic == RTC_MAGIC) {
    maskIndex = rtcMaskIndex;
    if (maskIndex < 0 || maskIndex >= store.maskCount()) maskIndex = 0;
  } else {
    rtcMagic = RTC_MAGIC; maskIndex = 0;
    struct timeval tv = {0, 0}; settimeofday(&tv, nullptr);   // cold boot => anchor elapsed counter at 0
    store.newEpoch();                                         // and bump the boot epoch (cold boot only)
  }

  homeMode = onExternalPower();
  Serial.printf("[wake] cause=%s power=%s elapsed=%us mask=%d\n",
    cause == ESP_SLEEP_WAKEUP_EXT0 ? "button" : "cold-boot",
    homeMode ? "USB/home" : "battery/field",
    (unsigned)time(nullptr), maskIndex);

  Link::begin(store.deviceId());   // ESP-NOW ready for device-to-device tags

  if (flashSafe) Serial.println("[flash-safe] side held at boot -> won't sleep (flash window open)");

  display.drawPile(store, maskIndex);
  if (flashSafe) {
    M5.Display.fillRect(0, 0, M5.Display.width(), 18, M5.Display.color565(70, 25, 25));
    M5.Display.setTextColor(M5.Display.color565(255, 190, 190));
    M5.Display.setTextSize(1);
    M5.Display.setCursor(4, 5);
    M5.Display.print("FLASH SAFE");
  }
  lastActivity = millis();
}

void loop() {
  M5.update();
  buttons.update();
  if (Serial.available()) lastActivity = millis();
  store.update();

  // heartbeat: print status every 3s so it's visible whenever the monitor is
  // attached, regardless of boot timing. (Silence here => the device is asleep.)
  static uint32_t lastStatus = 0;
  if (millis() - lastStatus > 3000) {
    lastStatus = millis();
    Serial.printf("[status] mode=%s%s elapsed=%us beads=%d mask=%d\n",
      homeMode ? "home(USB)" : "field(batt)",
      flashSafe ? " +FLASHSAFE" : "",
      (unsigned)time(nullptr), store.beadCount(), maskIndex);
  }

  bool activity = false;

  if (buttons.pressed(BTN_MASK)) {
    if (store.maskCount() > 0) maskIndex = (maskIndex + 1) % store.maskCount();
    picking = true;
    pickUntil = millis() + 1500;              // 1.5s after THIS (last) tap
    display.drawMaskPicker(store, maskIndex); // big white name on the mask colour
    activity = true;
  }
  // leave the picker 1.5s after the last tap
  if (picking && (int32_t)(millis() - pickUntil) >= 0) {
    picking = false;
    display.drawPile(store, maskIndex);
  }

  uint32_t held = buttons.heldMs(BTN_MINT);
  bool holding = held > 0;
  if (holding) activity = true;

  if (holding && !wasHolding) { Link::openWindow(); tagged = false; tagPeerId[0] = 0; picking = false; }   // hold begins

  if (holding && !minting) {
    const Store::Mask& cm = store.mask(maskIndex);
    Link::update(cm.name, cm.r, cm.g, cm.b);                            // broadcast + listen

    if (!tagged) {                                                      // symmetric mutual tag?
      Link::Tag pt;
      if (Link::mutualPeer(pt)) {
        tagged = true;
        strncpy(tagPeerId, pt.id, sizeof(tagPeerId));
        strncpy(tagPeerMask, pt.mask, sizeof(tagPeerMask));
        strncpy(tagMintId, pt.mintId, sizeof(tagMintId));
        Serial.printf("[link] MUTUAL TAG: peer=%s mask=%s mintId=%s\n", pt.id, pt.mask, pt.mintId);
        M5.Display.fillScreen(M5.Display.color565(pt.r, pt.g, pt.b));   // flash the peer's colour
        M5.Speaker.tone(2000, 90);
        delay(450);
      }
    }

    float frac = (float)held / HOLD_MS;
    if (frac >= 1.0f) {
      minting = true;
      char mid[33];
      if (tagged && tagPeerId[0]) {
        strncpy(mid, tagMintId, sizeof(mid));                       // shared mintId from the tag
        store.addBead(maskIndex, mid, tagPeerId, tagPeerMask);      // "Mark & Jenny"
        Serial.printf("[link] SHARED bead mintId=%s with %s (%s)\n", mid, tagPeerId, tagPeerMask);
      } else {
        randHex128(mid);                                            // fresh solo mintId
        store.addBead(maskIndex, mid);
      }
      display.playMintAnimation(store, maskIndex);
      display.drawPile(store, maskIndex);
    } else {
      display.drawFill(store, maskIndex, frac);
    }
  } else if (!holding) {
    if (wasHolding) { Link::closeWindow(); if (!minting) display.drawPile(store, maskIndex); }
    minting = false;
  }
  wasHolding = holding;

  if (activity) lastActivity = millis();

  // PERMANENT FIX: re-evaluate the power source live. Previously homeMode was
  // only set once in setup(); booting on USB (to flash) then unplugging left it
  // stuck in home mode, so it never slept. Now a live unplug flips it to field.
  static uint32_t lastPowerCheck = 0;
  if (millis() - lastPowerCheck > 1000) {
    lastPowerCheck = millis();
    bool nowHome = onExternalPower();
    if (nowHome != homeMode) {
      homeMode = nowHome;
      lastActivity = millis();   // fresh idle window after a power change
      Serial.printf("[power] mode -> %s\n", homeMode ? "home(USB)" : "field(batt)");
    }
  }


  // field mode sleeps when idle; home mode (USB) stays awake for the Studio
  if (!flashSafe && !homeMode && !holding && !minting && !picking && (millis() - lastActivity > IDLE_MS)) {
    goToSleep();
  }

  delay(10);
}
