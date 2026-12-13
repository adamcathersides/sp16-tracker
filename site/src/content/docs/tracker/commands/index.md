---
title: Pattern commands
description: What a cell can do beyond "play this note" — its columns and every command.
---

A cell can do more than play a note: stop one, set a level, change a send, start from a slice or pick a phrase.
This section lists everything a cell can hold.

## The cell's columns

A cell reads `NOTE INS VEL VOL FX`. The FX column shows in the FULL [view](/sp16-tracker/tracker/views/).

| Column | Shows | Range | Empty |
|---|---|---|---|
| NOTE | `C-4`, `C#4` (octave 0–9), `OFF`, `^^^` | | `---` |
| INS | The pool slot | `01`–`64` (decimal) | `..` = the track's last instrument |
| VEL | The note's velocity | `01`–`7F` (hex) | `..` = full velocity |
| VOL | The track's level from this row on | `00`–`80` (hex) | `..` = no change |
| FX | A command letter and its value | `00`–`FF` (hex) | `...` |

See also [Cells](/sp16-tracker/concepts/cells/).

## Command list

| Command | Where | What it does |
|---|---|---|
| `OFF` | NOTE | Release the note (the envelope's release) |
| `^^^` (CUT) | NOTE | Stop the note at once |
| VEL | VEL | How hard this note is played |
| VOL | VOL | The track's level, held until the next VOL |
| `Wxx` | FX | The track's send amount, held until the next `Wxx` |
| `Sxx` | FX (or <kbd>SHIFT</kbd> + <kbd>VEL</kbd>) | Start the note at slice xx |
| `Zxx` | FX | Play phrase xx of the instrument (`Z00` = a plain hit) |

## In this section

- [Notes and volume](/sp16-tracker/tracker/commands/notes-and-volume/): OFF, CUT, VEL, VOL, the instrument, micro
  timing.
- [The FX column](/sp16-tracker/tracker/commands/fx-column/): `Wxx`, `Sxx`, `Zxx` and what is planned.
