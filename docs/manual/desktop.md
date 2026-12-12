---
title: Desktop version
nav_order: 11
---

# Desktop version (Linux)

The same app runs natively on a Linux PC (x86-64) in a window: the same screens, engine, effects and projects as on
the SP-16. It is handy for writing songs away from the unit, for trying the firmware without a stick, and for
development. The screenshots in this manual are exactly what the window shows.

The computer keyboard stands in for the panel and the mouse for the touch screen. The same keys work on the SP-16
with a [USB keyboard](panel.md#a-usb-keyboard-on-the-sp-16) and in the [web display](network.md).

## Build and run

There are no prebuilt desktop downloads; build it from the source. Requirements: CMake 3.25 or newer, Ninja,
Python 3, a C++20 compiler (GCC 13 or Clang), and on Debian / Ubuntu
`libasound2-dev libx11-dev libxext-dev libxi-dev libegl-dev libgles-dev` (for Wayland also `libwayland-dev
libxkbcommon-dev wayland-protocols`).

```bash
git clone https://github.com/adamcathersides/sp16-tracker.git
cd sp16-tracker
cmake --preset linux-release && cmake --build --preset linux-release
deliverables/linux-release/sp16-tracker
```

`linux-release` is the fast build for playing. The `linux-gcc` preset is a debug build with memory checkers, for
development (slower; run it with `ASAN_OPTIONS=detect_leaks=0`).

## Where things are kept

| What | Where |
|---|---|
| Settings | `~/.config/freesp16/freesp16.conf` |
| Projects, samples, preferences | `~/.local/share/freesp16/` |
| CLAP plug-ins | `~/.local/share/freesp16/Plugins/`, then the standard CLAP paths |
| Logs | `~/.cache/freesp16/logs/` |

These are the same folders a stock freesp16 desktop build uses; projects from the two are not compatible, so don't
run both from the same account without a backup.

## Keys

The computer keyboard is a **classic tracker keyboard**. The same keys work in the desktop version, on the SP-16 with a
[USB keyboard](panel.md#a-usb-keyboard-on-the-sp-16) and in the [web display](network.md). Every key can be changed
on **UTILITY › SYSTEM › KEYBOARD MAP** (a key with Ctrl and / or Shift too); the defaults:

### Notes

```
  2 3   5 6 7   9 0   =          C# D#  F# G# A#  C# D#  F#   (the octave above)
 Q W E R T Y U I O P [ ]        C  D  E  F  G  A  B  C  D  E  F  G
  S D   G H J   L ;              C# D#  F# G# A#  C# D#       (OCT)
 Z X C V B N M , . /            C  D  E  F  G  A  B  C  D  E
```

**Z** is C of the octave (OCT), **Q** (and **,**) the C above it. On TRACKER and PHRASE a note key plays the selected
instrument and, with EDIT on, writes the note at the cursor (as the pads do); on any other screen it just plays it on
the selected track. Notes have a fixed velocity of 100, or the instrument's [ENTRY VEL](instruments.md#amp-envelope).

### Cursor and editing (TRACKER, PHRASE)

| Key | Action |
|---|---|
| **↑** / **↓** | Row up / down (**Alt** or **Shift**: a beat) |
| **PgUp** / **PgDn** | 16 rows up / down |
| **Home** / **End** | First / last row |
| **←** / **→** | Field left / right: NOTE VEL VOL FX, across the tracks |
| **Tab** / **Shift + Tab** | Next / previous track |
| **Esc** | EDIT on / off (REC; **Shift + Esc** = FOLLOW) |
| **Space** | PLAY / STOP |
| **`** (left of 1) | Note OFF |
| **Delete** | Clear the cell (or the marked block) |
| **Insert** / **Backspace** | Insert / delete a row on the cursor's track |
| **Numpad /** / **Numpad \*** (or **F9** / **F10**) | Octave down / up |
| **Ctrl + ↑** / **Ctrl + ↓** | EDIT STEP up / down |
| **Ctrl + ←** / **Ctrl + →** | Previous / next instrument |
| **Return** | SELECT push |
| **Shift** | SHIFT |

On screens without a cursor (MIXER, LIVE, UTILITY …): **← →** pick a knob (the toast says which), **↑ ↓** turn it,
**PgUp / PgDn** turn SELECT (lists), **Return** pushes it.

### Other keys

| Key | Action |
|---|---|
| **Ctrl + Z** / **Ctrl + Shift + Z** | Undo / redo |
| **Ctrl + C** / **Ctrl + V** | Copy / paste (the TRACKER's block) |
| **Ctrl + 1 / 2 / 3 / 4** | MIXER / BROWSE / UTILITY / PROJECT |
| **Ctrl + B** / **Ctrl + H** | BACK / HOME (TRACKER ↔ LIVE) |
| **Ctrl + O** | Track waveforms OFF › SMALL › LARGE (TRACKER) |
| **F1–F4** | BAR 1–4 |
| **F5** / **F6** / **F7** / **F8** | Pad modes TRACK / MUTE / SLICE / SCALE |
| **F11** | SCENE (opens / closes the POOL panel) |
| **F12** | PATTERN |

On a Mac or with the Super (Windows) key, **Cmd / Super** works as **Ctrl** in these shortcuts.

## Mouse

- **Click** = a tap on the touch screen (tiles, buttons, list rows, the TRACKER's column headers).
- **Ctrl + mouse wheel** plays the touch strip; releasing Ctrl lifts the finger.

## Settings

Settings are `key=value` lines in `~/.config/freesp16/freesp16.conf`, environment variables (`FREESP16_<KEY>`, e.g.
`FREESP16_WINDOW_SCALE=1.6`) or `--key=value` on the command line; `freesp16 --help` lists them all. The useful ones:

| Setting | Values |
|---|---|
| `window_scale` | `1` (800 × 480) or `1.6` (1280 × 768); by default the largest that fits the screen |
| `display` | `x11`, `wayland` (the default when `WAYLAND_DISPLAY` is set) |
| `render` | `soft` (default) or `gles2` |
| `audio_device` | a device id from `--list_audio=1`, `jack`, or `file:<path.wav>` to record the output |
| `audio_period` | the audio buffer in frames (default 256) |
| `audio_inputs` | input channels to open (0 on a desktop by default: set it to sample from the sound card) |
| `plugins` | `0` = no CLAP plug-ins |
| `resume` | `0` = start with a new project instead of the last one |
| `splash` | `0` = no logo at start-up (`splash_ms` sets how long it shows, default 1200) |

Audio goes through ALSA's `default` device (PipeWire and PulseAudio work through it) or JACK. MIDI ports are listed
with `--list_midi=1`.
