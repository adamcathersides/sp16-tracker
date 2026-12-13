---
title: The FX column
description: Commands in a cell's FX column — Wxx send amount, Sxx play from a slice, Zxx pick a phrase.
---

Each cell has an FX column: a command letter and a value, `00`–`FF`. It shows in the FULL
[view](/sp16-tracker/tracker/views/).

## Edit the FX column

| Control | Action |
|---|---|
| <kbd>SHIFT</kbd> + <kbd>SELECT</kbd> push (until FX is highlighted), or tap | Put the cursor on the FX field |
| Knob 3 <kbd>FX CMD</kbd> | Pick the command: `--`, `S`, `W`, `Z` |
| Knob 4 <kbd>FX VALUE</kbd> | Its value, 4 per detent |
| <kbd>SHIFT</kbd> + knob 4 | Its value, one at a time |
| Knob 4 on an empty FX | Writes a `W` |
| <kbd>SELECT</kbd> push | Clear the FX field |

## Wxx: send amount

`Wxx` sets the track's **SEND AMOUNT** (how much of the track goes to the send FX) from that row on. `00` = none,
`FF` = full (the mixer's 0–127).

- It holds until the next `Wxx` on that track, and can sit on a row without a note.
- When the song stops, the track's send goes back to the mixer's setting.
- While a `Wxx` holds, the mixer's SEND knob does not change what you hear: the pattern wins. The touch strip still
  wins over the pattern.

```
row  SNARE
00   D-4 02 7F .. W00    dry
16   D-4 .. 7F .. W00
24   D-4 .. 7F .. W80    half to the send (a reverb on the send FX)
28   --- .. .. .. WFF    all of it for the tail
32   D-4 .. 7F .. W00    dry again
```

## Sxx: play from a slice

`Sxx` starts the note at slice **xx** of its instrument's slice table (the points set on
[SET SLICE](/sp16-tracker/instruments/slices/)) instead of at the start of the sample.

- The note keeps its pitch, so a sliced break or vocal plays from any slice at any pitch.
- It works whether or not the instrument uses SLICED notes.
- It shows in the FULL view's FX column (`S03`).

Three ways to enter it:

| Where | Control |
|---|---|
| VEL field | <kbd>SHIFT</kbd> + knob 4 (below `S01` = none) |
| FX field | Knob 3 = `S`, knob 4 = the slice |
| Pads | **SLICE** pad mode: pad n writes `C-4` with the matching `Sxx` |

```
row  BREAK
00   C-4 05 68 S01     the break from slice 1
08   C-4 .. 68 S01
16   C-4 .. 68 S03     … from slice 3
24   C-4 .. 68 S05
32   D-4 .. 68 S02     slice 2, a tone higher
```

## Zxx: pick a phrase

Without a `Z`, a note plays its instrument's **playing phrase** (the PHRASE knob; OFF = a plain hit). `Zxx` changes
that for one note:

| Value | Plays |
|---|---|
| `Z00` | A plain hit, no phrase (the field reads `HIT`) |
| `Z01`–`Z16` | That [phrase](/sp16-tracker/instruments/phrases/) of the instrument, numbered in decimal as on the PHRASE screen |

- A `Z` naming a phrase the instrument does not have plays a plain hit.
- Enter it on the FX field: knob 3 = `Z`, knob 4 = the phrase (one per detent).
- On the TRACKER the pads and note keys audition what the cell will play: its `Zxx`, else the instrument's phrase.

```
row  LEAD
00   C-4 03 7F .. ...    the instrument's phrase (an arpeggio)
08   C-4 .. 7F .. Z00    a plain hit
16   F-4 .. 7F .. Z02    its phrase 2, a fourth up
```

## Planned

More commands are designed but not built yet: automation of the track and instrument FX knobs and of the XY FX pad
from the FX column, plus the usual tracker effects. One FX column is shown and edited per cell. See
[Limitations](/sp16-tracker/reference/limitations/).
