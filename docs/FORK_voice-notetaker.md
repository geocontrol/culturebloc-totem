# Fork note — the totem as voice notetaker ("murmur")

*Parked idea, captured 2026-07-06. A possible pivot/sibling to the CultureBloc totem.*

## The seed

The M5StickS3 has a built-in PDM microphone (`M5.Mic`) and a speaker. Idea: press
the button and record a ~2-second voice snippet, pinned to a bead, for review later.

The motivating use case is **not** "atmosphere capture" but **memory prosthetic**:
> *At an event I'm introduced to someone. I press and mutter "Jenny, curates at the
> Serpentine" — a bead I can review later, when I'd otherwise have forgotten the name.*

## Why this is a fork, not a feature

It looks identical to the totem — same stick, same press, same bead — but the
**intent diverges**, and that difference is the whole point:

| | Totem (current) | Murmur / notetaker (fork) |
|---|---|---|
| Bead means | "a moment mattered here" (symbolic) | "remind me who/what this was" (captured) |
| Meaning resolved | later, at the desk, by you | at capture time, in your voice |
| Character | ambiguous, poetic, masquerade-first | practical, personal, prosthetic |
| Analogy | a ticket stub / tally counter | a dictaphone / field recording |

The totem's identity rests on **deliberate ambiguity** — you press, and the meaning
stays open until *you* resolve it. A voice note **collapses that ambiguity at capture
time**. Not worse — different philosophy. Bolting it onto the totem muddies what makes
the totem *the totem*; as its own mode or sibling device, it stays clean.

## How it composes with the connection layer

It doesn't compete with the mutual-press tag — it complements it:
- The **mutual press** stamps *that you met* (Mark & Jenny, the fact).
- The **voice note** stamps *who they were to you* (the annotation, the meaning).

The machine records the fact; you record the meaning. Together: a self-annotating
address book.

## Consent note

The mutual press is a clean consent model for *shared* audio ("we both pressed, we
both agreed"). A **solo** voice note recording your own muttered annotation is also
clean (you're recording yourself). The greyer case is a solo bead capturing *ambient*
audio of others nearby — best avoided; keep capture to short, intentional, self-spoken
notes rather than open-mic atmosphere.

## Technical shape (from the earlier scoping)

- **Capture:** `M5.Mic` → RAM buffer via DMA, ~2s at 8kHz mono ≈ 16KB. Lo-fi suits the
  device's grainy character. Mic and speaker share I2S — the mint beep and recording
  take turns, can't overlap. No PSRAM on the S3, so keep it short/low-rate.
- **Store:** too big for NVS (20KB, shared with beads) → flash filesystem
  (SPIFFS/LittleFS), one small file per bead. Holds a handful of recent snippets;
  model is capture → sync → clear, desk is the real home.
- **Sync:** binary, won't fit the text D/W/M/C/S protocol → a new binary Web Serial
  command (~3s/snippet at 115200), or pull-on-demand.
- **Playback:** on-device via the speaker (A1); in the Studio via Web Audio with a
  play button on the bead (A2); Spine Encounter references the clip as a media
  attachment (A3).

## Suggested staging (if pursued)

- **A1** — capture on mint → save to flash → play back through the speaker. Proves mic
  init, the I2S mic/speaker hand-off, filesystem writes, RAM headroom. Self-contained.
- **A2** — sync snippets to the desk; waveform + play button on the bead in the Studio.
- **A3** — Encounter carries the audio as a media attachment in the Spine.

## Open questions to decide if revived

1. Is this a **mode of the totem** (long-press for voice, short for symbolic?) or a
   **separate sibling device/firmware build**? (Leaning: separate, to protect the
   totem's character.)
2. Quality/length trade: 2s @ 8kHz (lo-fi, ~16KB) vs 11kHz for more fidelity.
3. Shared-beads-only vs any bead. (Leaning: allow solo *self-spoken* notes — that's the
   actual use case here — but never open-mic ambient.)
4. Does the name deserve its own identity? ("Murmur" is a working title.)
