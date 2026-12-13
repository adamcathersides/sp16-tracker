---
title: Song, patterns and tracks
description: How a song is built — patterns of rows and tracks, LPB, the order list — and why tracks are mixer channels.
---

You write music in **patterns** and string them into a **song**. This page explains the pieces and how they fit.

## Patterns and rows

- A **pattern** is a grid: **rows** going down, **16 tracks** going across.
- Rows are time. The song plays them top to bottom, at the song's tempo.
- A pattern has 1–256 rows; a new one has 64.
- Patterns are numbered **00–255**, in decimal, everywhere.

```
        track 01   track 02   track 03 …   track 16
row 00   C-4 01     C-4 02     ---          ---
row 01   ---        ---        ---          ---
row 02   ---        ---        ---          ---
row 03   ---        ---        ---          ---
row 04   C-4 01     ---        ---          ---      ← the next beat (at LPB 4)
  …
```

## LPB: lines per beat

**LPB** sets how many rows make one beat. At the default LPB 4, a row is a sixteenth note. The first row of each beat
is drawn brighter (00, 04, 08 …).

LPB belongs to the song, so it applies to every pattern. Set it on the [ARRANGER](/sp16-tracker/arranger/) or the
**TRACKER**'s [knob page 2](/sp16-tracker/tracker/knobs/).

## The song is an order list

The **song** is an **order list**: a sequence of **positions**, each naming the pattern it plays.

| Position | Plays pattern |
|---|---|
| 00 | 00 Intro |
| 01 | 01 Verse |
| 02 | 01 Verse |
| 03 | 02 Chorus |

- A pattern can appear at any number of positions. Edit it once, and every position playing it changes.
- A new project has an empty order list. Then the pattern you edit simply loops.
- The first edit on the [ARRANGER](/sp16-tracker/arranger/) turns that pattern into song position 00.

Step by step: [Arranging your first song](/sp16-tracker/start/first-song/).

## Tracks are mixer channels

Each of the 16 tracks is a **channel on a mixing desk**: volume, pan, send, mute / solo, output, and two insert
effects (**FX1** and **FX2**).

A track does **not** own a sound. Whatever note lands on a track is played by an instrument from the
[pool](/sp16-tracker/concepts/instruments/), then passes through that track's channel.

Tracks are named in their **CHANNEL** menu (see [Mixer](/sp16-tracker/mixer/)). The names show in the **TRACKER**'s column headers.

## One note at a time per track

A track plays one note at a time, like a classic tracker channel. A new note on a track cuts the note before it.

When the same instrument plays again, its FX tails are kept, so reverb and delay ring on.
