---
title: Track FX and instrument FX
description: The two layers of insert effects — the instrument's own, and the track's — and where each sits in the signal path.
---

There are two layers of insert effects. **Instrument FX** belong to a sound and follow it to any track. **Track FX**
belong to a channel and process everything played on it.

| | Where to edit | What it processes |
|---|---|---|
| **Instrument FX1 / FX2** | The [INSTRUMENT MENU](/sp16-tracker/instruments/fx-and-lfo/) | Only that instrument's sound, wherever it plays. |
| **Track FX1 / FX2** | The [CHANNEL menu](/sp16-tracker/mixer/#the-channel-menu) | Everything on that track, after the instrument FX. |

After both come the mixer's send and master effects.

## The signal path

```
instrument voice → its amp envelope → its FX1 → its FX2 (its LFO modulates them)
     → the track the note is on → track FX1 → track FX2 → mixer (volume, pan, send) → master
```

A plug-in instrument has a single running instance. Its audio always runs through its **OUTPUT TRACK**, whichever track
the notes were written on.

## Which to use

- Put an effect on the **instrument** when it belongs to that sound, on every track it plays on.
- Put it on the **track** when it should treat everything on that channel, whatever plays there.

When a track switches to another instrument, that instrument's FX take over. The same instrument playing again keeps
its effect tails ringing.

See also [Instruments](/sp16-tracker/concepts/instruments/) in Concepts.
