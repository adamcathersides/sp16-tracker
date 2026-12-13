---
title: Pads, pad modes and lamps
description: What the pads play in each pad mode, and what the STEP and BAR lamps mean.
---

The pads always play something from the [pool](/sp16-tracker/instruments/pool/). The four pad mode keys under them
decide what, and the STEP and BAR lamps tell you which slot is selected.

![The pads, the pad mode keys and the touch strip](~/assets/panel/pads.svg)

## Pad modes

Press a pad mode key to switch. Its lamp shows the mode you are in.

| Pad mode key | On the TRACKER | On LIVE |
|---|---|---|
| none / <kbd>TRACK</kbd> | The selected instrument, chromatic: pad 1 = C of the octave, pad 2 = C#, … | **KIT**: pad *n* plays its kit instrument on track *n* |
| <kbd>SCALE</kbd> | (as above) | **KEYS**: the selected instrument, chromatic, on the selected track |
| <kbd>SLICE</kbd> | The selected instrument's slices: each pad writes `C-4` + `Sxx` | **SLICES**: the selected instrument's slices |
| <kbd>MUTE</kbd> | Tap: mute the cursor's track. Hold + pad *n*: mute track *n* | Pads toggle track mutes |

Pad 1 is the bottom-left pad; pad 16 is top right.

:::tip
On the TRACKER the pads only **write** notes while EDIT is on (<kbd>REC</kbd>). With EDIT off they just play, so you
can try sounds without touching the pattern.
:::

## STEP and BAR lamps

![The STEP and BAR keys](~/assets/panel/steps.svg)

The 64 pool slots are shown 16 at a time. The **BAR** keys pick the page (01–16, 17–32, 33–48, 49–64); the lit BAR
key is the page you are on. The **STEP** keys show the slots of that page:

| Lamp | Means |
|---|---|
| White | The selected slot |
| Amber (dim) | A slot holding a sample |
| Blue | A slot holding a plug-in |
| Off | An empty slot |

On **LIVE** the STEP keys show patterns instead: see [Queueing patterns](/sp16-tracker/live/queueing/).

## The touch strip and the analog filter

The touch strip (with <kbd>MODE</kbd> and <kbd>HOLD</kbd>), the analog filter, and <kbd>MAIN OUT</kbd> work as in
freesp16. The strip can also drive the [XY FX](/sp16-tracker/mixer/xy-fx/) pad.
