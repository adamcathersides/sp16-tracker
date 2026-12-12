---
title: The panel and the screen
nav_order: 4
---

# The panel and the screen

## The screen

![Screen areas, on LIVE](img/live-kit.png)

From top to bottom:

1. **Status row** — the **breadcrumb** (where you are and how you got there, e.g. `TRACKER › INSTRUMENT MENU ›
   PLAYBACK`), then on the right the MIDI **IN / OUT** activity, **●** (recording) and **▶** (playing).
2. **Context bar** — always present, touch to use:
   - **Slot A** (left): on the TRACKER the **PROJECT** button (open, save, render); on every other screen **BACK**.
   - **BPM · QUANTIZE**: tap to open the tempo / quantise settings.
   - **INS · POOL ›**: the selected instrument (`05 Amen Break`, with a PLUG badge for a plug-in). Tap to open the
     [POOL panel](instruments.md#the-pool-panel).
   - **POS · PAT · ROW**: the song position, the pattern playing and the row. Tap to open the
     [ARRANGER](arranger.md).
   - **Right-hand slot**: on menu screens (LIVE, ARRANGER, MIXER, XY FX, UTILITY) the **menu buttons**
     `TRACKER · ARRANGER · MIXER · XY FX · LIVE · UTILITY`; on TRACKER and the instrument pages, the **track box**: the
     cursor's track — its number, name (or `TRACK nn`) and colour, `MUTED` while muted. Tap it for the track's
     [CHANNEL menu](mixer.md#the-channel-menu).
3. **Body** — the screen itself. Many screens have a **rail** of buttons on the left.
4. **Knob strip** — the bottom row names what the six knobs do on this screen, and their values.

The touch screen works everywhere: tap buttons, tiles, list rows and column headers.

## Global keys

| Control | Action |
|---|---|
| **HOME** | TRACKER ↔ LIVE. From any other screen: back to the TRACKER |
| **SHIFT + HOME** | UTILITY (settings) |
| **BACK** | Back one screen (to the screen that opened this one) |
| **PLAY** | Start the song (or the pattern if the order list is empty) |
| **STOP** | Stop. Silences every track at once, one-shot samples included |
| **REC** | On TRACKER and PHRASE: **EDIT** on / off. On sampling pages: record |
| **SHIFT + REC** | On TRACKER: **FOLLOW** on / off |
| **SCENE** | Open / close the **POOL** panel (its lamp is lit while open) |
| **STEP 1–16** | Select pool slot 1–16 of the page (on LIVE: queue a pattern) |
| **BAR 1–4** | Select the pool page: 01–16, 17–32, 33–48, 49–64 (on LIVE: the pattern bank) |
| **SELECT** turn / push | Move / choose in lists; on TRACKER: rows (see [TRACKER](tracker.md)) |
| **Knobs 1–6** | The six values named in the knob strip. **SHIFT** + knob = the fine or alternate function |
| **Pads** | Play the selected instrument (TRACKER), the kit or keys (LIVE) |
| **Pad mode keys** | TRACK / SLICE / SCALE change what the pads play; MUTE mutes tracks (see below) |
| Touch strip, analog filter (AFS), TEMPO, master volume | As in freesp16 |

### STEP and BAR lamps

Outside LIVE, the STEP keys show the pool page selected with BAR:

- **white** — the selected slot,
- **amber (dim)** — slots holding a sample,
- **blue** — slots holding a plug-in,
- off — empty slots.

The lit BAR key is the page.

### Pad modes

| Pad mode key | On TRACKER | On LIVE |
|---|---|---|
| none / **TRACK** | Pads = notes of the selected instrument, chromatic from C of the octave | **KIT**: pad n plays its kit instrument on track n |
| **SCALE** | (as above) | **KEYS**: the selected instrument, chromatic, on the selected track |
| **SLICE** | Pads = the selected instrument's slices: each writes `C-4` + `Sxx` | **SLICES**: the selected instrument's slices |
| **MUTE** | Tap: mute the cursor's track; hold + pad n: mute track n | Pads toggle track mutes |

## Moving around

```
             HOME                       tap POS·PAT·ROW
 TRACKER  <───────>  LIVE        TRACKER ────────────────> ARRANGER
    │                 │  menu buttons: TRACKER · ARRANGER · MIXER · XY FX · LIVE · UTILITY
    │ STEP (selected slot) again
    ├──> empty slot:  LOAD INSTRUMENT
    └──> loaded slot: INSTRUMENT MENU ──> PLAYBACK / SET SLICE / AMP ENVELOPE / FX1 / FX2 / LFO /
                                          SAMPLING/EDIT / LIVE SAMPLING / PHRASES / BROWSE
    tap a track's header (selected track) ──> CHANNEL menu ──> track FX1 / FX2 / MIXER / rename
    SHIFT + STEP 13 ──> INSTRUMENT (list + phrases) ──> PHRASE
    PROJECT button (top left) ──> PROJECT (new, open, save, render audio)
```

## On the desktop

The [desktop version](desktop.md) maps every panel control to the computer keyboard and adds copy, paste, undo and
redo shortcuts.

## A USB keyboard on the SP-16

You can plug a USB computer keyboard into the SP-16 and use the same keys as the desktop version (the
[key map](desktop.md#keys): pads, STEP keys, transport, the knobs with ← → ↑ ↓, and the extra keys — **Ctrl + Z**
undo, **Ctrl + Shift + Z** redo, **Ctrl + C / V** copy / paste, **Delete** clear). The unit has one USB port for the
stick, so plug the stick and the keyboard into a small **USB hub**. The keyboard can be plugged in and out while the
tracker runs (it is found within two seconds). Change the keys on **UTILITY › SYSTEM › KEYBOARD MAP** (shown while a keyboard is connected).

Pads on the keyboard play at a fixed velocity (hold **K** for full velocity). The app's log names the keyboard
(`USB keyboard: 1 connected`). The keyboard is off with `keyboard=0` in `sp16-tracker.conf`.
