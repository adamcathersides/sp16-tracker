---
title: ARRANGER
nav_order: 8
---

# ARRANGER

The ARRANGER is the song: the **order list** of positions, each playing one pattern. Open it by tapping the
**POS · PAT · ROW** readout in the context bar, or with the **ARRANGER** menu button (on JAM, MIXER and the other menu
screens).

![ARRANGER](img/arranger.png)

## The list

Each row is one song position: `POS  PAT nn  rows`, with a dot when the pattern holds notes.

- **▶** marks the position playing, with its row counter (`21 / 64`).
- The highlighted row is the cursor.
- **EDIT** marks every position playing the pattern the TRACKER is editing.

The panel on the right describes the cursor's position (`POSITION 02 · PATTERN 01`, its rows, LPB, the number of
positions) and what the controls do.

A new project has no order list: the ARRANGER shows one position — the pattern being edited, looping. The first edit
here makes it position 00 of the song.

## Controls

| Control | Action |
|---|---|
| **SELECT** turn | Move the cursor |
| **SELECT** push | Edit the cursor's pattern on the TRACKER (same as **EDIT**) |
| **NEW** | Insert a new, empty pattern after the cursor (same length) |
| **CLONE** | Insert a copy of the cursor's pattern, as a new pattern, after it |
| **REPEAT** | Insert the same pattern again after the cursor |
| **DELETE** | Remove the position (the pattern itself is kept; the last position stays) |
| **EDIT** | Open the cursor's pattern on the TRACKER |
| Knob 1 **POSITION** | Move the cursor |
| Knob 2 **PATTERN** | Which pattern this position plays |
| Knob 3 **ROWS** | The pattern's length, 1–256: one beat per detent, **SHIFT** one row |
| Knob 4 **LPB** | The song's lines per beat |
| Knob 5 **MOVE** | Move the position up or down the list |

**ROWS** is a property of the pattern, so it changes every position that plays that pattern.

## FOLLOW

With FOLLOW on (SHIFT + REC on the TRACKER) the TRACKER shows whichever pattern the song is playing as it moves from
position to position.
