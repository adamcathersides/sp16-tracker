# freesp16 tracker mode — design spec (option B)

Status: draft v0.2, 2026-12-05. Base: freesp16 `main` @ dbcbceb (2026-12-05).
Decided (2026-12-05):
- Option B (tracker view + tracker features on freesp16's model). View densities borrowed from track16.
- Personal **fork** for now (no upstream coordination needed; keep changes in separate modules so a later
  upstream offer or rebase stays possible).
- Plug-in instrument in a cell plays through the **triggering track's** strip.
- SPEED / LPB: **project-wide default, optional per-pattern override**.

## 1. Goal

A tracker-style editing workflow inside freesp16 — rows × tracks, note / instrument / volume / effect
columns, any instrument in any cell, classic tracker effect commands — while keeping every existing
freesp16 feature (step sequencer, scenes, chains, arranger, mixer, FX, LFOs, CLAP, MIDI, sync) working on the
same project. The tracker is a second editor over the same song, not a separate app.

Non-goals for B: M8-style chains/phrases/tables (option C); MOD/XM/IT import (possible later via libopenmpt
loaders); more than 16 tracks.

## 2. Constraints found in the code

| Fact | Where | Consequence |
|---|---|---|
| Pattern = 16 tracks × 64 cells, `length` 1–64 | `core/Limits.h`, `model/Pattern.h` | 64 rows max per pattern in B1–B3; longer patterns are phase B4 |
| StepCell is 4 bytes (trig, velocity, offset, retrig) | `model/Pattern.h` | per-step data beyond that goes in locks or a new sparse list |
| Locks are sparse `(step, track, slot) → double`, sorted | `model/Pattern.h` | natural home for note + instrument columns; undo/serialisation already exist |
| 53 lock slots used, engine `LockSet` mask is 64 bits (static_assert) | `model/Enums.h`, `engine/seq/PatternData.h` | ~11 slots spare: enough for INSTRUMENT, not for an effect-command set |
| Sample tracks: one voice, one sample buffer per track | `engine/voice/TrackVoice.h`, `model/Track.h` | channels are mono (tracker-like, fine); per-cell instrument needs a buffer bank |
| Plugin tracks: CLAP instrument, notes via `NoteSink`, up to 4 notes/step | `engine/sources/InstrumentSource.h`, `plugin/adapters/PluginInstrument.h` | soft synths work as instruments now |
| Native format is CBOR with per-struct numbered tags; unknown tags kept and written back | `model/fields.def`, `model/Unknown.h`, `services/store/` | new fields are forward/backward safe; older builds don't lose tracker data |
| Screens/effects register themselves | README "src/ is the include root…" | tracker screen can be added without editing shared files |
| Desktop build with keyboard + mouse emulating the panel | README | most dev/testing off-device |

## 3. Data model changes

### 3.1 Instrument pool (Project)
`Project.instruments: std::vector<Instrument>` (new tag), max 128, shown as hex `00`–`7F`.

```
Instrument {
  name;
  kind: Sample | Plugin | Midi;          // what the cell triggers
  Sample:  sample (pool id), Playback, AmpEnvelope, slices, root note, default volume
  Plugin:  plug-in ref + state (reuses PluginStates)
  Midi:    port, channel, program
}
```
A track keeps its own type and settings. A cell's instrument overrides the *sound source* only;
the track's inserts, LFO, sends, output stay — a tracker channel is a mixer strip.

### 3.2 Cell columns
| Column | Stored as | Notes |
|---|---|---|
| NOTE | existing `Pitch` lock (sample) / `MidiNote` lock (MIDI, plugin) + trig | `OFF` = note-off trig, `===` cut |
| INSTR | new `LockSlot::Instrument` (1 of the 11 spare) | absent = track's own sound (today's behaviour) |
| VOL | existing `Velocity`/`Volume` lock | 00–7F |
| FX1, FX2 (FX3 later) | new `Pattern.trackerFx` sparse list `{step, track, col, cmd, param}`, sorted | new tag; doesn't touch the 64-slot mask |

Existing p-locks (filter, FX params, LFO…) stay locks and are shown/edited as extra FX columns with a
`Lxx` command, so nothing the step sequencer can do is lost.

### 3.3 Effect commands (first set)
Tick-based, ticks/row = SPEED (default 6), rows/beat = LPB (default 4).
Storage: `Project.trackerSpeed`, `Project.trackerLpb` (new tags) + `Pattern.trackerSpeed`, `Pattern.trackerLpb`
as optional overrides (absent = project value). `Fxx` changes speed/tempo while playing only (not stored).
LPB changes how many rows make a beat, i.e. the step length relative to the project BPM.
`0xy` arpeggio · `1xx`/`2xx` slide up/down · `3xx` portamento · `4xy` vibrato · `Axy` volume slide ·
`Cxx` set volume · `9xx` sample offset (→ Start) · `Exx` note delay (→ offset/ticks) · `Qxy` retrig (→ existing retrigger) ·
`Sxx` note cut · `Pxx` pan · `Fxx` tempo/speed · `Bxx` jump to pattern in chain · `Dxx` pattern break.
Commands that map onto existing engine features (offset, retrig, start, pan, volume) reuse them.

### 3.4 Stock compatibility
Stock export drops instruments and tracker FX (format has no place for them): export shows a warning
listing what is lost. Stock import unchanged. freesp16-native saves keep everything.

## 4. Engine changes

1. **Sample bank per track.** `SampleInstrument` holds the track's buffer plus buffers of pool instruments
   used on that track in the current scene (retained via existing swap/retire path). At note-on, the
   sequencer passes the cell's instrument id; voice calls `setSample` at the trigger frame (2 ms fade path exists).
   Instrument playback/envelope settings applied as a per-note parameter overlay.
2. **Plugin/MIDI instruments in cells.** A cell instrument of kind Plugin routes the note to that plug-in
   instance (one instance per instrument, shared across tracks, mixed into the track that triggered it — needs a
   per-note output routing decision, see §8 Q3). MIDI kind → existing MIDI out path.
3. **Tracker FX stage.** New `engine/seq/TrackerFx` run in the sequencer step stage: per row decodes FX
   columns, per tick applies pitch/volume/pan modulation to the track voice (real-time safe: no alloc,
   fixed tables), honours `rt-lint.py`.
4. `PatternData` gets an instrument per cell and a compact FX array built by `buildPattern`.

## 5. UI — tracker screen

- Rows vertical, playhead band fixed (track16 style), cursor row highlighted; row numbers in hex or dec (setting).
- **Density (from track16)**, knob 6 + saved per project:
  `AUTO` (widest that fits all 16 tracks) · `FULL` NOTE INS VOL FX1 FX2 · `WIDE` NOTE INS VOL FX1 ·
  `MEDIUM` NOTE INS · `COMPACT` NOTE · `RAIN` one glyph. track16 uses 14/10/6/3/1 chars per column;
  ours are wider in FULL (two FX columns) — target ≈ 17/13/6/3/1 at 800 px.
  Narrow densities still edit: the column under the cursor expands to FULL ("focus column").
- **Editing on the panel:** SELECT jog = move row (SHIFT: 16 rows); knobs 1–5 = edit the value under the
  cursor / column; pads in PLAY mode = chromatic note entry at cursor (track16's PLAY pad mode, pad 1 = C of
  current octave), SHIFT+pad = choose instrument; STEP keys = jump to row group; REC = edit mode on/off
  (with PLAY: live recording into rows); BAR keys = edit step (cursor advance 0–3 rows). Copy/paste/clear
  block, transpose, interpolate via SHIFT menu. All edits go through `edit/CommandBus` → undo works.
- **Instrument screen:** list 00–7F, create from sample browser / plug-in / MIDI, edit playback & envelope
  (reuse existing playback/ampenvelope widgets).
- Touch: tap a cell to move cursor; drag to select a block.

## 6. Phases & acceptance

| Phase | Deliverable | Done when |
|---|---|---|
| B0 | Fork/branch builds; desktop + unit builds green; tests pass | `ctest --preset linux-gcc` green, `scripts/unit-build.sh` produces armel binary |
| B1 | Tracker screen over the **existing** model: NOTE/VOL/locks, densities, cursor editing, undo | edit a pattern in tracker screen, step screen shows same; save/reload identical; snapshot tests |
| B2 | Instrument pool + INSTR column for Sample instruments | two different samples on one track in one pattern play correctly; golden-audio test |
| B3 | Tracker FX stage, first command set; Plugin/MIDI instruments in cells | each command has a golden-audio test; rt-lint clean; runs on unit (emu-smoke + real SP-16) |
| B4 | Longer patterns (128/256 rows), FX3, block ops polish | memory/CPU budget measured on unit |

## 6a. Phrases (requested 2026-12-06; Renoise model, tutorials.renoise.com/wiki/Phrase_Editor)

Depends on B2 (instrument pool). Phase **P** after B3.
- Model: `Instrument.phrases` (≤ 32 on the SP-16 for memory; Renoise allows 120), each a single-track mini pattern:
  `lines` (1–256), `lpb`, `shuffle`, `loop` + `loopStart/loopEnd`, `keyTracking` (None / Transpose / Offset),
  `baseNote`, rows of {note, velocity, fx1, fx2}. `Instrument.phraseMode`: Off / Program (Zxx picks the phrase) /
  Keymap (key ranges → phrase, no overlap).
- Pattern commands: `Zxx` select phrase, `Bxx` backwards/forwards, `Sxx` start from line xx.
- Engine: a real-time `PhrasePlayer` per track: a note-on for an instrument with an active phrase starts the phrase;
  it emits the phrase's notes through the track's normal note path at the phrase's LPB (own clock, tempo-synced),
  transposed by key tracking; the next note on the track (or note-off / cut) stops it. Fixed-size, no allocation.
- UI: PHRASE editor = the tracker screen in single-track mode on the selected instrument's phrase (same EDIT/FOLLOW,
  densities, block ops); "create phrase from block" (Renoise's Create Phrase from selection).
- Not planned: Renoise's Lua phrase scripting.

### 6a.1 Decisions (2026-12-06 19:30, user)
- Phrases live on **instruments** (Renoise model), not tracks. Up to 64 rows per phrase. Instrument pool kept as-is.
- Phrases come **next**, before B3 effect commands.
- First cut: per instrument up to 16 phrases; mode Off / Program (the instrument's selected phrase plays; `Zxx`
  later switches it); key tracking Transpose around a base note (default C-4) — the triggering note transposes the
  phrase, so a line follows a progression; loop on/off; own LPB. Keymap mode and Offset tracking later.
- A phrase's notes play the instrument's own sample through the triggering track (envelope, FX, mixer), pitched
  by phrase note − base + the triggering note.

## 6b. Order of work (2026-12-06)
1. B1.5: live-record micro timing (cell offset), insert row / delete row (pull up), REC lamp shows EDIT.
2. B2: instrument pool + INS column.
3. B3: effect commands (incl. Zxx/Bxx/Sxx reserved).
4. P: phrases.

## 7. Testing
Desktop build for iteration; `tests/` snapshot (screen) + golden audio (engine) per feature;
`scripts/emu-smoke.sh` under QEMU; final check on the SP-16 from USB (nothing written to the unit).

## 8. Open questions
1. ~~Upstream or fork?~~ Fork (decided). Fork-local tags: take new tags from a high range (e.g. ≥ 100 per
   struct) and append `LockSlot::Instrument` at the end, to reduce collisions when rebasing on upstream.
2. Rows > 64 (B4) raises project memory (pattern store is 1 MB at 64 rows); sparse tracker storage vs raising kStepsPerPattern.
3. ~~Plug-in routing~~ Triggering track (decided).
4. ~~Speed/LPB~~ Project default + per-pattern override (decided).
5. Rebase cadence on upstream freesp16 (active project) — proposal: rebase at each phase boundary.

## 9. Licences
freesp16 AGPL-3.0 (fork must stay AGPL). track16 GPL-3.0 — only its *idea* (densities) is used; if code is
copied, GPLv3 code may be combined with AGPLv3 (GPLv3 §13), keep notices.
