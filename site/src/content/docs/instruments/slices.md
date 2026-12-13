---
title: Slices
description: Cut an instrument's sample into slices on SET SLICE, then play them from cells, pads or notes.
---

Every sample instrument keeps a **slice table**: points that cut its sample into parts. Use slices to play a break or a
loop in pieces, from any point.

![SET SLICE: the waveform with slice markers and the slice knobs](~/assets/shots/set-slice.png)

## Setting slices

Open **SET SLICE** from the [PLAYBACK](/sp16-tracker/instruments/playback/) page's rail.

| Rail button | What it does |
|---|---|
| **ADD SLICE** | Add a slice point. |
| **DELETE SLICE** | Remove the selected slice. |
| **GRID SLICE** | Cut the sample into equal slices on a grid. |

| Knob | What it sets |
|---|---|
| 1 <kbd>SLICE No.</kbd> | Which slice you are editing. |
| 2 <kbd>POSITION</kbd> | Move the slice point. |
| 3 <kbd>START</kbd> | The slice's start. |
| 4 <kbd>END</kbd> | The slice's end. |
| 5 <kbd>AREA</kbd> | Which group of 16 slices the SLICE pads play. |

Points move freely and snap to zero crossings.

## Three ways to play slices

| Way | How it plays |
|---|---|
| **`Sxx` in a cell** | The note starts at slice xx and keeps its pitch. A sliced break can be played chromatically from any point. See [the FX column](/sp16-tracker/tracker/commands/fx-column/). |
| **SLICE pad mode** (TRACKER or LIVE) | Pad n plays slice n of the current AREA. On **TRACKER** with EDIT on, it writes `C-4 Sxx`. |
| **SLICED notes** | Each note plays one slice: C-4 = slice 1, C#4 = slice 2, and so on. |

Turn SLICED notes on in either place:

- Load with **LOAD TO** set to **SLICES** ([Loading sounds](/sp16-tracker/instruments/loading/#load-to-folders-and-sliced-loops)).
- Knob 2 **SLICES** on the SLICES knob page of the [INSTRUMENT page](/sp16-tracker/instruments/phrases/#the-instrument-page).
