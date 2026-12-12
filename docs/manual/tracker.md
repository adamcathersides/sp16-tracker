---
title: TRACKER
nav_order: 5
---

# TRACKER

The TRACKER is the home screen: the pattern being edited, 16 tracks across, rows down.

![TRACKER](img/tracker.png)

## Reading the screen

- **Column headers** — track number and name (`01 KICK`) over a strip in the **track's colour**. The cursor's track
  is drawn in its colour, matching the track box at the top right; a muted track reads `MUTE` and is dimmed. Tap the
  header of the selected track (or the track box) to open its [CHANNEL menu](mixer.md#the-channel-menu).
- **Track waveforms** (optional) — a small oscilloscope under each header: the track's output as you hear it (after its
  FX and fader), in the track's colour. See [Track waveforms](#track-waveforms).
- **Row numbers** on the left, decimal. The first row of each beat is brighter, and a line marks each bar.
- **Cells** — `NOTE INS VEL VOL` and, in the FULL view, the FX column. See [Concepts](concepts.md#cells).
- **The cursor band** — the row being edited (or, while playing with FOLLOW on, the row being played). The cursor's
  own track is always drawn in full, even in the narrow views.
- **Footer** — left: the selected instrument (`INS 01 · SMP · Kick 909`; `PLUG` for a plug-in; an empty slot
  says how to load one). Right: hints and the current `OCT` and `STEP`.

## Knobs

| Knob | Turn | SHIFT + turn |
|---|---|---|
| 1 **ROW** | Move the cursor one row | Move one beat (4 rows) |
| 2 **TRK·INS** | Move the cursor to another track | Select the instrument (01–64) |
| 3 **NOTE** (FX field: **FX CMD**) | Change the cell's note by a semitone (on the FX field: the command `--` / `S` / `W` / `Z`). Below the track's lowest note: **OFF**, then **CUT** | Right: **insert** an empty cell at the cursor (the notes below move down). Left: **delete** the cell (the notes below move up) |
| 4 **VEL** (VOL field: **VOL**, FX field: **FX VALUE**) | The cell's velocity (4 per detent); on the VOL field its VOL, on the FX field the command's value | On VEL: the cell's **slice** command `Sxx` (below 01 = none). On VOL / FX: one at a time |
| 5 **OCT·STEP** | The pads' octave (0–8) | The **EDIT STEP** (0–16): how far the cursor jumps after a note |
| 6 **VIEW·PAT** | The view density (below) | The pattern being edited (00–255) |

NOTE, VEL, insert / delete and the slice only change the pattern with **EDIT on**.

### Knob page 2: PATTERN

**Tap the strip's tab** (bottom left, `TRACKER  1/2`) to switch the knobs to the pattern's settings
(`PATTERN  2/2`); tap it again to go back.

| Knob | Turn | SHIFT + turn |
|---|---|---|
| 1 **PATTERN** | The pattern being edited (00–255) | |
| 2 **ROWS** | The pattern's length, 1–256: one beat (LPB rows) per detent | One row |
| 3 **LPB** | The song's lines per beat (1–32) | |
| 4 **COLOUR** | The pattern's colour: NONE or one of the 16 track colours (any colour: ARRANGER's colour picker) | |
| 5 **WAVEFORM** | The [track waveforms](#track-waveforms): OFF, SMALL or LARGE | |
| 6 **METER** | A level meter beside each waveform: OFF / ON | |

Making a pattern shorter deletes the notes past its new end (undo brings them back). The page resets to the notes
page when you leave the screen.

## Other controls

| Control | Action |
|---|---|
| **SELECT** turn | Move the cursor one row |
| **SELECT** / knob 1 direction | **UTILITY › PADS & STRIP › ROW DIRECTION**: **CW = DOWN** (default: clockwise moves down the rows) or **CW = UP**. Also PHRASE's lines and ARRANGER's positions. (The computer keyboard's ↑ ↓ always move up / down the page.) |
| **SHIFT + SELECT** turn | Move the cursor field by field across the tracks: NOTE → VEL → VOL → FX, then the next track's NOTE (left: back). Knob 2 jumps whole tracks |
| **SELECT** push | On an empty cell: write **OFF**. On a cell holding anything: **clear** it. On the VOL / FX field: clear just that field |
| **SHIFT + SELECT** push | Move the cursor to the next field: NOTE → VEL → VOL → FX (a tap on a field picks it too) |
| **REC** | **EDIT** on / off (red border, `EDIT ON`, the REC lamp lit) |
| **SHIFT + REC** | **FOLLOW** on / off |
| **Pads** | Play the selected instrument; with EDIT on, also write the note at the cursor |
| **MUTE** tap | Mute / unmute the cursor's track |
| **MUTE** held + pad n | Mute / unmute track n (the pad does not sound) |
| **STEP 1–16** | Select pool slot 1–16 of the page. The selected slot's STEP again opens it (empty: LOAD INSTRUMENT; loaded: INSTRUMENT MENU) |
| **BAR 1–4** | Select the pool page |
| **SHIFT + BAR 1** | Mark a block (again: unmark) |
| **SHIFT + BAR 2 / 3 / 4** | Copy / cut / paste the block |
| **SHIFT + STEP 13** | INSTRUMENT (the instrument list and phrases) |
| **SHIFT + STEP 15 / 16** | Insert / delete a row on the cursor's track |
| **HOME** | LIVE |

## Entering notes

1. Select the instrument (STEP / BAR, SHIFT + knob 2, or the POOL panel).
2. Put the cursor on the track and row (knobs 1 and 2, or SELECT).
3. Press **REC** for EDIT.
4. Hit a pad. Pad 1 = **C** of the octave on knob 5, pad 2 = C#, … pad 16 = D# an octave up. The note, the selected
   instrument and the pad's velocity (VEL; or the instrument's ENTRY VEL) are written; the cursor jumps **EDIT STEP** rows down. The note
   sounds as long as you hold the pad.

With EDIT STEP 0 the cursor stays put, so you can try notes on one cell. Use the NOTE knob to correct a pitch and the
VEL knob to correct a velocity. For the level of a ringing note use the [VOL field](commands.md#volume-vol).

## Stopping notes: OFF and CUT

A sample keeps playing until its end, its loop is released, or another note arrives on the track.

- **OFF** releases the note: the instrument's envelope goes into its release. Write it with **SELECT push** on
  an empty cell, or by turning **NOTE** below the lowest note.
- **CUT** (`^^^`) stops the note at once. Turn **NOTE** one further below OFF.

## EDIT and FOLLOW

- **EDIT off**: the pads only play. Nothing you do changes the pattern.
- **EDIT on**: the pads and the editing knobs write.
- **FOLLOW on** (default): while playing, the cursor follows the playing row and the pattern scrolls under it. The
  TRACKER also follows the song from pattern to pattern.
- **FOLLOW off**: the cursor stays where you put it while the playing row shows as a separate highlight, so you can
  edit one part of the pattern while it plays.

### Live recording

**EDIT + FOLLOW + PLAY** records what you play: each hit is written on the row being played, keeping its timing
inside the row (up to ±23/24 of a row). A hit late in a row goes on the next row, so slightly early playing still
lands on the beat.

![FOLLOW, playing](img/tracker-playing.png)

## Blocks

A block is a rectangle of rows and tracks.

1. Put the cursor on one corner and press **SHIFT + BAR 1** (mark).
2. Move the cursor to the other corner; the block highlights as you go.
3. **SHIFT + BAR 2** copies, **SHIFT + BAR 3** cuts. **SHIFT + BAR 1** again removes the mark.
4. Move the cursor where the block should start and press **SHIFT + BAR 4** to paste.

Each block operation is one undo step. Paste is clipped at the pattern's edges.

![EDIT on with a marked block](img/tracker-edit-block.png)

## Mutes

**MUTE** (tap) mutes the cursor's track; hold **MUTE** and hit pads to mute other tracks. A muted track's column is
dimmed and its header reads `MUTE`.

![A muted track](img/tracker-mute.png)

## Views

Knob 6 sets how much of each cell is shown. **AUTO** picks the widest view in which all 16 tracks fit.

| View | Shows per track | |
|---|---|---|
| **FULL** | NOTE INS VEL VOL FX | ![FULL](img/tracker-full.png) |
| **WIDE** | NOTE INS VEL VOL | |
| **MEDIUM** | NOTE INS | |
| **COMPACT** | NOTE | ![COMPACT](img/tracker-compact.png) |
| **RAIN** | one glyph per cell: an overview of the pattern | ![RAIN](img/tracker-rain.png) |

The cursor's track is always shown in full, so you can edit in any view. The view, octave and edit step are kept
when you leave the screen and across restarts.

## Track waveforms

![Track waveforms](img/tracker-waveforms.png)

A lane under the column headers shows each track's **output** as a waveform, in the track's colour: what that track
adds to the mix, after its instrument's FX, its own FX1 / FX2 and its fader. A muted or silent track is a flat line.
The picture starts at a rising zero crossing, so a held note stands still, and quiet tracks are scaled up (up to 4×)
so their shape stays readable.

Turn it on with **knob 5 WAVEFORM** on [knob page 2](#knob-page-2-pattern), **Ctrl + O** on a keyboard (cycles OFF ›
SMALL › LARGE), or **UTILITY › DISPLAY › WAVEFORM**. **SMALL** costs the pattern one row, **LARGE** two. The
setting is kept across restarts. The engine only collects the waveforms while the TRACKER shows them.
**UTILITY › DISPLAY › WAVEFORM LINE** sets the trace's thickness: FINE, THIN (default), MEDIUM or THICK.

**Knob 6 METER** on knob page 2 (or **UTILITY › DISPLAY › WAVEFORM METER**) adds a level meter at the right of each
waveform: the track's left and right level, as on the [MIXER](mixer.md), in the same colours (amber from −6 dB, red
from −1 dB) with a peak line. In the narrow views, where a waveform would be too small, the lane shows the meter
alone. The meter shows only while the waveform lane is on.

## Patterns

**SHIFT + knob 6** picks the pattern you edit (00–255). If the song has an order list, what plays depends on the
ARRANGER; while the order list is empty, the edited pattern loops. The pattern's length, the LPB and the colour are
on [knob page 2](#knob-page-2-pattern), and also in the [ARRANGER](arranger.md).

## Slices from the pads

With the **SLICE** pad mode on, pad n writes `C-4` with `Sxx` — slice 16 × AREA + n of the selected instrument (AREA
is set on SET SLICE) — and auditions that slice. See [Pattern commands](commands.md#sxx--play-from-a-slice).
