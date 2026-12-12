---
title: ARRANGER
nav_order: 8
---

# ARRANGER

The ARRANGER is the song: the **order list** of positions, each playing one pattern. Open it by tapping the
**POS · PAT · ROW** readout in the context bar, or with the **ARRANGER** menu button (on LIVE, MIXER and the other menu
screens).

![ARRANGER](img/arranger.png)

## The list

Each row is one song position: `POS  ▌ nn  name  rows` (nn = the pattern). The swatch is the pattern's **colour**, then its
number and **name**; `empty` replaces the name when an unnamed pattern holds no notes.

- **▶** marks the position playing, with its row counter (`21 / 64`).
- The highlighted row is the cursor.
- **EDIT** marks every position playing the pattern the TRACKER is editing.

The panel on the right describes the cursor's position (`POSITION 02 · PATTERN 01`, its **COLOUR** button and name, its rows,
LPB, the number of positions), the **mode** (`MODE ARRANGEMENT`, or `MODE LIVE · PAT 03 loops`, and what is queued
next) and what the controls do.

A new project has no order list: the ARRANGER shows one position — the pattern being edited, looping. The first edit
here makes it position 00 of the song.

## Controls

| Control | Action |
|---|---|
| **SELECT** turn | Move the cursor |
| **SELECT** push | Edit the cursor's pattern on the TRACKER (a tap on the cursor's row does the same) |
| **NEW** | Insert a new, empty pattern after the cursor (same length) |
| **CLONE** | Insert a copy of the cursor's pattern, as a new pattern, after it |
| **REPEAT** | Insert the same pattern again after the cursor |
| **DELETE** | Remove the position (the pattern itself is kept; the last position stays) |
| **NAME** | Name the cursor's pattern (on-screen keyboard, up to 16 characters; empty = no name) |
| **MODE** | Switch **ARRANGEMENT ↔ LIVE**: LIVE loops the cursor's pattern; back to ARRANGEMENT where it ends |
| Knob 1 **POSITION** | Move the cursor |
| Knob 2 **PATTERN** | Which pattern this position plays |
| Knob 3 **ROWS** | The pattern's length, 1–256: one beat per detent, **SHIFT** one row |
| Knob 4 **LPB** | The song's lines per beat |
| Knob 5 **MOVE** | Move the position up or down the list |
| **COLOUR** button (tap, info panel) | Open the **colour picker** for the cursor's pattern (below) |
| Knob 6 **COLOUR** | A quick colour: NONE or one of the 16 track colours (`OWN` = a colour from the picker) |

**ROWS**, **NAME** and **COLOUR** belong to the pattern, so they change every position that plays it. The TRACKER's
footer shows the pattern it edits with its name and a swatch of its colour (`▌ PAT 03  Chorus`). CLONE copies the
name and colour. On [LIVE](live.md#queueing-patterns), a coloured pattern's STEP key lights in its colour.

## The colour picker

![PATTERN COLOUR](img/pattern-colour.png)

Any colour, for one pattern:

- **Touch or drag** the big field: hue left to right, saturation top (full) to bottom (grey). The bar beside it is
  the **brightness**.
- Knobs **HUE · SAT · BRIGHT** do the same (**SHIFT** for fine steps).
- **NEW** shows the colour you are making, **WAS** the pattern's colour when the picker opened, with its `#RRGGBB`
  value.
- **RECENT**: the last 8 colours picked with OK, newest first, kept across projects. Tap one, or turn **SELECT** to
  step through them.
- **OK** (or **SELECT** push) sets the colour; **NONE** removes it; **CANCEL** (or BACK) leaves it as it was.

## ARRANGEMENT and LIVE

**MODE** on the rail switches between playing the order list (ARRANGEMENT) and looping one pattern (LIVE). See
[LIVE](live.md#arrangement-and-live-mode); the app always starts in ARRANGEMENT.

## FOLLOW

With FOLLOW on (SHIFT + REC on the TRACKER) the TRACKER shows whichever pattern the song is playing as it moves from
position to position.
