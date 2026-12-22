# MIDI instruments and chord phrases — design (0.10.0)

Status: draft for Developer's review, 2026-12-22. Two features, built in parallel on their own branches, released
together as the 0.10.0 series (SP16_TRACKER_VERSION 0.10.0, CHANGELOG [0.10.0]).

## 1. Intent

Developer wants to sequence external gear from the tracker as fully as samples and plug-ins: a pool slot that plays an
external synth / drum machine over MIDI, whose audio comes back into the SP-16 on a mixer channel so the channel's FX,
sends, master FX, mutes, waveform lane and network audio work on it. The gear must land on the beat with the samples
(the MIDI → synth → LINE IN round trip is measured and compensated). Phrases gain chords (several notes per line) —
the reason polyphony matters.

## 2. Goals / non-goals / anti-goals

Goals
- A third slot kind, **MIDI**, beside SAMPLE and PLUGIN: notes from the song (INS column, any track), pads, keyboard,
  phrases go out as MIDI to an external device.
- **Audio return**: the device's audio from LINE IN (stereo, or L / R mono — up to two mono devices) plays through
  the slot's OUTPUT TRACK.
- **Latency**: per-slot SEND EARLY (ms) so the returned audio lines up with the song; a **MEASURE** button finds it.
- **MONO / POLY** per MIDI slot.
- **Chord phrases**: a phrase has 1–4 note columns; MIDI and plug-in slots play every column.

Non-goals (this release)
- Polyphonic sample voices (a track plays one sample voice; sample slots play only column 1 of a chord phrase).
- Several note columns in song patterns (one per track, as now).
- Pattern CC / pitch-bend commands for MIDI slots; MIDI clock changes; per-slot CC knobs.
- Including external audio in RENDER AUDIO (offline render cannot capture live gear — say so in the manual).
- Removing the old per-track MIDI / AS-1 / THRU track types (CLEANUP.md "Open"); this work may make it easier later.

Anti-goals (failures even if it "works")
- Stuck notes on the external device (after STOP, OFF, slot edits, port / channel changes, project load, app quit).
- Anything that delays samples, plug-ins, pads or monitoring to make the MIDI line up.
- Existing projects or phrases changing how they load, look or sound.
- Hidden controls: everything reachable from the panel / touch, shown on POOL / footer / lamps (discoverable UI rule).

## 3. Constraints

- SP-16 audio: one stereo LINE IN; 44.1 kHz only; MIDI ports: DIN and USB (MidiHost slot 0 = DIN, 1 = USB; further
  ports exist on desktop). SP-16 CPU budget: the GUI already uses ≈ half a core; the audio thread's work per block
  must stay small (no allocation, RT-lint rules).
- Every engine change goes through the existing message / install paths (EngineBridge, InstallKind, retire).
- Fork model tags ≥ 100 rule applies to stock structs; TrackerInstrument / Phrase / PhraseRow are fork structs (append
  new tags after the last used one).
- Old files must load unchanged (codec round-trip tests).
- No other products named anywhere in the repo; no personal details (public repo).

## 4. Approaches considered

MIDI instrument
- **A (chosen)**: a pool MIDI slot on the engine's existing MIDI-out machinery (MidiStage / OutScheduler: timed
  messages, ports, hanging-note guard) and the existing line-in pass-through (sources/ThruSource) rendered on the
  slot's OUTPUT TRACK, like PoolPlugin. Sample-accurate, reuses tested code, follows the plug-in slot pattern.
- B: re-expose the per-track MIDI / THRU track types — contradicts "the pool is the only source of sounds" (§2a).
- C: send MIDI from the app thread (PortManager) — no sample-accurate timing, SEND EARLY could not be exact.

SEND EARLY
- **A (chosen)**: the song player reads ahead and emits a MIDI slot's notes earlier by that slot's SEND EARLY.
- B: delay everything else by the round trip — adds latency to pads, monitoring and the whole output.

Chord phrases
- **A (chosen)**: a per-phrase column count 1–4 (default 1); PHRASE shows only the columns in use.
- B: always 4 columns — clutters the common single-note phrase.

Developer picked these ("yes go ahead", 2026-12-22).

## 5. Decided with Developer

- MIDI slot = a pool instrument kind (LOAD › MIDI), not a track type.
- Audio return: OFF / LINE IN (stereo) / LINE IN L / LINE IN R ("either 1 stereo or 2 mono"), on the slot's OUTPUT
  TRACK mixer channel.
- MEASURE: a button sends a test note to the device, detects the audio coming back on the return, the result becomes
  SEND EARLY.
- SEND EARLY applies only to MIDI slots' notes (per note by its instrument, not per track); everything else plays on
  time.
- MONO and POLY both supported.
- Chords via phrases (several notes per phrase line) — why POLY matters.
- Both features in parallel, one release.
- Several MIDI slots may share a port + channel (a multi-patch synth, a drum machine split into kick / snare slots):
  PROGRAM can be NONE (never sent); a slot with a PROGRAM sends it (bank first) just before its note when the last
  program sent on that port / channel differs; MONO treats the port / channel as one voice whichever slot plays it.
- The return gets the slot's own instrument FX: **device audio → the MIDI slot's FX1 / FX2 (+ its LFO) → the OUTPUT
  TRACK's FX1 / FX2 → mixer / master**, like any other instrument (Developer: "set the FX chain like we do for any
  other instrument").

## 6. Part 1 — MIDI instrument

### 6.1 Model (model/Project.h TrackerInstrument + fields.def)
New `MidiInstrument midi {}` on TrackerInstrument (new tag 26), a slot is MIDI when `midi.enabled`:
- `enabled` (bool), `port` (DIN / USB / BOTH; desktop: more ports may be listed — builder's call how to store:
  a port mask is fine), `channel` 1–16, `program` −1 (none) / 0–127, `bankMsb` / `bankLsb` −1 / 0–127,
  `transpose` −48…+48 semitones, `voices` MONO / POLY (default POLY), `audioIn` OFF / STEREO / L / R (default
  STEREO), `sendEarlyMs` 0–100 (default 0).
- `outputTrack` is the existing field (shared with PLUGIN).
- `used()` / `isPlugin()` gain `isMidi()`; a slot is exactly one kind (loading a sample / plug-in into a MIDI slot
  replaces it, and vice versa).
- Name defaults to "MIDI <port> CH <n>" when empty.

### 6.2 Engine
- **Notes out**: notes whose INSTRUMENT lock names a MIDI slot do not start a sample voice; the MIDI stage sends
  them to the slot's ports / channel at the note's frame (minus SEND EARLY for song notes, §6.3), note = played note
  + transpose (clamped 0–127), velocity = the note's velocity (VEL column / pad / ENTRY VEL).
  Note Off: classic tracker rules — OFF, CUT, the next note on the same track, STOP (every held note of every MIDI
  slot), the slot being removed / changed in port or channel (its held notes end first), project load, app quit,
  transport stop by sync. A pad / keyboard release sends Note Off for what it started.
- **MONO**: one note at a time per slot (from any track / pad / phrase); a new note sends the previous Note Off first
  (Off before On at the same frame). **POLY**: each track (and each pad / phrase column) holds its own note. Both: the
  same note number already held on that channel is released before it is sent again (no double Note On).
- **Program / bank**: sent when PLAY starts, when the slot's values change, and on project load — only for slots
  the song or a pad uses (builder: "every MIDI slot with program ≥ 0" is acceptable).
- **Audio return**: per used audio input, a ThruSource-style pass-through renders on the OUTPUT TRACK continuously
  (not gated by notes — drones and tails keep playing), stereo / L / R as chosen (L or R mono = the same signal on
  both sides of the channel). Several MIDI slots naming the same audioIn + outputTrack share one return (no doubling);
  the same input on two different tracks: refused in the UI with a message (the second slot shows the clash). The
  return passes the channel's strip (fader, pan, mute, FX1 / FX2, sends) and the master; instrument FX lanes / LFO and
  the AMP ENVELOPE does not apply (live input). The slot's own FX1 / FX2 and LFO DO apply, on a **dedicated return
  lane** (§6.6), before the OUTPUT TRACK's FX. Muting the OUTPUT TRACK mutes the return. Live sampling from LINE IN keeps
  working at the same time.
- Reuse MidiStage's OutScheduler / port mask / hanging-note guard; the old per-track MIDI path (TrackType Midi / As1)
  stays untouched. The audio thread stays allocation-free.

### 6.2a Calls made in the design review (builder check; marked as the designer's calls)
- **Return on/off**: a return is live while any MIDI slot in the pool names that input (no gating by use). New MIDI
  slots default to AUDIO IN STEREO. Sampling, AudioIn sync and the master input monitor read LINE IN as before; when
  the global input monitor is on while a return is live, the MIDI page shows a warning ("INPUT MONITOR ALSO ON — you
  hear it twice"). The old THRU track type is unreachable and ignored.
- **Global MIDI OUT settings**: MIDI slots send to their chosen port directly — they ignore OUT MODE routing and the
  OUT NOTE/CC enable (those belong to the old MIDI tracks). "DIN" / "USB" = the ports MidiHost configures as DIN and
  USB (setSyncPorts), not fixed hub slots; desktop lists its ports by name.
- **Mute**: muting the track that PLAYS a MIDI slot's notes suppresses its Note Ons and sends Note Offs for its held
  notes (as samples on a muted track fall silent); muting the OUTPUT TRACK mutes the return audio.
- **Early notes vs path changes**: notes already sent early that will not play after a JUMP, a LIVE queue change, a
  song edit that removes them, or STOP get an immediate Note Off. Nothing waits out the look-ahead window.

### 6.3 SEND EARLY
- Song notes (and phrase notes started by them) of a MIDI slot are emitted SEND EARLY ms before their row time:
  TrackerPlayer / Sequencer look ahead by the largest SEND EARLY of the slots in use (≤ 100 ms) and emit those notes
  in the earlier block, at the shifted frame. Delay (fx delay column) and Sxx-style offsets add as usual.
- At PLAY (song start / JUMP / locate): notes that would have been due before the start are sent at the start (late,
  not dropped). LIVE queue swaps and loops: the look-ahead follows the player's path (loop wrap, queued pattern),
  i.e. it must use the same row path the player will play.
- Pads / keyboard / audition: sent immediately (cannot be early); they lag by the round trip — documented.
- Note Offs from OFF / CUT / next note are shifted by the same amount (the note keeps its length).

### 6.4 MEASURE
- Button on the MIDI slot's page; only while stopped (refused while playing, toast). Needs `audioIn` ≠ OFF.
- Sends a test note (the slot's port / channel, C-4 + transpose, velocity 127, 100 ms long) 5 times, ≈ 400 ms
  apart; for each, finds the first block sample on the return where the level rises a set margin above the measured
  noise floor (floor measured for ≈ 100 ms before the first ping; threshold e.g. floor + 20 dB, min −50 dBFS — the
  builder tunes it), timeout 1 s. Result = the median of the successful pings, minus nothing (it is what you hear:
  MIDI out + device + onset + input). Shown as `LATENCY 7.4 ms (5/5)`; fewer than 3 hits = `NO SOUND` / `UNSTEADY`,
  value unchanged. A good result writes SEND EARLY (rounded to 0.1 ms; one undo step).
- Detection runs in the engine (audio thread: timestamps of send and onset in frames), the app reads the result
  through an engine event / feed. The test notes do not go into the song or the mixer's record paths.

### 6.6 Instrument FX on the return
- The instrument FX bank (Engine instFx_, one lane per track, loaded at a note start) cannot hold the return: a
  sample note on the OUTPUT TRACK would swap the lane's FX. So the returns get **dedicated lanes**: up to 2 (one per
  input side; STEREO uses one), each running the FX1 / FX2 settings of the MIDI slot that owns that return, always on
  while the return is live, processed on the return's signal before it is added into the OUTPUT TRACK's strip (so the
  track's own FX1 / FX2 follow). Several slots sharing one return: the FX of the lowest-numbered of them (the MIDI page
  of the others says so).
- The slot's LFO runs on its return lane, its FX destinations = the return lane's units (as the instrument LFO does
  for a track lane). If routing the LFO is disproportionately hard, ship FX1 / FX2 first and say so.
- UI: the INSTRUMENT MENU of a MIDI slot shows real FX1 / FX2 / LFO cards (instrument FX pages, as for sample slots);
  the SP-16's on-demand FX instances are provisioned for the return lanes when the slot's FX change.
- FX tails keep running (the return is continuous); CPU on the unit measured with two returns × 2 FX.

### 6.5 UI
- **LOAD INSTRUMENT**: rail gains **MIDI** beside PLUGIN → makes the selected slot a MIDI slot with defaults (DIN,
  CH 1, OUTPUT TRACK = the selected track, AUDIO IN STEREO) and opens its page.
- **MIDI instrument page** (the INSTRUMENT page for a MIDI slot): knobs PORT · CHANNEL · PROGRAM · BANK · TRANSPOSE ·
  OUT TRK; second knob page (KNOBS rail / strip tab as other pages) AUDIO IN · VOICES · SEND EARLY; rail MEASURE ·
  PHRASE · LOAD · (others as fit); info lines PORT / CH / PROGRAM, RETURN (input → track, clash warning), LATENCY.
- **INSTRUMENT MENU** for a MIDI slot: identity card (MIDI badge), MIDI card (opens the page), PHRASES, FX1 / FX2 /
  LFO (§6.6); no PLAYBACK / SET SLICE / AMP ENV / SAMPLING.
- **Badges / lamps**: POOL row badge `MIDI`, footer `INS 05 · MIDI · name`, context bar chip; STEP lamp colour for
  MIDI slots distinct from samples (amber) and plug-ins (blue) — pick a theme colour (e.g. green).
- **Activity**: a small MIDI-out indicator on the MIDI page / footer while notes go out is nice-to-have.
- Desktop: the PORT list shows the desktop's MIDI ports.
- Manual (site/): new page "MIDI instruments" under Instruments (wiring, LOAD › MIDI, audio return, MEASURE /
  SEND EARLY, MONO / POLY, limits: pads lag, RENDER excludes external audio, one stereo LINE IN); reference + POOL /
  LOAD pages updated; screenshots via scripts/manual-shots.sh.

## 7. Part 2 — chord phrases

### 7.1 Model
- `Phrase.columns` 1–4 (new tag 6, default 1). `PhraseRow` keeps `note` / `velocity` as column 1 and gains
  `extra` notes / velocities for columns 2–4 (new tags; empty = −1). Old phrases load as 1 column, unchanged. A row
  type of `std::array<…, 4>` is equally fine if the codec keeps old files loading (builder's call; the codec test
  decides).

### 7.2 Engine
- PhrasePlayer plays every non-empty column of a line on the phrase's track: column k's note → its own On with the
  same INSTRUMENT lock, transposed by key tracking like column 1. An OFF in a column ends that column's note;
  a note in a column ends that column's previous note; the phrase stopping / the next song note on the track ends all.
- Per slot kind: MIDI POLY — every column sounds (one Note On each); MIDI MONO — the whole line's chord is sent
  and released together (a MONO slot holds one chord); PLUGIN — every column (the plug-in is polyphonic); SAMPLE —
  column 1 only (one voice per track), columns 2–4 ignored.
- The phrase table / images (InstallKind::Phrase, PhraseImage) carry the columns; fixed size, no allocation.
- TRACKER phrase audition plays chords too (same player).

### 7.3 UI (PHRASE screen)
- Columns 1–4 side by side (NOTE · VEL each); a **COLUMNS** control (knob on the phrase settings page, or SHIFT + a
  rail button — builder picks the clearest, discoverable one); reducing COLUMNS hides the extra columns, the notes stay in the model until overwritten (a re-raise shows them again).
- Cursor: SHIFT + SELECT turn / ← → move field by field across columns (as TRACKER across tracks); pads / keyboard
  write into the cursor's column; the classic-keyboard behaviour (Delete, Insert / Backspace, OFF) per column;
  insert / delete line shifts all columns.
- Sample slots: columns 2–4 shown dimmed with a hint "CHORDS PLAY ON MIDI / PLUGIN SLOTS".
- Manual: phrases page (chords, columns), screenshot.

## 8. Tests (both parts)
- Engine: MIDI slot notes out (timing, channel, transpose, velocity), MONO / POLY rules, no double Note On,
  Note Offs for every end case (STOP, OFF, CUT, next note, slot change, load), SEND EARLY shift incl. loop wrap /
  JUMP / start, program / bank on start, audio return on the output track (stereo / L / R, shared, mute), MEASURE
  instrument FX on the return lane (FX before the track's FX; shared return uses the lowest slot's FX), shared
  channel program changes (sent only when they differ; NONE never sent), mute of the playing track, Note Offs for
  early notes after JUMP / STOP, MEASURE with a loop-back fixture (MIDI out → a delayed synthetic sound into the input) incl. NO SOUND; phrase chords per
  slot kind.
- Domain / codec: old projects + old phrases load unchanged; new fields round-trip.
- App / snapshot: LOAD › MIDI, the MIDI page, POOL / footer badges, clash message, PHRASE columns and cursor.
- Full ctest (LeakSanitizer on) + linux-release + SP-16 build before the merge; on the unit with Developer's gear.

## 9. Parallel work
- Branch `feat/midi-instrument` and branch `feat/chord-phrases`, both from main, in worktrees (agents build -j1,
  main session -j2). Shared touch points: model/Project.h + fields.def (different structs; tags don't collide),
  PhrasePlayer (Part 2) vs the MIDI-out hook for phrase notes (Part 1). Integration branch `feat/0.10.0` merges both;
  the "MIDI MONO chord" rule (§7.2) is finished there if it needs both.

## 10. Left to the builder
- How MIDI-slot notes are routed inside the engine (a pool-MIDI table in MidiStage fed by the NoteRouter's events, or
  a source type in SourceBank) as long as §6.2's rules hold.
- Port storage, exact MEASURE thresholds / timings, UI colour choice, knob order details, the COLUMNS control's place.
