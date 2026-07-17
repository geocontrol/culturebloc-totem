# CultureBloc totem

A physical **"memory bead" totem**. You carry it to cultural events — galleries, gigs, screenings — and **hold the front button to mint a bead**: a marked moment. Each bead records the *mask* (persona) you were wearing, its colour, and *when*. Meet someone and **both press together** and the two totems recognise each other over radio and mint a **shared bead** — "we were here, together." Later you sync the beads to a companion web app, annotate them, and push them into a personal cultural graph (the "Spine").

Bare-metal firmware on ESP32 / M5Unified — no framework underneath. It deep-sleeps between uses (weeks of battery), wakes on a button, keeps time with no clock chip, and is local-first and offline-native by design.

---

## What it does

- **Mint a bead** — hold the front button ~3s; the screen floods with the mask colour and a bead drops into the pile.
- **Switch mask** — tap the side button for a full-screen picker (big, high-contrast); it settles back 1.5s after your last tap.
- **Mutual mint** — two people hold their front buttons together, in proximity; over ESP-NOW the totems perform a symmetric tag and *both* mint a shared bead recording the other's pseudonymous id + mask.
- **Sleep / wake** — deep-sleeps on battery after a short idle; the wake-press flows straight into a mint.
- **Sync** — a companion web app (`studio/`) pulls beads over USB (Web Serial), resolves times, lets you annotate, and clears the device.

---

## Hardware

- **Primary:** M5Stack StickS3 (ESP32-S3). Front button GPIO 11, side GPIO 12.
- **Secondary:** M5StickC Plus2 (classic ESP32). Front GPIO 37, side GPIO 39.

The board is chosen by the PlatformIO environment; pins switch behind an `#ifdef`.

---

## Layout

```
culturebloc-totem/
├── platformio.ini        # build config, both board targets
├── src/
│   ├── main.cpp          # lifecycle: setup/loop, sleep/wake, modes, mint
│   ├── Store.{h,cpp}     # NVS persistence, deviceId, D/W/M/C serial protocol
│   ├── Display.{h,cpp}   # M5GFX: bead pile, mask picker, drop-and-settle mint
│   ├── Buttons.{h,cpp}   # debounced GPIO buttons + hold timing
│   └── Link.{h,cpp}      # ESP-NOW mutual-mint tag + shared mintId
├── studio/
│   └── index.html        # companion Web-Serial sync app
└── docs/                 # design notes, forks, interface briefs
```

---

## Build & flash

```bash
pio run -e m5sticks3   -t upload      # the S3 (primary)
pio run -e m5stickcplus -t upload     # the classic stick
pio device monitor -e m5sticks3 -f send_on_enter
```

> **If upload fails with `No serial data received`** the device is asleep and can't hear the reset. See **[Flashing a sleeping device](#flashing-a-sleeping-device)**.

---

## Using the totem

| Action | Gesture |
|---|---|
| **Mint a bead** | Hold the front button ~3s — the fill rises, the bead drops and settles |
| **Switch mask** | Tap the side button — full-screen picker; settles back 1.5s after the last tap |
| **Mutual mint** | Two people hold front buttons together, close — both flash the other's colour and mint a shared bead |
| **Wake from sleep** | Press the front button — a held press wakes *and* mints |
| **Abandon a mint** | Release before the fill reaches the top — it clears, no bead |

The bead view shows the **mask name large in white**, the **battery %** (colour-coded) and a **charging bolt** top-right, and the **pile of beads** climbing from the bottom.

---

## Home vs field mode

The device reads its power source (VBUS) each second and picks its behaviour:

| | **Home** (on USB) | **Field** (on battery) |
|---|---|---|
| Sleeps? | No — stays awake for the Studio | Yes — deep sleep between mints |
| Radio | ESP-NOW available | ESP-NOW available during a hold |
| Use | at the desk, syncing | out in the world |

---

## Time: elapsed counter + boot epoch (no clock chip)

The totem has **no wall clock and needs none**. It stamps each bead with a free-running counter; the Studio resolves real time at sync.

- **`e` — elapsed seconds** since cold boot. Survives deep sleep (RTC domain); reset only by full power loss.
- **`ep` — boot epoch**, an NVS counter bumped **only on cold boot**. Beads from an older epoch (i.e. minted before a power loss) are flagged `time_anchored:false` by the Studio — *honestly flagged, never silently misdated*.
- The Studio computes `bead_time = syncWallClock − (deviceNow − e)` using the `---NOW <n> EPOCH <k>---` anchor in the dump. No "unknown time" state; ordering always correct.

Model borrowed from the Sony eMarker: the device counts *how long ago*, the host knows *when*.

---

## The connection layer (mutual mint)

Two totems, a deliberate mutual press = a notarised meeting:

- Over **ESP-NOW**, each totem broadcasts a beacon `{deviceId, mask, colour, heard, nonce}` during the hold.
- A **symmetric tag** (each hears the other and names it back) makes both mint a shared bead.
- The shared bead carries the peer's **`deviceId`** + mask, and both beads get an identical **`mintId`** = `SHA-256( min(nonceA,nonceB) ‖ max(nonceA,nonceB) )[0..15]` — the unforgeable join key that lets two people's independently-synced beads be matched later.
- **`deviceId`** is a 128-bit pseudonymous id (NVS), never a real name — masquerade by default.

---

## Studio sync (serial protocol)

The `studio/index.html` app talks to the totem over **Web Serial** (USB). Serve it from localhost (Web Serial requires it):

```bash
cd studio && python3 -m http.server 8000
# open http://localhost:8000/ in Chrome/Edge, click Connect, then Pull
```

Command reference (115200 8-N-1):

| Command | Sent | Device replies |
|---|---|---|
| Dump beads | `D` | `---BEADS-BEGIN---` · `---DEVICE <id>---` · `---NOW <n> EPOCH <k>---` · bead JSON lines · `---BEADS-END---` |
| Dump wardrobe | `W` | `---MASKS-DUMP-BEGIN---` · `{"name","r","g","b"}` lines · `---MASKS-DUMP-END---` |
| Set wardrobe | `M` then `name\|r\|g\|b` lines then `.` | `---MASKS-OK <n>---` |
| Gated clear | `C<count>` | `---CLEAR-OK <n>---` or `---CLEAR-REFUSED have=<X> want=<Y>---` |

A bead:
```json
{"seq":6,"mask":"cinema","r":13,"g":217,"b":53,"e":5240,"ep":3,"mintId":"<32 hex>","with":{"id":"<peer id>","mask":"punk"}}
```

---

## Flashing a sleeping device

Deep sleep is why flashing can fail — a sleeping device isn't listening for the reset. Three ways in, easiest first:

1. **Just flash it (on USB).** Home mode keeps it awake, so `pio run -t upload` usually works.
2. **Flash-safe boot-hold.** Hold the **side button** while tapping reset (or replug) — a red `FLASH SAFE` banner appears and the device stays awake indefinitely for flashing.
3. **ROM bootloader.** Unplug → hold the **front button** → replug → run upload → release once writing starts. (Some sticks need the two-button dance: hold front, tap reset, release reset, release front.)

Close the serial monitor before flashing — one program per port.

---

## Configuration

In `src/main.cpp`: `HOLD_MS` (hold-to-mint, default 3000), `IDLE_MS` (idle before sleep, default 8000 — raise to ~30000 for real use).

---

## How it remembers

| Tier | Survives sleep? | Survives power loss? | Holds |
|---|---|---|---|
| RAM | no | no | the live fill, transient flags |
| RTC memory | **yes** | no | the worn mask, the elapsed counter |
| NVS (flash) | **yes** | **yes** | beads, wardrobe, `deviceId`, boot epoch |

Beads persist until an explicit gated clear (which refuses unless the Studio's count matches the device — proof you synced first). Mint all day → sync → clear → fresh.

---

## The wider ecosystem

The totem is one producer into a **Cultural Spine** — a personal, local-first graph of cultural assertions (built on / publishable via ATProto). Shared beads become *Encounter* nodes linked to pseudonymous *Subject* nodes, so meeting the same person twice threads into a relationship. See `docs/` for the interface briefs. A LoRa-based **festival sibling** device is a separate project (see `docs/STARTER_festival-lora-device.md`).

---

## Design notes (`docs/`)

- `BRIEF_culturebloc-totem-to-artmosphere.md` — the device↔Spine interface contract (bead JSON, `deviceId`/`mintId`/elapsed conventions).
- `FORK_voice-notetaker.md` — a parked pivot: the totem as a voice notetaker.
- `STARTER_festival-lora-device.md` — starter context for the LoRa festival sibling.

---

## Notes

- The assistant that helped build this reviews firmware rather than compiling it; the likely snags are M5GFX API names and ESP-NOW callback signatures (this build uses the older `(mac, data, len)` recv signature — no RSSI, so the crowd-proximity filter is a documented future addition via promiscuous mode).
- Licensed under MIT — **fill in your name/brand in `LICENSE`** before publishing.
