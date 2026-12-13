---
title: Cells
description: What one cell of a pattern holds — note, instrument, velocity, volume, command — and how an empty instrument field works.
---

A **cell** is one row of one track. It holds one note and everything about how that note plays.

```
C-4 01 7F 40 S03
 │   │  │  │  └── FX: a command (here: play from slice 03)
 │   │  │  └───── VOL: the level from this row on
 │   │  └──────── VEL: how hard the note is played
 │   └─────────── INS: the pool slot that plays it
 └─────────────── NOTE: the pitch
```

## The fields

| Field | Shown as | Meaning |
|---|---|---|
| Note | `C-4`, `D#5`, `---` | The pitch, C-0 to B-9. `---` = empty |
| Note stop | `OFF` / `^^^` | **OFF** releases the note: its envelope's release plays. **CUT** (`^^^`) stops it at once |
| Instrument (INS) | `01`–`64`, `..` | Which pool slot plays the note. `..` = the track's last instrument (below) |
| Velocity (VEL) | `7F`, `40`, `..` | How hard the note is played, in hexadecimal, 01–7F |
| Volume (VOL) | `80`, `40`, `..` | The track's instrument level from this row on, 00–80. It holds until the next VOL |
| Command (FX) | `S03`, `W80` … | An effect command: `Sxx` plays from slice xx, `Wxx` sets the send amount, `Zxx` picks a phrase |

The commands are explained in [Pattern commands](/sp16-tracker/tracker/commands/). Which fields you see depends on
the **TRACKER**'s [view](/sp16-tracker/tracker/views/); the cursor's track always shows them all.

## An empty instrument repeats the last one

Like a classic tracker, an empty INS field (`..`) means "the last instrument named on this track".

| Situation | The note plays |
|---|---|
| An instrument was named higher up on this track | That instrument |
| No instrument named yet, but one is named later in the song | The instrument the track ends the song with (the song loops) |
| The track never names an instrument | Slot 01 |

So you only need to write the instrument when it changes:

```
row  track 02
00   C-4 02 ..       slot 02
04   D-4 .. ..       still slot 02
08   C-4 05 ..       slot 05 from here on
12   E-4 .. ..       slot 05
```
