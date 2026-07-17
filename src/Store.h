#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <vector>

// Bead + mask persistence, ported from the Resident StoreDriver with the Lua and
// Resident glue removed. NVS schema, FIXED-ARRAY masks (the vector<Mask> crash fix),
// and the D/W/M/C/S serial protocol all carry over verbatim.
class Store {
public:
  struct Mask { char name[24]; int r, g, b; };

  void begin();                       // open NVS, restore beads + wardrobe, seed defaults if empty
  void update();                      // service the serial line protocol (D/W/M/C/S) — call each loop

  int  beadCount() const;
  void beadColor(int i, int& r, int& g, int& b) const;
  void addBead(int maskIndex, const char* mintId,
               const char* withId = nullptr, const char* withMask = nullptr);  // stamps elapsed+epoch, persists

  int  maskCount() const;
  const Mask& mask(int i) const;

  const char* deviceId() const { return _deviceId; }   // 128-bit pseudonymous device id (NOT a DID)
  uint32_t epoch() const { return _bootEpoch; }
  void newEpoch();                                       // bump the cold-boot epoch (call on cold boot only)

private:
  struct Bead { String name; int r, g, b; uint32_t e; uint32_t ep; String mintId; String withId; String withMask; };
  static constexpr int MAX_MASKS = 16;

  std::vector<Bead> _beads;
  Mask _masks[MAX_MASKS];   int _maskCount   = 0;
  Mask _pending[MAX_MASKS]; int _pendingCount = 0;
  bool _inMaskMode = false;
  Preferences _prefs;
  char _deviceId[33] = {0};
  uint32_t _bootEpoch = 0;
  String _line;                       // serial accumulator

  void persistBeads();
  void persistMasks();
  void processLine(const String& line);
};
