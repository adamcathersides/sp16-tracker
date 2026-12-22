---
title: Limitations
description: What this young firmware does not do yet, what has not been tried on the hardware, and how to report a problem.
---

This firmware is young. Here is what to expect, and where to tell us when something goes wrong.

## Not yet verified

- **Mostly tested by machine.** Most features are covered by automated tests only. Several have not been heard on
  the hardware yet: phrases, `Sxx` and the SLICE pads on TRACKER, plug-in instruments and instrument LFOs.
- **CPU and memory** on the unit with many instrument effects and plug-ins have not been stress-tested. See
  [CPU usage](/sp16-tracker/network/cpu/) for what is measured.
- **Network modes**: DHCP and SSH work on the unit; STATIC and OFF have not been tried there yet.
- **Web display**: it runs on the unit, but the cost of sending the screen is not measured yet.
- **Listening in the browser** was tried with Chrome on Linux (wired unit, the computer on Wi-Fi). Other browsers
  and phones are not tried yet.
- **Network audio** has been received from the unit with PipeWire 1.0 and 1.6. Its latency is an estimate, not
  measured yet. Multicast SEND TO, receivers other than PipeWire, and Mac / Windows are untried.

## Missing or partial

- **Commands**: VEL, VOL, OFF, CUT, `Sxx`, `Wxx` and `Zxx` so far. FX automation from the pattern and the usual
  tracker effects are planned. One FX column per cell.
- **One voice per track**: a new note on a track cuts the last. More note columns per track are planned.
- **Undo on the SP-16** needs a keyboard: a [USB keyboard](/sp16-tracker/unit/usb-keyboard/) on the unit
  (<kbd>Ctrl</kbd> + <kbd>Z</kbd>) or the web display's **UNDO** button. The panel has no undo control yet.
- **ARRANGER**: no per-position track mutes (pattern matrix).
- **LIVE**: queued patterns always switch at the pattern's end (no bar or beat quantise). Holding two STEP keys does
  not loop a range. A live take cannot yet be written back into the order list. The pads don't write into the song
  from LIVE.
- **KEYS** tiles show semitone offsets, not note names.
- **Plug-in instruments**: no instrument FX lanes (their FX cards read `COMING`), no phrases, the instrument PITCH
  and VOLUME settings do not apply. A duplicated plug-in runs a second instance.
- **MIDI instruments**: pads lag by the synth's latency (SEND EARLY only moves notes from the song). RENDER AUDIO
  does not include external audio. There is one stereo LINE IN, so at most two returns. Only class-compliant USB
  MIDI devices work. Not yet tried on the hardware with real gear.
- **PHRASE** pads play the instrument's sample, not its phrase.
- **POOL**: no RENAME yet.
- **Stock SP-16 projects**: no import or export, by design.
- **Web display**: the browser's font instead of the unit's, plug-in graphics as grey boxes, no password. No touch
  strip or analog filter knobs on the page. One finger at a time on the screen. The panel is wider than a phone's
  screen.
- **Network audio** is not strict AES67 (no PTP clock, 44.1 kHz only), so Dante equipment cannot receive it.

## Reporting problems

Open an [issue on GitHub](https://github.com/adamcathersides/sp16-tracker/issues). Say what you did, what you
expected and what happened; a photo of the screen helps.

:::note
Please report problems with this firmware here, not to the freesp16 project.
:::
