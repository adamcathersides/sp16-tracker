---
title: Limitations
nav_order: 14
---

# Limitations

This firmware is young. Here is what to expect.

## Not yet verified

- Most features are covered by automated tests only. Several have not been heard on the hardware yet, including
  phrases, `Sxx` and the SLICE pads on the TRACKER, plug-in instruments and instrument LFOs.
- CPU and memory use on the unit with many instrument effects and plug-ins have not been stress-tested.
- The [web display](network.md#web-display-the-screen-in-a-browser) has been tried with the desktop app; its load on
  the unit is not measured yet. STATIC and OFF network modes have not been tried on the unit (DHCP and SSH have).

## Missing or partial

- **Commands:** only `Sxx`, OFF, CUT and volume so far. FX automation from the pattern and the usual tracker effects
  are planned.
- **One voice per track:** a new note on a track cuts the last. More note columns per track are planned.
- **No undo on the SP-16.** Undo and redo exist only as keyboard shortcuts in the [desktop version](desktop.md)
  (Super + Z); the unit has no panel control for them yet.
- **ARRANGER:** no loop-a-range of positions yet, no per-position track mutes.
- **LIVE:** queued patterns always switch at the pattern's end (no bar or beat quantise); holding two STEP keys does
  not loop a range; a live take cannot yet be written back into the order list. The pads don't write into the song
  from LIVE.
- **KEYS** tiles show semitone offsets, not note names.
- **Plug-in instruments:** no instrument FX lanes (their FX cards read `COMING`), no phrases, the instrument PITCH and
  VOLUME settings do not apply, and RENDER AUDIO leaves them out. A duplicated plug-in runs a second instance.
- **PHRASE** pads play the instrument's sample, not its phrase.
- **POOL:** no RENAME yet.
- Leftovers from freesp16's step sequencer still show in places: EXPORT / IMPORT SCENE on the PROJECT page. They
  will be removed.
- No import or export of stock SP-16 projects (by design).
- **Web display:** watch only (no touch, keys or panel from the browser yet), the browser's font instead of the
  unit's, plug-in graphics as grey boxes, no password; turned on in `sp16-tracker.conf`, not yet in UTILITY.

## Reporting problems

Open an [issue on GitHub](https://github.com/adamcathersides/sp16-tracker/issues) with what you did, what you
expected and what happened; a photo of the screen helps. Please report problems with this firmware there, not to the
freesp16 project.
