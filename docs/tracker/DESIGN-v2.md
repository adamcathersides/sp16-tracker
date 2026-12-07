# Tracker-first SP-16 — design v2 (branch `tracker-first`)

Status: draft v0.1, 2026-12-06. Supersedes DESIGN.md (option B, "tracker inside freesp16") for this branch; the
`tracker` branch keeps that version working.

## 1. Direction
The SP-16 becomes a tracker first (Renoise / M8 style) that keeps the groovebox's performance features. freesp16's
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
  a sample (Renoise).
- **Phrases kept** (instrument phrases, key-tracked; the PhrasePlayer / model / screens done on `tracker` carry over).
- **Slices as offsets**: an instrument's sample keeps its slice table; a note or command picks a slice / offset.
- **Classic tracker instruments** (user, 2026-12-07): the INS column picks the instrument per note; an empty INS repeats
  the track's last instrument (any track can play any instrument). Entering a note writes the current instrument.
- **Instrument pool, clear and quick to reach** (user, 2026-12-07; the one-sample-per-track experiment was dropped and
  is kept in `git stash`): 64 instrument slots, numbered **01–64** in decimal everywhere. **STEP 1–16** pick the
  slot of the page and **BAR 1–4** the page; the lamps show it (selected slot white, slots holding an instrument amber,
  the page's BAR key lit). The selected slot is what the pads play and what new notes get. A slot holds a **sample or
  a CLAP plugin** (MIDI later). Each track is a mixer channel with its own FX chain (Renoise). Done 2026-12-07: the
  always-visible `INS 03 · SMP · name` line; LOAD INSTRUMENT (BROWSE's list → sample, its PLUGIN rail → plug-in) for
  the selected slot; the selected STEP key again opens it (empty → LOAD INSTRUMENT, else its INSTRUMENT page; a
  plug-in's parameters from there). Later: a 4×4 overview page.
- **Plugin instrument audio** (user, 2026-12-07): one CLAP instance per plugin instrument, with an **OUTPUT TRACK**
  setting — its audio always runs through that track's strip and FX, whichever track plays its notes (default: the
  first track that plays it).
- **Groovebox kept alongside**: pads are played live (current instrument on the selected track in PATTERN; live
  record into the song with EDIT on); HOME / mixer / FX / strip / sampling stay freesp16's.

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
- Effect commands (first set as DESIGN.md §3.3) applied in the player / voice.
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
