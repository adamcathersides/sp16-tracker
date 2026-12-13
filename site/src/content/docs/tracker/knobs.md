---
title: Knobs and controls
description: Every knob and key on the TRACKER, on both knob pages.
---

The TRACKER has two knob pages: the notes (page 1) and the pattern's settings (page 2). This page lists them, then
every other control.

## Knob page 1: TRACKER

| Knob | Turn | <kbd>SHIFT</kbd> + turn |
|---|---|---|
| 1 <kbd>ROW</kbd> | Move the cursor one row | Move 4 rows |
| 2 <kbd>TRK·INS</kbd> | Move the cursor to another track | Select the instrument (01–64) |
| 3 <kbd>NOTE</kbd> | The cell's note, a semitone per detent. Below the track's lowest note: OFF, then CUT | Right: insert an empty cell. Left: delete the cell |
| 4 <kbd>VEL</kbd> | The cell's velocity, 4 per detent | The slice command `Sxx` (below 01 = none) |
| 5 <kbd>OCT·STEP</kbd> | The pads' octave (0–8) | The **EDIT STEP** (0–16) |
| 6 <kbd>VIEW·PAT</kbd> | The [view](/sp16-tracker/tracker/views/) | The pattern you edit (00–255) |

Knobs 3 and 4 follow the cursor's field:

| Field | Knob 3 | Knob 4 | <kbd>SHIFT</kbd> + knob 4 |
|---|---|---|---|
| VOL | <kbd>NOTE</kbd> | <kbd>VOL</kbd>, 4 per detent | One at a time |
| FX | <kbd>FX CMD</kbd>: `--` `S` `W` `Z` | <kbd>FX VALUE</kbd>, 4 per detent | One at a time |

NOTE, VEL, insert / delete and the slice change the pattern only with **EDIT** on.

## Knob page 2: PATTERN

Tap the strip's tab (bottom left, `TRACKER 1/2`) to switch the knobs to the pattern's settings (`PATTERN 2/2`).
Tap it again to go back. The page resets to page 1 when you leave the screen.

| Knob | Turn | <kbd>SHIFT</kbd> + turn |
|---|---|---|
| 1 <kbd>PATTERN</kbd> | The pattern you edit (00–255) | |
| 2 <kbd>ROWS</kbd> | The pattern's length (1–256), one beat (LPB rows) per detent | One row |
| 3 <kbd>LPB</kbd> | The song's lines per beat (1–32) | |
| 4 <kbd>COLOUR</kbd> | NONE or one of the 16 track colours | |
| 5 <kbd>WAVEFORM</kbd> | [Track waveforms](/sp16-tracker/tracker/views/#track-waveforms): OFF, SMALL or LARGE | |
| 6 <kbd>METER</kbd> | A level meter beside each waveform: OFF / ON | |

:::caution
Making a pattern shorter deletes the notes past its new end. Undo brings them back.
:::

For any colour, not just the 16 track colours, use the ARRANGER's
[colour picker](/sp16-tracker/arranger/names-and-colours/#the-colour-picker).

## Other controls

| Control | Action |
|---|---|
| <kbd>SELECT</kbd> turn | Move the cursor one row |
| <kbd>SHIFT</kbd> + <kbd>SELECT</kbd> turn | Move field by field across the tracks: NOTE → VEL → VOL → FX, then the next track (left: back) |
| <kbd>SELECT</kbd> push | Empty cell: write OFF. Cell holding anything: clear it. On the VOL / FX field: clear just that field |
| <kbd>SHIFT</kbd> + <kbd>SELECT</kbd> push | Next field: NOTE → VEL → VOL → FX (a tap on a field picks it too) |
| <kbd>REC</kbd> | [EDIT](/sp16-tracker/tracker/edit-and-follow/) on / off |
| <kbd>SHIFT</kbd> + <kbd>REC</kbd> | [FOLLOW](/sp16-tracker/tracker/edit-and-follow/) on / off |
| Pads | Play the selected instrument; with EDIT on, write the note |
| <kbd>MUTE</kbd> tap | Mute / unmute the cursor's track |
| <kbd>MUTE</kbd> held + pad n | Mute / unmute track n (the pad does not sound) |
| <kbd>STEP 1–16</kbd> | Select pool slot 1–16 of the page |
| The selected slot's <kbd>STEP</kbd> again | Empty slot: **LOAD INSTRUMENT**. Loaded: **INSTRUMENT MENU** |
| <kbd>BAR 1–4</kbd> | Select the pool page |
| <kbd>SHIFT</kbd> + <kbd>BAR 1</kbd> | Mark a [block](/sp16-tracker/tracker/blocks/) (again: unmark) |
| <kbd>SHIFT</kbd> + <kbd>BAR 2</kbd> / <kbd>3</kbd> / <kbd>4</kbd> | Copy / cut / paste the block |
| <kbd>SHIFT</kbd> + <kbd>STEP 13</kbd> | **INSTRUMENT** (the instrument list and [phrases](/sp16-tracker/instruments/phrases/)) |
| <kbd>SHIFT</kbd> + <kbd>STEP 15</kbd> / <kbd>16</kbd> | Insert / delete a row on the cursor's track |
| Tap the selected track's header | Its CHANNEL menu |
| <kbd>HOME</kbd> | **LIVE** |

## Row direction

**UTILITY › PADS & STRIP › ROW DIRECTION** sets which way <kbd>SELECT</kbd> and knob 1 move:

- **CW = DOWN** (default): clockwise moves down the rows.
- **CW = UP**: clockwise moves up.

It also applies to PHRASE's lines and the ARRANGER's positions. A computer keyboard's <kbd>↑</kbd> <kbd>↓</kbd>
always move up and down the page.
