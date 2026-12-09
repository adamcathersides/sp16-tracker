# SP-16 Tracker changelog

Hand-written notes for the bigger SP-16 Tracker versions, newest first. Every merge to `main` is released by the
pipeline (.github/workflows/release.yml) on the [releases page](https://github.com/adamcathersides/sp16-tracker/releases);
a release whose version has a `## [<version>]` section here gets it as its notes, the others list their commits.
Changes of freesp16 itself, up to the version this fork is based on, are in [CHANGELOG.md](CHANGELOG.md).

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
