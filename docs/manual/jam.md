---
title: JAM
nav_order: 7
---

# JAM

JAM is the performance page: the 16 pads as tiles laid out like the real pads (pad 1 bottom left), and the STEP
keys as a pattern launcher. **HOME** toggles TRACKER ↔ JAM.

![JAM, KIT](img/jam-kit.png)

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

![JAM, KEYS](img/jam-keys.png)

### SLICES (SLICE pad mode)

The pads play the selected instrument's **slices**: pad n = slice 16 × AREA + n (AREA is set on SET SLICE).

![JAM, SLICES](img/jam-slices.png)

### MUTE

With the MUTE pad mode the pads mute and unmute tracks.

### Recording from JAM

The pads on JAM play; they don't write. To record a performance into the pattern, use the TRACKER with EDIT +
FOLLOW + PLAY (see [Live recording](tracker.md#live-recording)).

## Queueing patterns

On JAM the **STEP keys launch patterns**:

- **STEP n** queues pattern n of the current **bank** (**BAR 1–4** = patterns 01–16, 17–32, 33–48, 49–64). It starts
  where the pattern now playing ends, then loops.
- The playing pattern's STEP **again** goes back to the **SONG** (the order list), also at the end of the pass.
- Lamps: the playing pattern **white**, the queued one **blinking**, patterns holding notes **amber (dim)**.
- The footer says what is playing and what is next (`PATTERN 01 → 03 next`).

![JAM with a pattern queued](img/jam-queue.png)

The switch always happens at the end of the playing pattern; there is no bar or beat quantise setting yet.
