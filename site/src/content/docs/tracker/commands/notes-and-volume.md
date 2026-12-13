---
title: Notes and volume
description: OFF, CUT, velocity, the VOL field, the instrument column and micro timing.
---

These are the parts of a cell that start, stop and shape a note: the NOTE, INS, VEL and VOL columns.

## OFF: release

`OFF` releases the note on the track. Its envelope goes into its release, so one-shot samples stop too.

Write it with <kbd>SELECT</kbd> push on an empty cell, or turn knob 3 <kbd>NOTE</kbd> below the track's lowest note.

## CUT: stop now

`^^^` stops the track's note at once. Turn knob 3 <kbd>NOTE</kbd> one step past OFF.

## Velocity (VEL)

The VEL field (`01`–`7F`, hex) is how hard the note is played.

- The pads write their velocity, or the instrument's **ENTRY VEL** when it is set (see
  [AMP ENVELOPE](/sp16-tracker/instruments/envelope/)).
- Knob 4 <kbd>VEL</kbd> changes it, 4 per detent.
- An empty VEL plays at full velocity.
- It only acts on the note in its own cell.

## Volume (VOL)

The VOL field (`00`–`80`, hex; `80` = full) sets the **level of the instrument playing on the track** from that row
on. It is not the mixer fader.

- It holds until the next VOL on that track, across notes too.
- It can sit on a row without a note, so you can fade or swell a note while it rings.
- Every track starts at full level when the song starts, and goes back to full on STOP.
- It acts on the track's sound before the instrument's FX1 / FX2 and the track's own FX.

```
row  PAD
00   C-4 03 7F 80 ...    full
04   --- .. .. 60 ...    the same note, quieter
08   --- .. .. 40 ...
12   --- .. .. 20 ...
16   E-4 .. 7F .. ...    a new note: still at 20 (VOL holds)
20   --- .. .. 80 ...    back to full
```

### Edit VOL

| Control | Action |
|---|---|
| <kbd>SHIFT</kbd> + <kbd>SELECT</kbd> push, or tap | Put the cursor on the VOL field |
| Knob 4 <kbd>VOL</kbd> | Change it, 4 per detent |
| <kbd>SHIFT</kbd> + knob 4 | Change it one at a time |
| Knob 4 left from `00` | Remove it (`..`) |
| Knob 4 on an empty VOL | Starts at `80` |
| <kbd>SELECT</kbd> push | Clear the VOL field |

## Instrument (INS)

The INS field (`01`–`64`, decimal) picks the [pool](/sp16-tracker/instruments/pool/) slot. An empty INS (`..`)
repeats the track's last instrument. New notes get the selected instrument.

## Micro timing

Notes recorded live keep their timing inside the row (±23/24 of a row). It is not shown in the cell; it plays back
as recorded. See [Live recording](/sp16-tracker/tracker/edit-and-follow/#live-recording).
