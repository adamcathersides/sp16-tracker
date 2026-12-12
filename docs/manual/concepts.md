---
title: Concepts
nav_order: 3
---

# Concepts

## Song, patterns and the order list

- A **pattern** is a grid of **rows** (1–256, default 64) by **16 tracks**. Rows are time: the song plays them top to
  bottom at the song's tempo.
- **LPB** (lines per beat) sets how many rows make one beat. At the default LPB 4 a row is a sixteenth note, and the
  rows of each beat start brighter (00, 04, 08 …).
- The **song** is an **order list**: a sequence of positions, each naming the pattern it plays. A pattern can appear
  any number of times. You edit the order list in the [ARRANGER](arranger.md).
- A new project has an empty order list; then the pattern you are editing simply loops. The first edit in the
  ARRANGER turns it into song position 00.
- Patterns are numbered **00–255** in decimal everywhere.

## Tracks are mixer channels

Each of the 16 tracks is a **channel on a mixing desk**: volume, pan, send, mute / solo, output, and two insert
effects (**FX1 / FX2**). A track does **not** own a sound. Whatever note lands on a track is played by an instrument
from the pool and then passes through that track's channel.

A track plays one note at a time, like a classic tracker channel: a new note on the same track cuts the previous one
(an instrument's FX tails are kept when the same instrument plays again).

Tracks can be named (see [Mixer and channels](mixer.md)); names show in the TRACKER's column headers.

## Cells

Each cell (one row of one track) can hold:

| Field | Shown as | Meaning |
|---|---|---|
| Note | `C-4`, `D#5`, `---` | The pitch, C-0 to B-9. `---` = empty |
| Note stop | `OFF` / `^^^` | **OFF** releases the note (its envelope's release plays); **CUT** stops it at once |
| Instrument | `01`–`64`, `..` | Which pool slot plays the note. `..` = the track's last instrument |
| Velocity (VEL) | `7F`, `40`, `..` | How hard the note is played, hexadecimal 01–7F |
| Volume (VOL) | `80`, `40`, `..` | The track's instrument level from this row on, 00–80; holds until the next VOL |
| Command (FX) | `S03`, `W80` … | An effect command: `Sxx` play from slice xx, `Wxx` send amount (see [Pattern commands](commands.md)) |

**Classic tracker instruments:** an empty instrument field repeats the last instrument named on that track. Before the
first named one, the track uses the instrument it ends the song with (the song loops); a track that never names one
plays slot 01.

## Instruments and the pool

- The **pool** has **64 instrument slots, 01–64**. A slot holds a **sample** or a **CLAP plug-in** synth.
- **The pool is the only source of sound.** Every note, every pad hit and every recording plays a pool instrument.
- One slot is always **selected**. The pads play it, new notes get it, and everything that loads a sound — LOAD
  INSTRUMENT, the browser, SAMPLING, LIVE SAMPLING — fills it.
- **STEP 1–16** pick a slot of the current page; **BAR 1–4** pick the page (01–16, 17–32, 33–48, 49–64). The
  **POOL** panel lists all 64.
- A sample instrument keeps freesp16's full sample handling: region, loop, reverse, pitch, time-stretch, its slice
  table, its amp envelope, **two FX** and an **LFO** of its own.

## The signal path

```
instrument voice → its amp envelope → its FX1 → its FX2 (its LFO modulates them)
     → the track the note is on → track FX1 → track FX2 → mixer (volume, pan, send) → master
```

A plug-in instrument has a single running instance; its audio always runs through its **OUTPUT TRACK**, whichever
track the notes were written on.

## Modes of playing

- **TRACKER** — write and edit patterns; pads enter notes when EDIT is on, or just play when it is off.
- **LIVE** — perform: pads as a 16-pad kit or a keyboard; STEP keys queue patterns live.

The **HOME** key toggles between the two.
