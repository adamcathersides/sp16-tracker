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
- A **bracket** on the right edge marks the positions of the [loop](#loop), **START** the position PLAY starts from
  after a [jump](#jump) while stopped.

The panel on the right describes the cursor's position (`POSITION 02 · PATTERN 01`, its **COLOUR** and **NAME**
buttons, its rows, LPB, the number of positions), the **mode** (`MODE ARRANGEMENT`, or `MODE LIVE · PAT 03 loops`, and
what is queued next), the **loop** (`LOOP 02–05`, or `LOOP OFF`) and what the controls do.

A new project has no order list: the ARRANGER shows one position — the pattern being edited, looping. The first edit
here makes it position 00 of the song.

## Controls

| Control | Action |
|---|---|
| **SELECT** turn | Move the cursor |
| **SELECT** push | Edit the cursor's pattern on the TRACKER (a tap on the cursor's row does the same) |
| **SHIFT + SELECT** push | **Jump** to the cursor's position (**SHIFT** + a tap on any row does the same) — [below](#jump) |
| **NEW** | Insert a new, empty pattern after the cursor (same length) |
| **CLONE** | Insert a copy of the cursor's pattern, as a new pattern, after it |
| **REPEAT** | Insert the same pattern again after the cursor |
| **DELETE** | Remove the position (the pattern itself is kept; the last position stays) |
| **LOOP** | Loop the cursor's position; **SHIFT + LOOP** extends the loop to the cursor; LOOP inside the loop turns it off — [below](#loop) |
| **MODE** | Switch **ARRANGEMENT ↔ LIVE**: LIVE loops the cursor's pattern; back to ARRANGEMENT where it ends |
| **NAME** button (tap, info panel) | Name the cursor's pattern (on-screen keyboard, up to 16 characters; empty = no name) |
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

## Loop

Loop part of the song while you work on it — one position or a range:

- **LOOP** on the rail loops the cursor's position: when the song reaches the end of it, it plays it again.
- Move the cursor and press **SHIFT + LOOP** to stretch the loop to there (before the loop's start: from the cursor to
  its end; inside it: the end comes back to the cursor).
- **LOOP** on a position inside the loop turns the loop off.

The rail's LOOP item shows the range (`02–05`, or `OFF`), the list marks it with a bracket, and the context bar's
readout shows `LOOP 02–05` in place of its POS · PAT · ROW caption. If the song is playing before the loop, it plays on into the loop;
playing after it, it carries on to the end of the song, starts again from position 00 and then stays in the loop.
Inserting or deleting positions keeps the loop on the same positions (an insert inside it makes it longer). The loop is saved with the project. It only
applies to ARRANGEMENT: LIVE mode loops its own pattern.

## Jump

**SHIFT + SELECT push** (or **SHIFT** + a tap on a row) jumps to that position:

- **Playing**: the position's first row plays from the next row — the tempo and the row timing carry on, so it stays
  in time. FOLLOW and the playhead go with it.
- **Stopped**: PLAY starts from that position (marked **START** on the list) — every time, until you set another
  start point the same way. SHIFT + push on position 00 while stopped puts it back to the top. A jump while playing
  does not move it.

Jumps work in ARRANGEMENT mode; in LIVE mode use LIVE's STEP keys.

## ARRANGEMENT and LIVE

**MODE** on the rail switches between playing the order list (ARRANGEMENT) and looping one pattern (LIVE). See
[LIVE](live.md#arrangement-and-live-mode); the app always starts in ARRANGEMENT.

## FOLLOW

With FOLLOW on (SHIFT + REC on the TRACKER) the TRACKER shows whichever pattern the song is playing as it moves from
position to position.
