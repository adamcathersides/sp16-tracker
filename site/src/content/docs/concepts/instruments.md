---
title: Instruments and the pool
description: The pool of 64 instrument slots, the selected slot, the signal path from instrument to master, and TRACKER versus LIVE.
---

Every sound comes from the **pool**. This page explains how the pool works and where an instrument's sound goes.

## The pool

- The pool has **64 instrument slots**, numbered **01–64**.
- A slot holds a **sample**, a **CLAP plug-in** synth or a **MIDI** instrument for external gear.
- **The pool is the only source of sound.** Every note, every pad hit and every recording plays a pool instrument.
- Any track can play any instrument.

## The selected slot

One slot is always **selected**. It is the one that:

- the pads play,
- new notes get,
- everything that loads a sound fills: **LOAD INSTRUMENT**, the browser, **SAMPLING** and **LIVE SAMPLING**.

| Control | Picks |
|---|---|
| <kbd>STEP 1–16</kbd> | A slot of the current page |
| <kbd>BAR 1–4</kbd> | The page: 01–16, 17–32, 33–48, 49–64 |
| The **POOL** panel | Any of the 64 slots, in a list |

More in [The pool](/sp16-tracker/instruments/pool/).

## What a sample instrument holds

A sample instrument keeps freesp16's full sample handling:

- region, loop, reverse, pitch and time-stretch,
- its own slice table,
- its own amp envelope,
- **two FX** and an **LFO** of its own.

## The signal path

```
instrument voice
  → its amp envelope
  → its FX1 → its FX2        (its LFO modulates them)
  → the track the note is on
  → track FX1 → track FX2
  → mixer (volume, pan, send)
  → master
```

The instrument's FX belong to the instrument and go with it to any track. The track's FX belong to the track and
treat everything played on it.

## Plug-in instruments

A plug-in instrument has a **single running instance**. Its audio always runs through its **OUTPUT TRACK**,
whichever track its notes were written on.

## Two ways to play

| Page | For | The pads |
|---|---|---|
| **TRACKER** | Writing and editing patterns | Play the selected instrument; with EDIT on, they also write notes |
| **LIVE** | Performing | A 16-pad kit or a keyboard. <kbd>STEP</kbd> keys queue patterns live |

The <kbd>HOME</kbd> key switches between the two.
