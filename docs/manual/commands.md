---
title: Pattern commands
nav_order: 10
---

# Pattern commands

What a cell can do beyond "play this note".

## OFF — release

`OFF` releases the note on the track: its envelope goes into its release, so one-shot samples stop too. Write it with
**SELECT push** on an empty cell, or turn the NOTE knob below the track's lowest note.

## CUT — stop now

`^^^` stops the track's note at once. Turn the NOTE knob one step past OFF.

## Velocity (VEL)

The VEL field (`01`–`7F`, hexadecimal) is how hard the note is played. Pads write their velocity (or the
instrument's **ENTRY VEL**, see [Instruments](instruments.md#amp-envelope)); knob 4 changes it. An empty VEL plays at
full velocity. It only acts on the note in its own cell.

## Volume (VOL)

The VOL field (`00`–`80`, hexadecimal; `80` = full) sets the **level of the instrument playing on the track** from
that row on — not the mixer fader. It holds until the next VOL on that track, also across notes, and can sit on a row
without a note, so you can fade or swell a note while it rings:

```
row  PAD
00   C-4 03 7F 80 ...    full
04   --- .. .. 60 ...    the same note, quieter
08   --- .. .. 40 ...
12   --- .. .. 20 ...
16   E-4 .. 7F .. ...    a new note: still at 20 (VOL holds)
20   --- .. .. 80 ...    back to full
```

Every track starts at full level when the song starts, and goes back to it on STOP. VOL acts on the track's sound
before the instrument's FX1 / FX2 and the track's own FX.

Put the cursor on the VOL field (**SHIFT + SELECT** push, or tap it) and turn knob 4: 4 per detent, SHIFT + knob 4
one at a time. Turning left from `00` removes it (`..`); turning an empty VOL starts at `80`. **SELECT** push on the
VOL field clears it.

## Instrument

The INS field (`01`–`64`) picks the pool slot. An empty INS (`..`) repeats the track's last instrument.

## The FX column

Each cell has an FX column (shown in the FULL view): a command letter and a value, `00`–`FF`. Put the cursor on it
(**SHIFT + SELECT** push until the FX field is highlighted, or tap it): **knob 3** picks the command (`--`, `S`,
`W`, `Z`), **knob 4** its value (4 per detent, SHIFT one at a time; turning the value of an empty FX writes a `W`).
**SELECT** push on the FX field clears it.

## `Wxx` — send amount

`Wxx` sets the track's **SEND AMOUNT** (how much of the track goes to the send FX) from that row on: `00` = none,
`FF` = full (the mixer's 0–127). It holds until the next `Wxx` on that track and can sit on a row without a note. When
the song stops, the track's send goes back to the mixer's setting. While a `Wxx` holds, the mixer's SEND knob does not
change what you hear (the pattern wins; the touch strip still wins over the pattern).

```
row  SNARE
00   D-4 02 7F .. W00    dry
16   D-4 .. 7F .. W00
24   D-4 .. 7F .. W80    half to the send (a reverb on the send FX)
28   --- .. .. .. WFF    all of it for the tail
32   D-4 .. 7F .. W00    dry again
```

## `Sxx` — play from a slice

`Sxx` starts the note at slice **xx** of its instrument's slice table (the points set on SET SLICE) instead of at the
start of the sample. The note keeps its pitch, so a sliced break or vocal can be played from any slice at any pitch.
It works whether or not the instrument uses SLICED notes.

- Enter it with **SHIFT + knob 4** on the VEL field of the TRACKER (below `S01` = none), on the FX field (knob 3 =
  `S`, knob 4 = the slice), or with the **SLICE** pad mode: pad n writes `C-4` + the matching `Sxx`.
- It shows in the FULL view's command column (`S03`).

```
row  BREAK
00   C-4 05 68 S01     the break from slice 1
08   C-4 .. 68 S01
16   C-4 .. 68 S03     … from slice 3
24   C-4 .. 68 S05
32   D-4 .. 68 S02     slice 2, a tone higher
```

## `Zxx` — pick a phrase

Without a `Z`, a note plays its instrument's **playing phrase** (the PHRASE knob; OFF = a plain hit). `Zxx` changes
that for one note: **`Z00`** = a plain hit (no phrase), **`Z01`–`Z16`** = that phrase of the instrument (numbered as
on the PHRASE screen, in decimal). A `Z` naming a phrase the instrument does not have plays a plain hit.

- Enter it on the FX field: knob 3 = `Z`, knob 4 = the phrase (one per detent; the field reads `HIT` for `Z00`).
- On the TRACKER the pads and note keys audition what the cell will play: its `Zxx`, else the instrument's phrase.

```
row  LEAD
00   C-4 03 7F .. ...    the instrument's phrase (an arpeggio)
08   C-4 .. 7F .. Z00    a plain hit
16   F-4 .. 7F .. Z02    its phrase 2, a fourth up
```

## Micro timing

Notes recorded live keep their timing inside the row (±23/24 of a row). It is not shown in the cell; it plays back as
recorded.

## Planned

More commands are designed but not built yet: automation of the track and instrument FX knobs and of the XY FX pad
from the command column, plus the usual tracker effects. One FX column is shown and edited per cell. See [Limitations](limitations.md).
