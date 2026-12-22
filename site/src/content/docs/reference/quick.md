---
title: Quick reference
description: Every control on one page — panel keys, knobs and the cell display, screen by screen.
---

Every control on one page, grouped by screen. For the computer keyboard, see [Keys](/sp16-tracker/desktop/keys/).

## Everywhere

| Control | Action |
|---|---|
| <kbd>HOME</kbd> | TRACKER ↔ LIVE (from other screens: TRACKER) |
| <kbd>SHIFT</kbd> + <kbd>HOME</kbd> | UTILITY |
| <kbd>BACK</kbd> | Previous screen |
| <kbd>PLAY</kbd> / <kbd>STOP</kbd> | Start / stop. STOP silences everything. |
| <kbd>SCENE</kbd> | POOL panel |
| <kbd>STEP 1</kbd>–<kbd>16</kbd> | Select a slot of the page (LIVE: queue a pattern) |
| <kbd>BAR 1</kbd>–<kbd>4</kbd> | Slot page (LIVE: pattern bank) |
| The selected slot's <kbd>STEP</kbd> again | Empty → **LOAD INSTRUMENT**; loaded → **INSTRUMENT MENU** |

### Touch

| Tap | Opens |
|---|---|
| The INS chip | POOL panel |
| POS · PAT · ROW | **ARRANGER** |
| BPM / QUANTIZE | Tempo and quantise |
| Slot A (top left) on TRACKER | **PROJECT** |

## TRACKER

### Knobs

| Knob | Turn | With <kbd>SHIFT</kbd> |
|---|---|---|
| 1 <kbd>ROW</kbd> | Row | Beat |
| 2 <kbd>TRK·INS</kbd> | Track | Instrument |
| 3 <kbd>NOTE</kbd> | Note; below the lowest: OFF, then CUT. On the FX field: the command. | Insert (→) / delete (←) a cell |
| 4 <kbd>VEL</kbd> / <kbd>VOL</kbd> / <kbd>FX VALUE</kbd> | Velocity, VOL or the command's value (by field) | `Sxx` slice (VEL field); one at a time (VOL / FX) |
| 5 <kbd>OCT·STEP</kbd> | Octave | Edit step |
| 6 <kbd>VIEW·PAT</kbd> | View density | Pattern |
| <kbd>SELECT</kbd> turn | Row | Field: NOTE, VEL, VOL, FX, across the tracks |

### Knob page 2

Tap the strip's tab to switch.

| Knob | Sets |
|---|---|
| 1 | PATTERN |
| 2 | ROWS |
| 3 | LPB |
| 4 | COLOUR |
| 5 | WAVEFORM: track waveforms OFF / SMALL / LARGE |
| 6 | METER: lane meters beside the waveforms |

### Keys and pads

| Control | Action | With <kbd>SHIFT</kbd> |
|---|---|---|
| <kbd>SELECT</kbd> push | OFF on an empty cell; else clear (on VOL / FX: that field) | Next field: NOTE → VEL → VOL → FX |
| <kbd>REC</kbd> | EDIT | FOLLOW |
| Pads | Play; with EDIT on, write | |
| <kbd>MUTE</kbd> | Mute the cursor's track; held + pad n: track n | |
| <kbd>BAR 1</kbd>–<kbd>4</kbd> | Slot page | Mark / copy / cut / paste a block |
| <kbd>STEP 13</kbd> | Select slot | **INSTRUMENT** page |
| <kbd>STEP 15</kbd> / <kbd>16</kbd> | Select slot | Insert / delete a row |
| Tap the selected track's header | **CHANNEL** menu | |

## LIVE

| Control | Action |
|---|---|
| Pads | KIT / KEYS / SLICES / MUTE, by pad mode |
| Hold a pad + <kbd>STEP</kbd> n | The pad plays slot n of the BAR page |
| <kbd>STEP</kbd> n | Queue a pattern of the bank (the playing one again: back to the ARRANGEMENT) |
| <kbd>BAR 1</kbd>–<kbd>4</kbd> | Pattern bank |
| <kbd>SELECT</kbd> push / tap the mode chip | ARRANGEMENT ↔ LIVE |

## ARRANGER

| Control | Action |
|---|---|
| <kbd>SELECT</kbd> turn / push | Position / edit its pattern |
| <kbd>SHIFT</kbd> + <kbd>SELECT</kbd> push, or <kbd>SHIFT</kbd> + tap a row | JUMP there (playing: at the next row; stopped: PLAY starts there) |
| Knobs | POSITION · PATTERN · ROWS (<kbd>SHIFT</kbd>: 1 row) · LPB · MOVE · COLOUR |
| Rail | NEW · CLONE · REPEAT · DELETE · LOOP · MODE (ARRANGEMENT ↔ LIVE) |
| **LOOP** / <kbd>SHIFT</kbd> + **LOOP** | Loop the cursor's position / extend the loop to it. LOOP inside the loop = off. |
| **NAME** (tap) | The pattern's name (on-screen keyboard) |
| **COLOUR** (tap) | The colour picker |

### Colour picker

| Control | Action |
|---|---|
| Field + BRIGHT bar | Touch or drag |
| Knobs | HUE · SAT · BRIGHT |
| <kbd>SELECT</kbd> turn / tap | RECENT colours |
| <kbd>SELECT</kbd> push / **OK** | Keep it |
| **NONE** · **CANCEL** | No colour / leave unchanged |

## PHRASE

| Control | Action |
|---|---|
| <kbd>REC</kbd> | EDIT |
| Pads / <kbd>SHIFT</kbd> + pad | Note / OFF |
| <kbd>SELECT</kbd> turn | Line |
| <kbd>SELECT</kbd> push | OFF on an empty line, else clear it |
| <kbd>SHIFT</kbd> + <kbd>SELECT</kbd> push | Field NOTE ↔ VEL |
| <kbd>BAR 1</kbd>–<kbd>4</kbd> | Lines 0 / 16 / 32 / 48 |
| <kbd>SHIFT</kbd> + <kbd>SELECT</kbd> turn | Field, across the columns |
| Knobs | LINE · PHRASE · NOTE · LINES (<kbd>SHIFT</kbd>: LOOP) · LPB · COLS (1–4 chord columns). Page 2 (tap the tab): BASE |
| NOTE knob | On the VEL field: velocity. The cursor stays. <kbd>SHIFT</kbd>: insert / delete a line. |
| Keyboard | As TRACKER: <kbd>Delete</kbd> clears, <kbd>Insert</kbd> / <kbd>Backspace</kbd> lines, <kbd>←</kbd> <kbd>→</kbd> fields, edit step, octave |

## MIDI instrument

See [MIDI instruments](/sp16-tracker/instruments/midi/).

| Control | Action |
|---|---|
| 1 <kbd>PORT</kbd> | DIN · USB · BOTH · each USB-A device |
| 2 <kbd>CHANNEL</kbd> | 01–16 |
| 3 <kbd>PROGRAM</kbd> | 0–127, `--` = none |
| 4 <kbd>BANK</kbd> | Bank MSB |
| 5 <kbd>TRANSPOSE</kbd> | −48 to +48 |
| 6 <kbd>OUT TRK</kbd> | Track that carries the returned audio |
| Page 2: <kbd>AUDIO IN</kbd> · <kbd>VOICES</kbd> · <kbd>SEND EARLY</kbd> · <kbd>BANK LSB</kbd> | OFF / STEREO / LEFT / RIGHT · POLY / MONO · 0–100 ms · bank LSB |
| **MEASURE** (rail) | Measure the round trip; sets SEND EARLY. Song stopped. |

## Cell display

| Display | Meaning |
|---|---|
| `C-4` `C#4` | Note (octave 0–9) |
| `---` | No note |
| `OFF` | Release |
| `^^^` | Cut |
| `01`–`64` / `..` | Instrument / repeat the track's last |
| VEL `01`–`7F` / `..` | Velocity (hex) / full |
| VOL `00`–`80` / `..` | Track level from this row on (hex; `80` = full) / unchanged |

## FX commands

| Command | Effect |
|---|---|
| `Sxx` | Play from slice xx |
| `Wxx` | The track's send amount from this row on (`00`–`FF`) |
| `Zxx` | Phrase: `Z00` = a plain hit (`HIT`), `Z01`–`Z16` = that phrase |
