---
title: Views and waveforms
description: Choose how much of each cell the TRACKER shows, and add a waveform of each track's output.
---

Narrow views fit more of the pattern on screen; wide views show every field. A waveform lane can show what each
track is playing.

## Views

Turn knob 6 <kbd>VIEW·PAT</kbd> to set how much of each cell is shown.

| View | Shows per track |
|---|---|
| **AUTO** | The widest view in which all 16 tracks fit |
| **FULL** | NOTE INS VEL VOL FX |
| **WIDE** | NOTE INS VEL VOL |
| **MEDIUM** | NOTE INS |
| **COMPACT** | NOTE |
| **RAIN** | One glyph per cell: an overview of the pattern |

The cursor's track is always shown in full, so you can edit in any view. The view, octave and edit step are kept
when you leave the screen and across restarts.

![FULL view: every field of each track, including the FX column](~/assets/shots/tracker-full.png)

![COMPACT view: only the notes, all 16 tracks](~/assets/shots/tracker-compact.png)

![RAIN view: one glyph per cell across the pattern](~/assets/shots/tracker-rain.png)

## Track waveforms

A lane under the column headers shows each track's output as a waveform, in the track's colour. It is what the
track adds to the mix: after its instrument's FX, its own FX1 / FX2 and its fader.

![TRACKER with the waveform lane under the headers](~/assets/shots/tracker-waveforms.png)

- A muted or silent track is a flat line.
- The picture starts at a rising zero crossing, so a held note stands still.
- Quiet tracks are scaled up (up to 4×) so their shape stays readable.

### Turn it on

| Where | Control |
|---|---|
| TRACKER, knob page 2 | Knob 5 <kbd>WAVEFORM</kbd>: OFF, SMALL or LARGE |
| Computer keyboard | <kbd>Ctrl</kbd> + <kbd>O</kbd> cycles OFF › SMALL › LARGE |
| Settings | **UTILITY › DISPLAY › WAVEFORM** |

**SMALL** costs the pattern one row on screen, **LARGE** two. The setting is kept across restarts. The waveforms
are only collected while the TRACKER shows them.

**UTILITY › DISPLAY › WAVEFORM LINE** sets the trace's thickness: FINE, THIN (default), MEDIUM or THICK.

### Lane meters

Knob 6 <kbd>METER</kbd> on knob page 2 (or **UTILITY › DISPLAY › WAVEFORM METER**) adds a level meter at the right
of each waveform.

- It shows the track's left and right level, as on the [MIXER](/sp16-tracker/mixer/), in the same colours: amber
  from −6 dB, red from −1 dB, with a peak line.
- In the narrow views (COMPACT, RAIN), where a waveform would be too small, the lane shows the meter alone.
- The meter shows only while the waveform lane is on.
