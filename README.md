<p align="center">
  <picture>
    <source media="(prefers-color-scheme: light)" srcset="assets/logo/sp16-tracker-light.svg">
    <img src="assets/logo/sp16-tracker.svg" alt="SP16 TRACKER" width="534">
  </picture>
</p>

# SP-16 Tracker

A tracker-first firmware app for the Pioneer DJ TORAIZ SP-16. You write music as patterns of rows and 16 tracks,
play instruments from a pool of 64 samples and CLAP plug-ins, chain patterns into a song, and still jam on the pads.
It is a fork of [freesp16](https://github.com/freesp16/freesp16), the open sampler and groovebox app for the SP-16,
and just like freesp16 it runs from a USB stick without changing anything on the instrument!

![The TRACKER screen](site/src/assets/shots/tracker.png)

**User manual: [adamcathersides.github.io/sp16-tracker](https://adamcathersides.github.io/sp16-tracker/)**
(source in [`site/`](site), a Starlight site: `cd site && npm install && npm run dev` to preview)

> **Status: experimental.** This is a personal fork under active development. Features
> are covered by automated tests, but many have not yet been played on the hardware. Expect rough edges, and keep
> backups of anything you make. It is not an official freesp16 release, and the freesp16 maintainers do not support
> it: please report problems with this fork here, not upstream.

## What it does

- **Patterns** of up to 256 rows × 16 tracks; each cell holds a note, an instrument, a volume and a command (`OFF`,
  `CUT`, `Sxx` play-from-slice). Classic tracker editing: EDIT / FOLLOW, live recording with micro-timing, blocks
  (mark, copy, cut, paste), insert / delete, mutes, five view densities.
- **The pool**: 64 instrument slots, picked with the STEP and BAR keys, holding samples or CLAP plug-in synths. Any
  track can play any instrument. Each sample instrument keeps freesp16's sample handling (region, loop, reverse,
  pitch, time-stretch, a slice table) plus its own amp envelope, two effects and an LFO. Phrases: short note
  patterns inside an instrument, transposed by the note that triggers them.
- **ARRANGER**: the song's order list (new, clone, repeat, delete, move positions; pattern length and lines per beat).
- **LIVE**: the pads as a 16-pad kit (each pad its own instrument and track), a keyboard or the slices of an
  instrument; the STEP keys queue patterns live.
- **Tracks are mixer channels**: volume, pan, sends, mute / solo, two insert effects each; freesp16's mixer, send and
  master effects, XY FX, touch strip and analog filter.
- **Sampling** and **live sampling** straight into the selected instrument slot.
- **Network** on the LINK port (DHCP or a static address), an **SSH server** for debug access, a **web display**
  (the screen live in a browser) and **network audio**: MAIN and every track as uncompressed 24-bit RTP streams that
  PipeWire on Linux picks up by itself ([network](https://adamcathersides.github.io/sp16-tracker/network/),
  [network audio](https://adamcathersides.github.io/sp16-tracker/network/audio/)).

Removed compared with freesp16: the step sequencer, scenes, parameter locks, the motion lanes, and the import /
export of stock SP-16 projects (it does not open projects made with the instrument's own software).

## Install on the SP-16

The app is started by the community **[boot menu](https://github.com/freesp16/bootmenu)**, exactly as freesp16 is;
see freesp16's [installation guide](https://freesp16.github.io/install/hardware/) for the details and
troubleshooting. Download `sp16-tracker` from the
[latest release](https://github.com/adamcathersides/sp16-tracker/releases/latest), or build it yourself (below).
The same release has the Linux desktop app (`sp16-tracker-linux-x86_64`, also as a tarball with the licences; built
on Ubuntu 24.04).

1. Format a USB stick as **FAT32**.
2. Put the boot menu's `autoexec.bin` ([latest release](https://github.com/freesp16/bootmenu/releases/latest)) and
   `sp16-tracker` in the stick's **root** (a binary you built is `deliverables/unit-armel/sp16-tracker`). The file
   name sets the app's data folder (`sp16-tracker-data/`) and settings file (`sp16-tracker.conf`), so it stays apart
   from a stock freesp16 on the same stick.
3. Switch the instrument on without the stick, wait for the stock home screen, then plug the stick in. Choose the
   app in the boot menu with **SELECT** and push to start.

Projects, samples and settings live on the stick, in `<name>-data/`; nothing is written to the instrument's internal
memory. Switch off with the **POWER** button: the app saves and hands back to the boot menu, which powers down.
**UTILITY › SYSTEM › RESTART** saves and starts the app again without switching off (a new `sp16-tracker` copied to
the stick starts then); **BOOT MENU** saves and goes back to the boot menu.

Only the SP-16 is a target of this fork. freesp16 also runs on the DJS-1000; this fork has not been tried there.

## Build

Requirements: CMake 3.25 or newer, Ninja, Python 3, a C++20 compiler, and Docker for the hardware build. On Debian /
Ubuntu: `libasound2-dev libx11-dev libxext-dev libxi-dev libegl-dev libgles-dev` (Wayland: also `libwayland-dev
libxkbcommon-dev wayland-protocols`). deck (the hardware / OS layer, originally
[freesp16/deck](https://github.com/freesp16/deck), now archived) lives in this repository under `deck/` and is
maintained here.

```bash
git clone https://github.com/adamcathersides/sp16-tracker.git
cd sp16-tracker
cmake --preset linux-gcc && cmake --build --preset linux-gcc -j8 && ctest --preset linux-gcc -j8
scripts/unit-build.sh               # the SP-16 build -> deliverables/unit-armel/sp16-tracker
scripts/manual-shots.sh             # re-render the manual's screenshots after UI changes
```

### Releases

Every merge to `main` is released. Work happens on short-lived branches; when one is merged,
[`.github/workflows/release.yml`](.github/workflows/release.yml) runs the whole CI on `main` (lint, GCC / Clang /
headless builds and tests, the armel build with its tests under qemu) — skipped when CI already passed on that exact
commit, as it has for a branch fast-forwarded into `main` after its own CI went green — and, alongside it, the two release builds: the
SP-16 binary in the toolchain container and the Linux desktop app (`linux-release`, smoke-tested). When all of them
pass it publishes a release tagged `v<version>` with `sp16-tracker`, a tarball of it with the licences and install
notes, the desktop tarball, and SHA-256 sums. If anything fails, nothing is published. Nothing is committed back
to `main`.

Versions ([`scripts/tracker-next-version.sh`](scripts/tracker-next-version.sh)): `SP16_TRACKER_VERSION` in
`CMakeLists.txt` names the series and its first release (`0.1.0`); each release after it bumps the patch (`0.1.1`,
`0.1.2`, …). To start a new series, raise it (e.g. to `0.2.0`) in the branch you merge. Release notes are the
version's section in [CHANGELOG-TRACKER.md](CHANGELOG-TRACKER.md) when there is one, else the list of commits since
the previous release.

The hardware build runs in a Docker cross toolchain (deck's `toolchains/sp16/Dockerfile`) and checks that the binary
needs nothing newer than glibc 2.13. The same app also builds and runs on the Linux desktop
(`cmake --preset linux-release && cmake --build --preset linux-release`, then `deliverables/linux-release/sp16-tracker`);
the manual's [desktop chapter](https://adamcathersides.github.io/sp16-tracker/desktop/) has its keys,
mouse and settings.

## Where things are

The layout is freesp16's (see its README for the full map). This fork adds:

| Path | What |
|---|---|
| `src/model/TrackerSong.h`, `src/domain/TrackerSong.*` | the song model: patterns, cells, order list, kit; its edits |
| `src/engine/seq/TrackerPlayer.h`, `src/engine/seq/SongBuilder.cpp` | song playback in the audio engine |
| `src/gui/screens/tracker/` | TRACKER, LIVE, ARRANGER, INSTRUMENT, PHRASE screens |
| `src/gui/popups/PoolPanel.cpp` | the POOL panel |
| `src/app/views/track/Tracker.cpp` | the screens' data and commands |
| `src/app/NetworkHost.*`, `src/app/web/`, `src/app/stream/` | the LINK port (DHCP / STATIC / SSH), the web display and network audio |
| `deck/` | the hardware / OS layer (freesp16's deck, archived upstream, maintained here) |
| `tools/sp16-probe/` | a boot-menu app that reports the unit's system |
| `src/gui/widgets/Logo.*`, `assets/logo/`, `tools/logo/make-logo.py` | the logo: its pixel art (drawn by the app on the start-up splash and UTILITY › ABOUT), the SVG / PNG files made from it (README, manual, web display, the boot menu's icon) |
| `site/` | the user manual (Starlight; published to GitHub Pages by `.github/workflows/pages.yml`; how to write it: `site/WRITING.md`) |
| `tools/manual/` | the manual's annotated panel and screen pictures (SVG) |
| `docs/tracker/` | design notes and the development log |
| `tests/snapshot/test_manual.cpp` | renders the manual's screenshots (`scripts/manual-shots.sh` → `site/src/assets/shots/`) |

## Branches

- `main` — the SP-16 Tracker and the default branch. Work happens on short-lived branches merged into `main`.
- Tag `archive/tracker` — an earlier, frozen experiment: a tracker screen inside freesp16's step sequencer.

Forked from freesp16 v0.5.0.

## License

This fork is distributed under the **GNU Affero General Public License, version 3 only** ([LICENSE](LICENSE)), like
freesp16. If you distribute it or a modified version, you must offer its complete source under the same licence.
freesp16's authors also offer a commercial licence for their own code ([LICENSING.md](LICENSING.md)); that offer
is theirs and does not cover this fork's changes. The plug-in SDK ([`sdk/sp16-clap`](sdk/sp16-clap)) is MIT. Fonts
and other components are listed with their licences in [THIRD_PARTY.md](THIRD_PARTY.md).

Built on freesp16 by its authors and contributors; thanks to them and to the boot menu project.

This is an independent project. It is not affiliated with or endorsed by Pioneer DJ or AlphaTheta, nor by the
freesp16 project. TORAIZ and SP-16 are their trademarks, used here only to say which hardware this runs on. No
firmware, firmware data or factory content is included, and nothing is written to the instrument's firmware.
