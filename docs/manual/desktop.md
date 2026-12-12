---
title: Desktop version
nav_order: 11
---

# Desktop version (Linux)

The same app runs natively on a Linux PC (x86-64) in a window: the same screens, engine, effects and projects as on
the SP-16. It is handy for writing songs away from the unit, for trying the firmware without a stick, and for
development. The screenshots in this manual are exactly what the window shows.

The computer keyboard stands in for the panel and the mouse for the touch screen. (The SP-16 itself does not read a
computer keyboard: the keys below are desktop-only.)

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

The keyboard is laid out like the panel. The default map (change it on the **KEYBOARD MAP** page in UTILITY):

### Pads and STEP keys

```
 1  2  3  4      pads 13–16          5 6 7 8 9 0 - =    STEP 1–8
 Q  W  E  R      pads  9–12          T Y U I O P [ ]    STEP 9–16
 A  S  D  F      pads  5–8
 Z  X  C  V      pads  1–4
```

Pads play at a fixed velocity; hold **K** (ACCENT) for full velocity.

### Transport and navigation

| Key | Panel control |
|---|---|
| **Space** | PLAY |
| **B** | STOP |
| **G** | REC (EDIT on the TRACKER; Shift + G = FOLLOW) |
| **Shift** | SHIFT |
| **Esc** | BACK |
| **Home** or **`** | HOME (TRACKER ↔ LIVE) |
| **Return** | SELECT push |
| **,** / **.** | SELECT turn left / right |
| **Delete**, **Backspace** | CLEAR (the TRACKER: the cell or the block) |
| **N** / **M** / **J** | TAP / CUE / ERASE |
| **;** / **'** | NUDGE down / up (held) |

### Knobs

The six knobs are reached one at a time: **←** / **→** (or **Ctrl + 1–6**) pick the knob, **↑** / **↓** turn it.
On the TRACKER's ROW knob ↑ moves down the rows by default; set **UTILITY › PADS & STRIP › ROW DIRECTION** to
**CW = UP** to make ↑ move up the page (it also flips the unit's ROW knob and SELECT).
**Alt + ↑ / ↓** turns it as SHIFT + knob does on the panel (fine steps, or the knob's SHIFT function — on the TRACKER
e.g. a beat on ROW, the instrument on TRK·INS). Knob 1 is picked at start, so ↑ ↓ move through the TRACKER's rows.

### Function keys

| Key | Panel control |
|---|---|
| **F1–F4** | BAR 1–4 |
| **F5** / **F6** / **F7** / **F8** | Pad modes TRACK / MUTE / SLICE / SCALE |
| **F9** | SCENE (opens / closes the POOL panel) |
| **F10** | PATTERN |
| **F11** / **F12** | Touch strip MODE / HOLD |

### Super-key shortcuts (the Windows key)

| Keys | Action |
|---|---|
| **Super + C** / **Super + V** | Copy / paste (the TRACKER's block) |
| **Super + Z** / **Super + Shift + Z** | Undo / redo |
| **Super + 1 / 2 / 3 / 4** | MIXER / BROWSE / UTILITY / PROJECT |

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
