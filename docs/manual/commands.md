---
title: Pattern commands
nav_order: 10
---

# Pattern commands

What a cell can do beyond "play this note".

## OFF — release

`OFF` releases the note on the track: its envelope goes into its release, so one-shot samples stop too. Write it with
**SHIFT + SELECT push** on an empty cell, or turn the NOTE knob below the track's lowest note.

## CUT — stop now

`^^^` stops the track's note at once. Turn the NOTE knob one step past OFF.

## Volume

The VOL field (`01`–`7F`, hexadecimal) sets the note's volume. Pads write their velocity; the **VEL** knob changes it.
An empty VOL plays at full volume.

## Instrument

The INS field (`01`–`64`) picks the pool slot. An empty INS (`..`) repeats the track's last instrument.

## `Sxx` — play from a slice

`Sxx` starts the note at slice **xx** of its instrument's slice table (the points set on SET SLICE) instead of at the
start of the sample. The note keeps its pitch, so a sliced break or vocal can be played from any slice at any pitch.
It works whether or not the instrument uses SLICED notes.

- Enter it with **SHIFT + knob 4** on the TRACKER (below `S01` = none), or with the **SLICE** pad mode: pad n writes
  `C-4` + the matching `Sxx`.
- It shows in the FULL view's command column (`S03`).

```
row  BREAK
00   C-4 05 68 S01     the break from slice 1
08   C-4 .. 68 S01
16   C-4 .. 68 S03     … from slice 3
24   C-4 .. 68 S05
32   D-4 .. 68 S02     slice 2, a tone higher
```

## Micro timing

Notes recorded live keep their timing inside the row (±23/24 of a row). It is not shown in the cell; it plays back as
recorded.

## Planned

More commands are designed but not built yet: automation of the track and instrument FX knobs and of the XY FX pad
from the command columns, plus the usual tracker effects. See [Limitations](limitations.md).
