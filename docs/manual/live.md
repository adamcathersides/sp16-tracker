---
title: LIVE
nav_order: 7
---

# LIVE

LIVE is the performance page: the 16 pads as tiles laid out like the real pads (pad 1 bottom left), and the STEP
keys as a pattern launcher. **HOME** toggles TRACKER ↔ LIVE. (Earlier versions called this page JAM.)

![LIVE, KIT](img/live-kit.png)

## What the pads play

The pad mode keys choose; the header names the mode.

### KIT (TRACK pad mode, or none)

Pad n plays its **kit instrument** on **track n**, so each pad has its own channel: its colour, mute, FX and mixer
strip. Each tile shows the instrument (`05 Amen Break`), the pad and the track; a hit flashes the tile.

By default pad n plays slot n. To change it, **hold a pad and press a STEP key**: that pad now plays that slot of
the current BAR page. The kit is saved with the project, and each change is one undo step.

### KEYS (SCALE pad mode)

The pads play the **selected instrument** chromatically on the **selected track**; tiles show the semitone offset
from pad 1.

![LIVE, KEYS](img/live-keys.png)

### SLICES (SLICE pad mode)

The pads play the selected instrument's **slices**: pad n = slice 16 × AREA + n (AREA is set on SET SLICE).

![LIVE, SLICES](img/live-slices.png)

### MUTE

With the MUTE pad mode the pads mute and unmute tracks.

### Recording from LIVE

The pads on LIVE play; they don't write. To record a performance into the pattern, use the TRACKER with EDIT +
FOLLOW + PLAY (see [Live recording](tracker.md#live-recording)).

## ARRANGEMENT and LIVE mode

The song plays in one of two modes:

- **ARRANGEMENT**: the order list on the [ARRANGER](arranger.md) plays, position after position. The app always
  starts in this mode.
- **LIVE**: one pattern loops until you queue another with a STEP key.

The chip at the top right of the LIVE page shows the mode (`ARRANGEMENT → LIVE`, or `LIVE · PAT 03 → ARRANGEMENT`
on an amber background). **Tap it or press SELECT** to switch:

- ARRANGEMENT → LIVE: the pattern the arrangement is playing keeps looping (stopped: the pattern the TRACKER edits).
- LIVE → ARRANGEMENT: the arrangement plays again from where the looping pattern ends.

The ARRANGER's **MODE** button does the same; there, going LIVE loops the cursor's pattern. STOP does not change
the mode.

## Queueing patterns

On LIVE the **STEP keys launch patterns**:

- **STEP n** queues a pattern of the current **bank** (**BAR 1–4** = patterns 00–15, 16–31, 32–47, 48–63; STEP 1
  of BAR 1 = PAT 00, numbered as on the ARRANGER and TRACKER). It starts where the pattern now playing ends, then
  loops. In ARRANGEMENT mode this switches to LIVE.
- The playing pattern's STEP **again** goes back to the **ARRANGEMENT**, also at the end of the pass.
- Lamps: the playing pattern **white**, the queued one **blinking**, patterns holding notes **dim in their
  [colour](arranger.md#the-colour-picker)** (amber when they have none). The LEDs show a colour's hue at full
  strength, so dark or pale colours light brighter than on the screen.
- The footer says what is playing and what is next (`PAT 00 → 02 next`).

![LIVE with a pattern queued](img/live-queue.png)

The switch always happens at the end of the playing pattern; there is no bar or beat quantise setting yet.
