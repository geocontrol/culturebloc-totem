#include "Link.h"
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_random.h>
#include <mbedtls/sha256.h>
#include <string.h>
#include <stdio.h>

static constexpr uint32_t LINK_MAGIC = 0xC0FFEE11;   // bumped: 128-bit id + nonce layout
static constexpr uint32_t SEND_MS    = 150;
static constexpr uint8_t  CHANNEL    = 1;
static const uint8_t BCAST[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};

struct __attribute__((packed)) Beacon {
  uint32_t magic;
  char     id[33];        // my deviceId (32 hex)
  char     mask[24];
  uint8_t  r, g, b;
  char     heard[33];     // deviceId of the peer I've heard (empty = none yet)
  uint8_t  nonce[16];     // my per-window nonce (128-bit)
};

static char    _myId[33]     = {0};
static uint8_t _myNonce[16]  = {0};
static bool    _windowOpen   = false;
static char    _heardId[33]  = {0};
static bool    _mutual       = false;
static char    _mId[33]      = {0};
static char    _mMask[24]    = {0};
static uint8_t _mR=0,_mG=0,_mB=0;
static char    _mMintId[33]  = {0};
static uint32_t _lastSend    = 0;

static void hex16(const uint8_t* b, char* out33) {
  for (int i=0;i<16;i++) sprintf(out33 + i*2, "%02x", b[i]);
  out33[32] = 0;
}

// Shared mintId = first 16 bytes of SHA-256(sorted(nonceA,nonceB)), hex-encoded.
// Sorting makes it order-independent (both sides compute the same value); the hash
// makes it unforgeable — committing your nonce second gains you nothing.
static void sharedMintId(const uint8_t* na, const uint8_t* nb, char* out33) {
  const uint8_t* lo = (memcmp(na, nb, 16) <= 0) ? na : nb;
  const uint8_t* hi = (lo == na) ? nb : na;
  uint8_t buf[32]; memcpy(buf, lo, 16); memcpy(buf+16, hi, 16);
  uint8_t dig[32]; mbedtls_sha256(buf, 32, dig, 0);   // 0 = SHA-256 (not 224)
  hex16(dig, out33);
}

static void onRecv(const uint8_t* mac, const uint8_t* data, int len) {
  if (!_windowOpen || len < (int)sizeof(Beacon)) return;
  Beacon b; memcpy(&b, data, sizeof(Beacon));
  if (b.magic != LINK_MAGIC) return;
  if (strncmp(b.id, _myId, sizeof(b.id)) == 0) return;     // ignore self
  strncpy(_heardId, b.id, sizeof(_heardId));               // (no RSSI in this SDK; track last heard)
  // SYMMETRIC: the peer named me back -> mutual tag; derive the shared mintId
  if (strncmp(b.heard, _myId, sizeof(b.heard)) == 0) {
    _mutual = true;
    strncpy(_mId, b.id, sizeof(_mId));
    strncpy(_mMask, b.mask, sizeof(_mMask));
    _mR = b.r; _mG = b.g; _mB = b.b;
    sharedMintId(_myNonce, b.nonce, _mMintId);
  }
}

void Link::begin(const char* myId) {
  strncpy(_myId, myId, sizeof(_myId)-1);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) { Serial.println("[link] esp_now_init failed"); return; }
  esp_now_register_recv_cb(onRecv);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BCAST, 6);
  peer.channel = CHANNEL; peer.encrypt = false;
  esp_now_add_peer(&peer);
  Serial.printf("[link] ready id=%s ch=%d\n", _myId, CHANNEL);
}

void Link::openWindow() {
  _windowOpen = true;
  _heardId[0] = 0; _mutual = false; _mId[0] = 0; _mMintId[0] = 0; _lastSend = 0;
  esp_fill_random(_myNonce, sizeof(_myNonce));   // fresh nonce per hold
}

void Link::update(const char* mask, uint8_t r, uint8_t g, uint8_t b) {
  if (!_windowOpen) return;
  uint32_t now = millis();
  if (now - _lastSend < SEND_MS) return;
  _lastSend = now;
  Beacon bc; bc.magic = LINK_MAGIC;
  strncpy(bc.id, _myId, sizeof(bc.id));
  strncpy(bc.mask, mask, sizeof(bc.mask));
  bc.r = r; bc.g = g; bc.b = b;
  strncpy(bc.heard, _heardId, sizeof(bc.heard));
  memcpy(bc.nonce, _myNonce, sizeof(bc.nonce));
  esp_now_send(BCAST, (uint8_t*)&bc, sizeof(bc));
}

bool Link::mutualPeer(Tag& out) {
  if (!_mutual) return false;
  strncpy(out.id, _mId, sizeof(out.id));
  strncpy(out.mask, _mMask, sizeof(out.mask));
  out.r = _mR; out.g = _mG; out.b = _mB;
  strncpy(out.mintId, _mMintId, sizeof(out.mintId));
  return true;
}

void Link::closeWindow() { _windowOpen = false; }
