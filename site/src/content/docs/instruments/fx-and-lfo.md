---
title: FX and LFO
description: Each instrument's two effects and its LFO.
---

Each instrument has **two effects** and **one LFO** of its own. They travel with the instrument, onto whichever track
plays it. Open them from the **FX1**, **FX2** and **LFO** cards of the [INSTRUMENT MENU](/sp16-tracker/instruments/menu/).

## FX1 and FX2

![An instrument's FX1 page: the effect and its knobs](~/assets/shots/fx1.png)

An instrument's effects process **only that instrument's sound**, before the track's own channel effects.

| Control | What it does |
|---|---|
| **SELECT FX** | Pick the effect (freesp16's built-in effects). |
| **BYPASS** | Switch the effect off. |
| Knobs | The effect's settings, as on any freesp16 FX page. |

When a track switches to another instrument, that instrument's FX take over the track's instrument-FX lane. The same
instrument playing again keeps its effect tails ringing.

To see how instrument FX and track FX fit together, read [Track FX and instrument FX](/sp16-tracker/mixer/fx/).

## LFO

![LFO: speed, depth, phase, destination and shape](~/assets/shots/lfo.png)

One LFO per instrument. Its destinations include the instrument's own FX1 / FX2 settings.

| Knob | What it sets |
|---|---|
| 1 <kbd>SPEED</kbd> | How fast it moves. |
| 2 <kbd>DEPTH</kbd> | How far it moves. |
| 3 <kbd>PHASE OFFSET</kbd> | Where in its cycle it starts. |
| 4 <kbd>DESTINATION</kbd> | What it moves. |
| 5 <kbd>SHAPE</kbd> | Its wave shape. |

Rail: **DESTINATION**, **SHAPE**, **SETTING** and **SYNC**.

:::note
Plug-in instruments have no instrument FX or LFO yet.
:::
