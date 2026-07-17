#include "Store.h"

// Ported from the Resident StoreDriver, minus the Lua/Resident glue.
// NVS schema, fixed-array masks, and the D/W/M/C/S serial protocol are unchanged.
static constexpr const char* NS   = "cb";
static constexpr const char* BKEY = "beads";
static constexpr const char* MKEY = "masks";

static void setName(Store::Mask& m, const String& s) {
  strncpy(m.name, s.c_str(), sizeof(m.name) - 1);
  m.name[sizeof(m.name) - 1] = '\0';
}

// ---- lifecycle ----
void Store::begin() {
  _prefs.begin(NS, false);

  // beads
  _beads.clear();
  if (_prefs.isKey(BKEY)) {
    String blob = _prefs.getString(BKEY, "");
    int start = 0;
    while (start < (int)blob.length()) {
      int nl = blob.indexOf('\n', start); if (nl < 0) nl = blob.length();
      String line = blob.substring(start, nl); start = nl + 1;
      if (!line.length()) continue;
      // fields: name|r|g|b|e|ep|mintId|withId|withMask  (trailing fields optional)
      String parts[9]; int np=0, st=0;
      for (int i=0;i<=(int)line.length() && np<9;i++)
        if (i==(int)line.length()||line[i]=='|'){ parts[np++]=line.substring(st,i); st=i+1; }
      if (np < 5) continue;
      Bead b; b.name=parts[0]; b.r=parts[1].toInt(); b.g=parts[2].toInt(); b.b=parts[3].toInt();
      b.e=(uint32_t)parts[4].toInt();
      if (np>5) b.ep=(uint32_t)parts[5].toInt();
      if (np>6) b.mintId=parts[6];
      if (np>7) b.withId=parts[7];
      if (np>8) b.withMask=parts[8];
      _beads.push_back(b);
    }
  }

  // masks
  _maskCount = 0;
  if (_prefs.isKey(MKEY)) {
    String blob = _prefs.getString(MKEY, "");
    int start = 0;
    while (start < (int)blob.length() && _maskCount < MAX_MASKS) {
      int nl = blob.indexOf('\n', start); if (nl < 0) nl = blob.length();
      String line = blob.substring(start, nl); start = nl + 1;
      if (!line.length()) continue;
      int p1=line.indexOf('|'), p2=line.indexOf('|',p1+1), p3=line.indexOf('|',p2+1);
      if (p1<0||p2<0||p3<0) continue;
      Mask& m = _masks[_maskCount];
      setName(m, line.substring(0,p1));
      m.r=line.substring(p1+1,p2).toInt(); m.g=line.substring(p2+1,p3).toInt(); m.b=line.substring(p3+1).toInt();
      _maskCount++;
    }
  }
  if (_maskCount == 0) {                       // self-healing seed (built in the fixed array)
    auto add = [this](const char* nm, int r, int g, int b) {
      if (_maskCount >= MAX_MASKS) return;
      Mask& m = _masks[_maskCount];
      strncpy(m.name, nm, sizeof(m.name)-1); m.name[sizeof(m.name)-1]='\0';
      m.r=r; m.g=g; m.b=b; _maskCount++;
    };
    add("solarpunk",127,191,160); add("opera",212,175,90); add("punk",230,40,120);
    persistMasks();
  }
  // 128-bit pseudonymous device id (generated once). NEW nvs key "devid" so any
  // legacy 32-bit "did" is ignored -> a clean fresh identity, as intended.
  if (_prefs.isKey("devid")) {
    String d = _prefs.getString("devid", "");
    strncpy(_deviceId, d.c_str(), 32); _deviceId[32] = 0;
  } else {
    snprintf(_deviceId, sizeof(_deviceId), "%08x%08x%08x%08x",
             (unsigned)esp_random(), (unsigned)esp_random(),
             (unsigned)esp_random(), (unsigned)esp_random());
    _prefs.putString("devid", _deviceId);
  }
  _bootEpoch = _prefs.getUInt("epoch", 0);   // loaded here; bumped by newEpoch() on cold boot

  Serial.printf("Store: %d beads, %d masks, deviceId=%s epoch=%u\n", (int)_beads.size(), _maskCount, _deviceId, (unsigned)_bootEpoch);
}

void Store::persistBeads() {
  String blob;
  for (auto& b : _beads) { blob+=b.name; blob+='|'; blob+=String(b.r); blob+='|'; blob+=String(b.g);
    blob+='|'; blob+=String(b.b); blob+='|'; blob+=String(b.e); blob+='|'; blob+=String(b.ep);
    blob+='|'; blob+=b.mintId; blob+='|'; blob+=b.withId; blob+='|'; blob+=b.withMask; blob+='\n'; }
  _prefs.putString(BKEY, blob);
}
void Store::persistMasks() {
  String blob;
  for (int i=0;i<_maskCount;i++){ Mask& m=_masks[i]; blob+=m.name; blob+='|'; blob+=String(m.r);
    blob+='|'; blob+=String(m.g); blob+='|'; blob+=String(m.b); blob+='\n'; }
  _prefs.putString(MKEY, blob);
}

// ---- beads ----
int  Store::beadCount() const { return (int)_beads.size(); }
void Store::beadColor(int i, int& r, int& g, int& b) const {
  if (i<0||i>=(int)_beads.size()){ r=g=b=0; return; }
  r=_beads[i].r; g=_beads[i].g; b=_beads[i].b;
}
void Store::newEpoch() { _bootEpoch++; _prefs.putUInt("epoch", _bootEpoch); }

void Store::addBead(int maskIndex, const char* mintId, const char* withId, const char* withMask) {
  if (maskIndex<0||maskIndex>=_maskCount) return;
  Bead b; b.name=_masks[maskIndex].name; b.r=_masks[maskIndex].r; b.g=_masks[maskIndex].g; b.b=_masks[maskIndex].b;
  b.e  = (uint32_t)time(nullptr);   // elapsed seconds since the anchor (cold boot)
  b.ep = _bootEpoch;                // which power-session this bead was minted in
  if (mintId)   b.mintId   = mintId;
  if (withId)   b.withId   = withId;
  if (withMask) b.withMask = withMask;
  _beads.push_back(b); persistBeads();
}

// ---- masks ----
int Store::maskCount() const { return _maskCount; }
const Store::Mask& Store::mask(int i) const { return _masks[i]; }

// ---- serial protocol (D dump beads / W dump masks / M..'.' set masks / C clear / S nvs) ----
void Store::update() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c=='\r') continue;
    if (c=='\n') { processLine(_line); _line=""; }
    else if (_line.length()<220) _line += c;
  }
}
void Store::processLine(const String& line) {
  if (line=="D") {
    Serial.println("---BEADS-BEGIN---");
    Serial.printf("---DEVICE %s---\n", _deviceId);
    Serial.printf("---NOW %u EPOCH %u---\n", (unsigned)time(nullptr), (unsigned)_bootEpoch);   // anchor + epoch
    for (size_t i=0;i<_beads.size();i++){ const Bead& b=_beads[i];
      if (b.withId.length())
        Serial.printf("{\"seq\":%u,\"mask\":\"%s\",\"r\":%d,\"g\":%d,\"b\":%d,\"e\":%u,\"ep\":%u,\"mintId\":\"%s\",\"with\":{\"id\":\"%s\",\"mask\":\"%s\"}}\n",
                      (unsigned)(i+1),b.name.c_str(),b.r,b.g,b.b,(unsigned)b.e,(unsigned)b.ep,b.mintId.c_str(),b.withId.c_str(),b.withMask.c_str());
      else
        Serial.printf("{\"seq\":%u,\"mask\":\"%s\",\"r\":%d,\"g\":%d,\"b\":%d,\"e\":%u,\"ep\":%u,\"mintId\":\"%s\"}\n",
                      (unsigned)(i+1),b.name.c_str(),b.r,b.g,b.b,(unsigned)b.e,(unsigned)b.ep,b.mintId.c_str()); }
    Serial.println("---BEADS-END---"); return;
  }
  if (line=="W") {
    Serial.println("---MASKS-DUMP-BEGIN---");
    for (int i=0;i<_maskCount;i++){ const Mask& m=_masks[i];
      Serial.printf("{\"name\":\"%s\",\"r\":%d,\"g\":%d,\"b\":%d}\n", m.name, m.r, m.g, m.b); }
    Serial.println("---MASKS-DUMP-END---"); return;
  }
  if (line=="M") { _pendingCount=0; _inMaskMode=true; return; }
  if (line==".") {
    if (_inMaskMode) { for (int i=0;i<_pendingCount;i++) _masks[i]=_pending[i];
      _maskCount=_pendingCount; persistMasks(); _inMaskMode=false;
      Serial.printf("---MASKS-OK %d---\n", _maskCount); }
    return;
  }
  if (_inMaskMode && _pendingCount<MAX_MASKS) {
    int p1=line.indexOf('|'), p2=line.indexOf('|',p1+1), p3=line.indexOf('|',p2+1);
    if (p1>0&&p2>p1&&p3>p2){ Mask& m=_pending[_pendingCount]; setName(m,line.substring(0,p1));
      m.r=line.substring(p1+1,p2).toInt(); m.g=line.substring(p2+1,p3).toInt(); m.b=line.substring(p3+1).toInt();
      _pendingCount++; }
    return;
  }
  if (line.length()>0 && line[0]=='C') {
    int want=line.substring(1).toInt(), have=(int)_beads.size();
    if (want==have){ _beads.clear(); _prefs.remove(BKEY); Serial.printf("---CLEAR-OK %d---\n", have); }
    else Serial.printf("---CLEAR-REFUSED have=%d want=%d---\n", have, want);
    return;
  }
}
