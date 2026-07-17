#pragma once
#include <Arduino.h>

// ESP-NOW device-to-device tag. During a hold window each totem broadcasts a
// beacon {deviceId, mask, colour, heard, nonce} and listens for nearby totems.
// A SYMMETRIC mutual tag (each heard the other and named it back) yields a
// SHARED mintId = SHA-256(min(nonceA,nonceB) || max(nonceA,nonceB))[0..15] —
// order-independent and unforgeable, the join key for both people's encounter beads.
namespace Link {
  struct Tag { char id[33]; char mask[24]; uint8_t r, g, b; char mintId[33]; };
  void begin(const char* myId);            // one-time init (myId = 32-hex deviceId)
  void openWindow();                        // hold begins: fresh nonce, reset state
  void update(const char* mask, uint8_t r, uint8_t g, uint8_t b);  // broadcast (rate-limited) + listen
  bool mutualPeer(Tag& out);                // true if a symmetric mutual tag was confirmed
  void closeWindow();
}
