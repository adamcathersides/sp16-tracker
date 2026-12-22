# Tracker-first SP-16 — design v2

Status: draft v0.1, 2026-12-06. Supersedes the first design (option B, "tracker inside freesp16", removed in 0.8.0 — its effect-command and phrase
sections are kept in the appendix below; the code of that version is the tag `archive/tracker`).

## 1. Direction
The SP-16 becomes a tracker first that keeps the groovebox's performance features. freesp16's
engine, effects, mixer, CLAP host, MIDI, sync, sampling, library and UI framework stay; its step-sequencer song model
(scenes × 16 patterns × 16 tracks × 64 steps, one sound per track, parameter locks) is replaced by a tracker model.

## 2. Decisions (user, 2026-12-06 23:26)
- **No stock SP-16 project support** (import and export dropped). Samples from any folder still load.
- **Keep the groovebox features**: pads play the current instrument (and per-track mute/solo modes), the touch strip,
  the analog filter, live sampling, the mixer/FX pages.
- ~~**Live arrangement from the STEP keys**~~ — superseded 2026-12-07: the STEP / BAR keys pick instruments (below);
  where live pattern queueing goes is open (M4) — see §6.
- **Size**: 16 tracks, up to 256 rows per pattern, 1 note column per track to start — the model and file format must
  allow more of each later (sizes are data, not fixed arrays; see §3).
- **Plug-in synths are instruments**: a CLAP synth shows up in the instrument list and is picked per note exactly like
  a sample.
- **Phrases kept** (instrument phrases, key-tracked; the PhrasePlayer / model / screens done on `tracker` carry over).
- **Slices as offsets**: an instrument's sample keeps its slice table; a note or command picks a slice / offset.
- **Classic tracker instruments** (user, 2026-12-07): the INS column picks the instrument per note; an empty INS repeats
  the track's last instrument (any track can play any instrument). Entering a note writes the current instrument.
- **Instrument pool, clear and quick to reach** (user, 2026-12-07; the one-sample-per-track experiment was dropped and
  is kept in `git stash`): 64 instrument slots, numbered **01–64** in decimal everywhere. **STEP 1–16** pick the
  slot of the page and **BAR 1–4** the page; the lamps show it (selected slot white, slots holding an instrument amber,
  the page's BAR key lit). The selected slot is what the pads play and what new notes get. A slot holds a **sample or
  a CLAP plugin** (MIDI later). Each track is a mixer channel with its own FX chain. Done 2026-12-07: the
  always-visible `INS 03 · SMP · name` line; LOAD INSTRUMENT (BROWSE's list → sample, its PLUGIN rail → plug-in) for
  the selected slot; the selected STEP key again opens it (empty → LOAD INSTRUMENT, else its INSTRUMENT page; a
  plug-in's parameters from there). Later: a 4×4 overview page.
- **Plugin instrument audio** (user, 2026-12-07): one CLAP instance per plugin instrument, with an **OUTPUT TRACK**
  setting — its audio always runs through that track's strip and FX, whichever track plays its notes (default: the
  first track that plays it).
- **Groovebox kept alongside**: pads are played live (current instrument on the selected track in PATTERN; live
  record into the song with EDIT on); HOME / mixer / FX / strip / sampling stay freesp16's.

## 2a. One pool (user, 2026-12-08) — supersedes the "groovebox kept alongside" points above
- **The pool is the single source of truth for sounds.** A track no longer has a sound of its own (no "INS --", no
  FROM TRACK, no per-track plug-in instrument): a track is a mixer channel — volume, pan, sends, 2 insert FX, LFO,
  mute / solo, output. Every note, pad and recording plays a pool instrument. Old projects are not migrated (user:
  "I don't care about old projects").
- **One way in, many doors**: everything that loads a sound fills the **selected slot** — STEP keys (select; again →
  LOAD INSTRUMENT / INSTRUMENT page), BROWSE from any screen, SAMPLING (a take becomes the slot's sample), the POOL panel.
- **POOL panel**: a right-hand side panel, opened from a visible on-screen tab and a rail button (no hidden SHIFT
  combo), on any screen: 01–64 with SMP / PLUG badge and name, selected slot highlighted; LOAD / REPLACE /
  DUPLICATE / CLEAR / RENAME, open the INSTRUMENT page. Same 64 slots as STEP / BAR; lamps always agree.
- **freesp16's sample manipulation and slicing are kept** (user: "very important"): a sample instrument holds
  freesp16's own `Playback` (region, loop, reverse, pitch, stretch), `AmpEnvelope` and `SliceSettings` (moved points,
  grid, zero-crossing snap, areas) instead of the parallel M2 fields; PLAYBACK, SET SLICE, AMP ENVELOPE and SAMPLING
  EDIT are retargeted from (scene, track) to the selected instrument and become the INSTRUMENT pages. Pads in KEYS mode
  on a sliced instrument play its slices (as freesp16's SLICE pads).
- **Instrument FX chains**: each instrument has up to **2 FX** (freesp16 `EffectSlot`s: built-in effects or
  CLAP FX), capped for the DSP budget. An instrument with FX (or a plug-in) is one chain per instrument: its voices →
  its FX → its **OUTPUT TRACK** strip (track FX → mixer). Instruments without FX play straight on the note's track.
  A global cap on live instrument FX instances (like freesp16's FX memory budget) refuses more with a message.
- **FX automation from the pattern**, in the cell's fx1 / fx2 columns: command picks the
  device, digit the knob (1–6), value 00–FF scaled to the knob's range:
  `1k vv` / `2k vv` = the track's FX1 / FX2 knob k; `3k vv` / `4k vv` = the playing instrument's FX1 / FX2 knob k;
  `Xx vv` / `Yy vv` = the XY FX pad. Values hold until changed (no per-row reset). Part of M5's command set.
- **XY FX pad kept** (freesp16's XY FX screen), automatable as above.
- **JAM page** (replaces HOME as the groovebox page; HOME key toggles TRACKER ↔ JAM):
  - **KIT**: 16 pads, each = an instrument + note (or slice); assign by holding a pad and pressing a STEP key (the
    current instrument at C-4 / slice 1); kit saved in the project.
  - **KEYS**: pads play the selected instrument chromatically / by slice (as TRACKER's pads).
  - A pad plays on its instrument's OUTPUT TRACK (else the selected track), so mutes / solo / touch strip / analog
    filter work for jamming; EDIT on records into the song.
  - **STEP keys on JAM queue patterns** (old §6: pattern / bar / beat quantise, BAR = bank, lamps playing / queued);
    on TRACKER they keep picking instruments. Answers the M4 open question.
- **Removed** (the old groovebox sequencer, clashing with the tracker): step sequencer and step mode, SEQUENCE,
  SCENE MANAGER, ARRANGER, MOTION lanes (replaced by pattern automation), parameter locks as an editing concept,
  per-track sound (sample / slices / envelope / plug-in / MIDI) and its screens' track targeting.
  Kept: mixer, track FX, send / master FX, LFO, XY FX, touch strip, analog filter, sampling, browse / library, CLAP
  host, MIDI / sync, render, settings.

## 2b. Tracker is home; instruments get the TRACK MENU (user, 2026-12-08, after trying P1–P3b: "it plays well")
- **freesp16's HOME goes.** The tracker is the home screen (HOME key, start-up, BACK target). No screen shows
  tracks as sound holders any more (the remaining place where samples seemed to load onto tracks).
- **JAM's STEP keys queue patterns** (P3c); hold a pad + STEP still assigns the kit.
- **Instruments get freesp16's TRACK MENU** (retargeted to the selected pool slot, as PLAYBACK / AMP ENV / SET SLICE
  already are): sound (sample / plug-in), PLAYBACK, SET SLICE, AMP ENVELOPE, **FX1, FX2, LFO**, SAMPLING and **LIVE
  SAMPLING** into the slot. ("Essentially use the original track menu for the things in the pool.")
- **Tracks get up to 2 FX each** (freesp16's FX1 / FX2 inserts, kept on the track as mixer channel FX), reached from
  the MIXER.
- Audio path: instrument voice → its envelope → its FX1 / FX2 (+ its LFO modulating its parameters) → the track →
  the track's FX1 / FX2 → mixer / send / master.

## 3. Model (tracker-native, expandable)
- `Song`: `bpm`, `lpb`, `speed`, `patterns[]`, `order[]` (sequence of pattern indices), `instruments[]`,
  `tracks[16]` (mixer strip: name, colour, volume, pan, sends, inserts, output, mute/solo).
- `Pattern`: `rows` (1–256), `tracks[]` each with `noteColumns` (1, later ≤ 4) and `fxColumns` (1–2), cells stored
  **sparsely** (only non-empty rows) so 256 rows × more columns costs nothing until used.
- `Cell`: `note` (0–119, OFF, CUT, empty), `instrument` (0–127 / none), `volume` (00–80 / none), `fx[k]` {cmd, param}.
- `Instrument`: kind **Sample** (sample ref, root note, playback region, loop, envelope, slices, phrases) | **Plugin**
  (CLAP id + state, phrases) | **MIDI** (port, channel, program, phrases).
- Sizes (tracks, rows, columns) are counts in the data; the engine's fixed limits live in one header and can grow.

## 4. Engine
- `TrackerPlayer` replaces `Sequencer` at engine step 6: reads the song position (order → pattern → row) at
  speed / LPB, emits note events per track with the cell's instrument, volume and commands; phrases via PhrasePlayer.
- Sample tracks play any instrument: the per-note buffer path (B2) generalised — instrument region, loop, envelope,
  root note, slice → offset per note.
- Plugin instruments: one CLAP instance per plugin instrument; notes from any track reach it. Audio: first cut routes
  the instance's output through one track strip (the instrument's "output track"); per-note track routing later.
- MIDI instruments: notes out on the instrument's port / channel (USB host devices included).
- Effect commands (first set: appendix A1) applied in the player / voice.
- Voices: 1 per track (classic mono channel) first; note columns later add voices per track.

## 5. UI
- PATTERN (the tracker screen, densities as now), INSTRUMENT (list + sample / plugin / MIDI page + phrases), PHRASE,
  SONG (order list / pattern matrix), MIXER / FX (freesp16's), BROWSE, SAMPLING, SETTINGS.
- EDIT (REC) / FOLLOW (SHIFT + REC), block ops, live record with micro timing — as on `tracker`.

## 6. Live arrangement (STEP keys)
- In PATTERN / SONG: STEP 1–16 = patterns 1–16 of the current bank, BAR 1–4 = banks (64 patterns). Pressing a key
  **queues** that pattern to start at the current pattern's end (quantise: pattern / bar / beat, a setting);
  the lamps show playing (lit), queued (blinking), empty (off). Hold two keys = loop that range.
- Song mode (follow the order list) vs live mode (queued patterns) — a toggle; a live take can be written into the
  order list.

## 7. Migration plan (milestones, each tested + pushed)
- **M1** Song/pattern model + save/load (new format), TrackerPlayer for sample instruments, PATTERN screen ported,
  BROWSE → instrument. Old sequencer still present behind a mode switch.
- **M2** Instrument pages (sample: region, loop, envelope, slices → offsets), phrases ported.
- **M3** Plugin and MIDI instruments.
- **M4** Live arrangement (STEP keys), song order, pads / mutes / strip wired to the tracker.
- **M5** Effect commands; then remove the old sequencer and its screens.

Re-planned 2026-12-08 (§2a), in this order, each step tested + pushed:
- **P1 one pool**: TrackerInstrument holds freesp16 `Playback` / `AmpEnvelope` / `SliceSettings` (replacing the M2
  fields); PLAYBACK / SET SLICE / AMP ENV / SAMPLING target the selected instrument; BROWSE and SAMPLING load into the
  selected slot everywhere; no "track's own sound" (empty INS before any instrument → slot 01); FROM TRACK removed.
- **P2 POOL panel** (right side, any screen).
- **P3 JAM page** (KIT / KEYS pads, then STEP-key pattern queueing = M4).
- **P4 remove the old sequencer** (UI first, then model and engine) — DONE (0.8.0 GUI / surface, 0.9.0 engine / domain / model; what stays and why: CLEANUP.md).
- **P5 instrument FX chains** (2 per instrument, OUTPUT TRACK routing, DSP cap).
- **P6 effect commands** incl. track / instrument / XY FX automation (M5).
- Then: MIDI instruments, plug-in PITCH / VOLUME, 4×4 overview.

## 2c. Developer's notes after playing it (2026-12-08 evening)
- STOP silences every track (a choke per track, short fade; FX tails ring out).
- MUTE = track mutes on TRACKER: tap = the cursor's track, MUTE held + pad n = track n. OFF = SHIFT + SELECT push on
  an empty cell (on a cell holding anything: clear it).
- SHIFT + NOTE knob: right inserts a cell at the cursor on its track (the notes below move down), left deletes one.
- Track headers show the track's name; a tap on the selected track's header opens its CHANNEL menu (name, FX1, FX2,
  mixer) — tracks are renamed there (freesp16's TRACK NAME keyboard).
- No BACK on the tracker (the top screen); slot A shows PROJECT there.
- **ARRANGER**, first version — the sequence list:
  - A list of song positions (the order list), each = a pattern: `03  PAT 05  name  64 rows`; the playing position
    marked, the cursor's position highlighted.
  - SELECT turn = position; SELECT push = edit that position's pattern on TRACKER.
  - Knobs: POSITION · PATTERN (which pattern the position plays) · ROWS (the pattern's length, 1–256) · LPB.
  - Rail: NEW (a new empty pattern after the cursor) · CLONE (a copy of the pattern, as a new pattern, after) ·
    REPEAT (the same pattern again after) · DELETE (the position; the pattern stays) · MOVE ▲ / ▼.
  - Loop a range of positions: later in this step or next.
  - Later: the pattern matrix (per-track mutes per position), pattern names.

## Appendix — from the first design (option B, 2026-12-06)

Kept for reference when DESIGN.md was removed (0.8.0). Model and storage details refer to the old step model.

### A1. Effect commands (first set)
Tick-based, ticks/row = SPEED (default 6), rows/beat = LPB (default 4).
Storage: `Project.trackerSpeed`, `Project.trackerLpb` (new tags) + `Pattern.trackerSpeed`, `Pattern.trackerLpb`
as optional overrides (absent = project value). `Fxx` changes speed/tempo while playing only (not stored).
LPB changes how many rows make a beat, i.e. the step length relative to the project BPM.
`0xy` arpeggio · `1xx`/`2xx` slide up/down · `3xx` portamento · `4xy` vibrato · `Axy` volume slide ·
`Cxx` set volume · `9xx` sample offset (→ Start) · `Exx` note delay (→ offset/ticks) · `Qxy` retrig (→ existing retrigger) ·
`Sxx` note cut · `Pxx` pan · `Fxx` tempo/speed · `Bxx` jump to pattern in chain · `Dxx` pattern break.
Commands that map onto existing engine features (offset, retrig, start, pan, volume) reuse them.

### A2. Phrases

Depends on B2 (instrument pool). Phase **P** after B3.
- Model: `Instrument.phrases` (≤ 32 on the SP-16 for memory), each a single-track mini pattern:
  `lines` (1–256), `lpb`, `shuffle`, `loop` + `loopStart/loopEnd`, `keyTracking` (None / Transpose / Offset),
  `baseNote`, rows of {note, velocity, fx1, fx2}. `Instrument.phraseMode`: Off / Program (Zxx picks the phrase) /
  Keymap (key ranges → phrase, no overlap).
- Pattern commands: `Zxx` select phrase, `Bxx` backwards/forwards, `Sxx` start from line xx.
- Engine: a real-time `PhrasePlayer` per track: a note-on for an instrument with an active phrase starts the phrase;
  it emits the phrase's notes through the track's normal note path at the phrase's LPB (own clock, tempo-synced),
  transposed by key tracking; the next note on the track (or note-off / cut) stops it. Fixed-size, no allocation.
- UI: PHRASE editor = the tracker screen in single-track mode on the selected instrument's phrase (same EDIT/FOLLOW,
  densities, block ops); "create phrase from block".
- Not planned: phrase scripting.

#### Decisions (2026-12-06 19:30, user)
- Phrases live on **instruments**, not tracks. Up to 64 rows per phrase. Instrument pool kept as-is.
- Phrases come **next**, before B3 effect commands.
- First cut: per instrument up to 16 phrases; mode Off / Program (the instrument's selected phrase plays; `Zxx`
  later switches it); key tracking Transpose around a base note (default C-4) — the triggering note transposes the
  phrase, so a line follows a progression; loop on/off; own LPB. Keymap mode and Offset tracking later.
- A phrase's notes play the instrument's own sample through the triggering track (envelope, FX, mixer), pitched
  by phrase note − base + the triggering note.
