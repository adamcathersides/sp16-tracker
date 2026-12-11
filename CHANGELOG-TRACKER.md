# SP-16 Tracker changelog

Hand-written notes for the bigger SP-16 Tracker versions, newest first. Every merge to `main` is released by the
pipeline (.github/workflows/release.yml) on the [releases page](https://github.com/adamcathersides/sp16-tracker/releases);
a release whose version has a `## [<version>]` section here gets it as its notes, the others list their commits.
Changes of freesp16 itself, up to the version this fork is based on, are in [CHANGELOG.md](CHANGELOG.md).

## [0.1.5]

### Fixed
- **The Linux desktop download drew no text**: its font atlases were not inside the program, and the release ships
  it as a single file. Both atlases are now built in (the SP-16 build already carried its own), and the release
  checks for them.
- MIDI: input merged into an output right after the port was attached could be lost (the output thread discarded
  it as left over from before). This also made a CI test fail now and then.

## [0.1.4]

### Added
- **ARRANGER**: patterns get a **name** (NAME on the rail, on-screen keyboard) and a **colour** (knob 6, the 16 track
  colours); both show on the list and in the TRACKER's footer.
- **ARRANGEMENT / LIVE mode**: switch between playing the order list and looping a pattern — the mode chip or SELECT
  push on LIVE, MODE on the ARRANGER. The switch happens where the playing pattern ends.

### Changed
- **JAM is now LIVE.** Its patterns are numbered 00–255 like the ARRANGER's and TRACKER's (STEP 1 of BAR 1 = PAT 00).
- TRACKER: **SELECT push** writes OFF / clears the cell (no SHIFT needed); SHIFT + SELECT push swaps NOTE ↔ VEL.
- ARRANGER: the EDIT rail button is gone (SELECT push or a tap on the cursor's row edits the pattern).

### Fixed
- Once JAM had queued a pattern there was no clear way back to the song, and the live loop survived restarts. The
  app now always starts in ARRANGEMENT, and the mode can be switched from LIVE and the ARRANGER.

## [0.1.0]

The first release: the SP-16 as a tracker, built on freesp16 0.5.0. Experimental — many features are tested
automatically but not yet played on the hardware. Projects are not compatible with freesp16 or the stock software.

### Added
- **TRACKER**, the home screen: patterns of up to 256 rows × 16 tracks; cells with note, instrument, volume and a
  command. EDIT / FOLLOW, live recording with micro timing, blocks (mark, copy, cut, paste), insert / delete, OFF and
  CUT, track mutes, five view densities.
- **The instrument pool**: 64 slots of samples or CLAP plug-in synths, picked with STEP 1–16 and BAR 1–4, listed in
  the POOL panel (SCENE key). Any track plays any instrument; an empty INS repeats the track's last one.
- **Instruments** keep freesp16's sample handling (PLAYBACK, SET SLICE, AMP ENVELOPE) and get two FX and an LFO of
  their own; SAMPLING and LIVE SAMPLING record into the selected slot; phrases play short note patterns transposed
  by the triggering note.
- **`Sxx`** starts a note at slice xx of its instrument; SLICE pads on TRACKER write it.
- **ARRANGER**: the song's order list (new, clone, repeat, delete, move; pattern length and LPB).
- **JAM**: the pads as a kit, keys or slices; STEP keys queue patterns live.
- **CHANNEL menu**: a track's name, FX1 / FX2 and mixer strip, from the TRACKER's column headers or the MIXER.
- A user manual: https://adamcathersides.github.io/sp16-tracker/

### Removed (compared with freesp16)
- The step sequencer, scenes, parameter locks and motion lanes; stock SP-16 project import / export.
