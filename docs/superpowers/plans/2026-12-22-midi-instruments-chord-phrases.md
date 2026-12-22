# MIDI instruments + chord phrases (0.10.0) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A MIDI pool slot (notes to external gear, its audio returned from LINE IN through its own FX onto a mixer channel, SEND EARLY + MEASURE, MONO / POLY) and phrases with 1–4 note columns (chords).

**Architecture:** Two branches in parallel from main, each in its own worktree: **Track A** `feat/midi-instrument` (tasks A1–A8), **Track B** `feat/chord-phrases` (tasks B1–B4). They meet on `feat/0.10.0` (tasks I1–I3; I2 = release prep). MIDI slot notes are ordinary INSTRUMENT-locked note events; the sample voice ignores them and a new pool MIDI sender in the MIDI stage turns them into wire messages. Returns are ThruSource pass-throughs with their own FX lanes, added into the OUTPUT TRACK before its inserts. Chords: phrase lines carry 4 columns; PhrasePlayer emits one event per column with a `voice` id.

**Tech Stack:** C++20, CMake + ninja, Catch2 tests, deck platform layer, Starlight manual (site/).

**Spec:** `docs/superpowers/specs/2026-12-22-midi-instruments-chord-phrases-design.md` (read it first; § numbers below refer to it).

## Global Constraints

- Tools: `export PATH=~/src/.fs16-tools/bin:$PATH`. Worktree agents build with `-j1`; the main session `-j2`. Never delete `build/*`.
- Tests: `ninja -C build/linux-gcc -j1 tests/tests_<suite>`, run `ASAN_OPTIONS=detect_leaks=0 build/linux-gcc/tests/tests_<suite> "[tag]"`. Worktrees build into their own `build/linux-gcc` (configure with `cmake --preset linux-gcc` once).
- Lints after every task: `python3 tools/lint/{check-deps,lint-specifics,rt-lint}.py` (rt-lint: no allocation / locks on the audio thread).
- Model: new tags appended after the last used tag of the struct (TrackerInstrument last = 25; Phrase last = 5; PhraseRow last = 2). Old files load unchanged (codec test in `tests/unit/services/test_model_codec.cpp`).
- Engine messages: trivially copyable (`static_assert` in EngineMsg.h); new ControlId / InstallKind / EngineEvent values appended last.
- UI: slots shown 01–64 decimal; everything reachable from panel / touch (no hidden SHIFT-only feature); no other products named; no personal data.
- Commits: small, on the track's branch, message ends with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never merge to main (a merge releases). After each task: a STATUS.md line (commit, what, tests).
- SP16_TRACKER_VERSION 0.10.0 + CHANGELOG-TRACKER.md [0.10.0] are set in I2 only (avoid merge conflicts).

## Review Focus

1. **Stuck notes on the external synth** — every end path (STOP, OFF, CUT, next note, mute, slot cleared / reloaded / port or channel changed, project load, app quit, early-sent note after JUMP) must leave nothing held. Test in A3 + A4 (`[poolmidi] no hanging notes` matrix).
2. **Old projects / phrases** load, look and play unchanged (1 column, no MIDI). Test in A1 + B1 codec cases; B2 single-column player golden.
3. **Same input on two tracks / two slots on one return** — refused / shared as §6.2a, §6.6; no doubled audio. Test in A5.
4. **SEND EARLY at the song edges** — notes due inside the window at PLAY start, at a loop wrap and a LIVE queue swap go out once, early, not twice / not dropped. Test in A4.
5. **MEASURE with nothing connected / a slow-attack patch** — reports NO SOUND / UNSTEADY within ~5 s, SEND EARLY unchanged, no note left held. Test in A6.

---

## Track A — `feat/midi-instrument`

### Task A1: Model + domain for the MIDI slot

**Files:**
- Modify: `src/model/Project.h` (new `MidiInstrument`, `TrackerInstrument::midi`, `isMidi()`, `used()`), `src/model/fields.def`, `src/model/Enums.h` (enums below)
- Modify: `src/domain/TrackerEdits.{h,cpp}` (fields + load), `src/domain/TrackerEngine.{h,cpp}` if labels live there
- Test: `tests/unit/services/test_model_codec.cpp`, `tests/unit/domain/test_tracker_edits.cpp`

**Interfaces — Produces:**
- `enum class MidiPortSel : std::uint8_t { Din, Usb, Both };` `enum class MidiVoices : std::uint8_t { Poly, Mono };` `enum class AudioReturn : std::uint8_t { Off, Stereo, Left, Right };`
- `struct MidiInstrument { bool enabled=false; MidiPortSel port=Din; int channel=1; int program=-1; int bankMsb=-1, bankLsb=-1; int transpose=0; MidiVoices voices=Poly; AudioReturn audioIn=Stereo; int sendEarlyTenthsMs=0; Unknown unknown{}; }` — tags 1–9 in fields.def; `TrackerInstrument::midi` tag 26.
- `bool TrackerInstrument::isMidi() const noexcept { return midi.enabled; }`; `used()` includes it.
- `InstrumentField` appended: `MidiPort, MidiChannel, MidiProgram, MidiBankMsb, MidiBankLsb, MidiTranspose, MidiVoices, MidiAudioIn, MidiSendEarly` (ranges §6.1: channel 1–16, program/bank −1…127, transpose −48…48, send early 0–1000 tenths).
- `bool trackerLoadMidiInstrument(edit::CommandBus&, int index, int outputTrack);` — slot becomes MIDI with defaults (DIN, CH 1, program NONE, STEREO, outputTrack), clears sample / plugin; one undo step "LOAD MIDI".
- `trackerInstrumentLabel` for an unnamed MIDI slot: `"MIDI DIN CH 01"` (USB / BOTH).
- Loading a sample / plug-in into a MIDI slot sets `midi.enabled = false`.

- [ ] Step 1: Failing tests: codec `[codec][midi]` round-trips a MIDI slot with every field non-default; an old bundle without tag 26 loads `midi.enabled == false`. Domain `[trk][midi]`: `trackerLoadMidiInstrument(bus, 4, 2)` → `isMidi()`, `outputTrack == 2`, `playback.sample.empty()`, `! isPlugin()`; undo restores; `trackerSetInstrumentField(…MidiChannel, 17)` clamps to 16; label `"MIDI DIN CH 01"`; assigning a sample turns `isMidi()` false.
- [ ] Step 2: Run `tests_services "[codec]"`, `tests_domain "[trk]"` → new cases FAIL.
- [ ] Step 3: Implement as above.
- [ ] Step 4: Run both suites + `tests_model` → PASS; lints ok.
- [ ] Step 5: Commit "model / domain: MIDI pool instruments".

### Task A2: Engine settings + no sample voice for MIDI slots

**Files:**
- Modify: `src/engine/voice/PoolSettings.h` (add `PoolMidi midi {}`), `src/engine/seq/SongBuilder.cpp` (`poolSettings(...)` fills it), `src/domain/TrackerEngine.cpp` (`poolSettingsOf`), `src/engine/sources/SampleInstrument.cpp` (skip), `src/engine/sources/SourceBank.{h,cpp}` (a `bool poolMidi(int instrument)` lookup)
- Test: `tests/unit/engine/test_voice_pool_sample.cpp`

**Interfaces — Produces:**
- `struct PoolMidi { bool on=false; std::uint8_t portMask=1; std::uint8_t channel=0 /*0–15*/; std::int16_t program=-1, bankMsb=-1, bankLsb=-1; std::int8_t transpose=0; bool mono=false; std::uint8_t audioIn=0 /*AudioReturn*/; std::uint16_t sendEarlyTenthsMs=0; friend bool operator==(...)=default; };` in `engine/voice/PoolSettings.h`. portMask bit 0 = the DIN port, bit 1 = the USB port (resolved to hub ports in A3).
- Engine keeps the installed PoolSettings per instrument (existing); `const voice::PoolMidi* Engine::poolMidi(int instrument) const noexcept` (null when not MIDI).

- [ ] Step 1: Failing test `[voice][poolmidi] a MIDI slot's note starts no voice`: install PoolSettings with `midi.on` for instrument 3, push an On with INSTRUMENT lock 3 → track output silent and no voice active; same note with instrument 2 (sample) sounds.
- [ ] Step 2: Run → FAIL. Step 3: implement. Step 4: `tests_engine` all PASS, `tests_app "[trk]"` PASS. Step 5: Commit.

### Task A3: Pool MIDI sender (notes, MONO / POLY, programs, mute, offs)

**Files:**
- Create: `src/engine/midi_rt/PoolMidiOut.{h,cpp}` (held-note table, rules), hook in `src/engine/midi_rt/MidiOutGen.cpp` (`MidiStage::processOut` calls `poolOut_.process(...)`), `MidiStage.h` member + `setPoolPorts(std::uint32_t din, std::uint32_t usb)` fed from `app/MidiHost.cpp` (the configured DIN / USB ports, §6.2a)
- Test: `tests/unit/engine/test_pool_midi_out.cpp` (new, tag `[poolmidi]`; add to tests/CMakeLists)

**Interfaces — Produces:**
- `class PoolMidiOut { void process(std::span<const notes::NoteEvent> events, const PoolMidiLookup&, std::uint16_t mutedTracks, std::int64_t blockStart, OutScheduler&) noexcept; void allOff(std::int64_t at, OutScheduler&) noexcept; void slotChanged(int instrument, std::int64_t at, OutScheduler&) noexcept; };`
- Held table key: (port, channel, note) → owner (track 0–15 / pad 16+, voice 0–3, instrument). Fixed capacity 128 entries, no allocation.
- Rules (§6.2, §6.2a, decided): On → for POLY first Off the same owner's (track, voice) previous note; MONO → Off every held note on that port / channel (any slot, §5 shared-channel rule); then if the same key is held on that channel send its Off; then, if the slot has `program ≥ 0` and the last program sent on that port / channel differs, send bank MSB / LSB (if ≥ 0) + program; then Note On (key = note + transpose clamped 0–127, velocity). Off / Half-release → Off of that owner's note. Choke / AllOff of a track → Offs of that track's notes. Mute bit set → On dropped and the track's held notes Off. STOP (transport stop) and project load → `allOff`. `slotChanged` (port / channel / removal) → Offs of that slot's notes at the OLD address.
- Program on PLAY start: for every MIDI slot with program ≥ 0, send it (bank first) at the first block, update the cache.

- [ ] Step 1: Failing tests (each a separate TEST_CASE with a fake OutScheduler sink recording bytes):
  `poly notes on two tracks overlap` (two Ons, no Off between); `mono slot: second note offs the first` (Off precedes On, same frame); `mono shares a channel across slots`; `same key re-sent gets an Off first`; `transpose and channel` (slot ch 10, transpose +12, note 60 → `0x99 72 vel`); `program only when it differs` (two slots ch 1 prog 5 / 9 alternate → C0 before each switch, none when repeated; program −1 never sends); `mute drops On and offs held`; `no hanging notes` matrix: for each of {STOP, OFF, CUT, next note, mute, slotChanged, project load} assert held table empty and an Off sent for every On.
- [ ] Step 2: Run `tests_engine "[poolmidi]"` → FAIL. Step 3: implement. Step 4: `tests_engine` all, `tests_midi` all PASS; rt-lint ok. Step 5: Commit.

### Task A4: SEND EARLY in the song player

**Files:**
- Modify: `src/engine/seq/TrackerPlayer.h` (collect), `src/engine/seq/Sequencer.{h,cpp}`, `src/engine/seq/SongBuilder.cpp` (mark events: `SongEvent::earlyPpq` or a per-instrument table in SongImage)
- Test: `tests/unit/engine/test_tracker_player.cpp` (`[trkplay][early]`)

**Interfaces — Produces:**
- `SongImage::earlyMs` : `std::array<std::uint16_t, 128>` tenths of ms per instrument (0 = on time), filled by buildSong from PoolMidi.
- Algorithm (the part signatures don't fix): for block [p0, p1) the player collects events whose *emit time* `t_row − early(inst)` falls in [p0, p1), scanning rows up to `p1 + maxEarly` along the same row path it will play (anchor / loop / wrap / queued next image). Events with early 0 behave exactly as today. An event whose emit time is before the play start is emitted at the start block frame 0. Offs (OFF / CUT / next-note) of a MIDI slot's notes shift by the same amount (they belong to the instrument that was held).
- `void TrackerPlayer::cancelEarly(Sink&)`: on JUMP / locate / queue swap / STOP / image replacement, early-emitted Ons whose rows will now not play get an immediate Off (keep a small ring of (track, voice, row) sent early, capacity 64).

- [ ] Step 1: Failing tests: `early note leaves 10 ms before its row` (120 bpm, lpb 4, slot early 100 tenths → On frame = row frame − 441); `samples stay on time` (same row, sample slot, unchanged frame); `start inside the window` (note at row 0 with early → at start frame 0, once); `loop wrap` (note at loop start emitted at the end of the previous pass, exactly once per pass); `queued pattern` (note at row 0 of the queued image emitted early, once); `jump cancels early note` (Off sent immediately for an early On whose row is skipped).
- [ ] Step 2: FAIL. Step 3: implement. Step 4: `tests_engine` all PASS (existing `[trkplay]` unchanged). Step 5: Commit.

### Task A5: Audio return + its FX lane

**Files:**
- Create: `src/engine/sources/ReturnLanes.{h,cpp}` (≤ 2 lanes; each = a ThruSource + an FX bank lane + LFO lane)
- Modify: `src/engine/Engine.{h,cpp}` (render returns into the OUTPUT TRACK's buffer before the track's insert chain; FX lanes: extend `instFx_` to `core::kTracks + 2` lanes or a second small FxSlotBank — choose the one with less renumbering; on-demand instance provisioning as `loadInstrumentFx`), `src/engine/bridge/EngineBridge.cpp` (returns follow installed PoolSettings)
- Test: `tests/unit/engine/test_audio_return.cpp` (new, `[return]`)

**Interfaces — Produces:**
- `struct ReturnPlan { std::int8_t input = -1 /*0 stereo,1 L,2 R*/; std::int8_t track = -1; std::int16_t owner = -1 /*lowest MIDI slot*/; };` computed on the message thread from all MIDI slots (`engine::sources::planReturns(const PoolSettings*[128]) -> std::array<ReturnPlan,2>`; clash = same input with two tracks → only the lowest slot's track, `bool clash` flag per slot for the UI).
- Signal: input (L / R / stereo; mono = same on both sides) → owner's FX1 / FX2 (+ LFO to them) → added into `BlockBuffers::track(track)` → track inserts / fader / mute / sends as usual. Continuous (not gated by notes); 2 ms fade when a return appears / disappears.

- [ ] Step 1: Failing tests: `stereo return reaches its track` (input sine → track 5 output, others silent); `left only on both sides`; `two slots share one return` (no doubling: level equals one return); `same input on two tracks: lowest slot wins + clash flag`; `return FX run before the track FX` (owner FX1 = a gain effect, track FX1 = a filter; output matches the order); `track mute silences the return`; `removing the slot fades the return out`.
- [ ] Step 2: FAIL. Step 3: implement. Step 4: `tests_engine` all PASS. Step 5: Commit.

### Task A6: MEASURE (latency probe)

**Files:**
- Create: `src/engine/midi_rt/LatencyProbe.{h,cpp}`
- Modify: `MidiStage` (owns it), `EngineMsg.h` (`ControlId::MidiMeasure` appended, value = instrument), `EngineEvent.h` (`MidiLatency { int instrument; int hits; int tenthsMs; }` appended)
- Test: `tests/unit/engine/test_latency_probe.cpp` (`[measure]`)

**Interfaces — Produces:**
- Probe: refused (event hits = −1) while playing or with audioIn Off. Noise floor over 100 ms, then 5 pings: Note On (C-4 + transpose, vel 127) at a known frame, Off after 100 ms, listen on the slot's return input for `level > max(floor + 20 dB, −50 dBFS)`, timeout 1 s, 400 ms gap. Result: median of hits in tenths of ms; `hits < 3` → result unchanged (UI: NO SOUND for 0, UNSTEADY for 1–2). Its notes go out only through the probe, never the song / held table.

- [ ] Step 1: Failing tests with a loop-back fixture (an OutScheduler sink that, on a Note On, starts a decaying burst into the engine input after N frames): `measures a 7.4 ms round trip` (N = 326 → tenthsMs 74 ± 1, hits 5); `noise floor ignored` (−60 dBFS noise input, same result); `no sound` (no burst → hits 0 within 6 s of blocks, every Note On got an Off); `refused while playing`.
- [ ] Step 2: FAIL. Step 3: implement. Step 4: PASS. Step 5: Commit.

### Task A7: App + UI

**Files:**
- Modify: `src/app/SampleHost.cpp` (send PoolMidi; `slotChanged` on port / channel edits), `src/app/MidiHost.cpp` (`setPoolPorts`; desktop: PORT lists the desktop ports by name), `src/app/views/track/Tracker.cpp` (commands `trk.insMidi` = load MIDI into the selected slot, `trk.measure`; latency result → `trackerSetInstrumentField(MidiSendEarly)` one undo step + toast), `src/gui/screens/browse/BrowseScreen.cpp` (LOAD INSTRUMENT rail **MIDI** beside PLUGIN), `src/gui/screens/tracker/InstrumentScreen.cpp` (MIDI mode: knobs PORT · CHANNEL · PROGRAM · BANK · TRANSPOSE · OUT TRK; page 2 AUDIO IN · VOICES · SEND EARLY; rail MEASURE · PHRASE · LOAD; info lines PORT / CH / PROG, RETURN (input → track, "CLASH: LINE IN ON TRACK nn", "INPUT MONITOR ALSO ON"), LATENCY `7.4 ms (5/5)` / `NO SOUND` / `UNSTEADY` / `MEASURING…`), `src/gui/screens/trackmenu/TrackMenuScreen.cpp` (MIDI identity "MIDI", MIDI card, FX1 / FX2 / LFO cards = instrument FX pages; no PLAYBACK / SLICE / AMP ENV / SAMPLING), `src/gui/popups/PoolPanel.cpp` (badge `MIDI`), `src/gui/screens/tracker/TrackerScreen.cpp` footer (`MIDI`), `src/gui/widgets/ContextBar.cpp` (`INS · MIDI`), slot lamps (`LampModel` MIDI colour: theme green, distinct from amber samples / blue plug-ins)
- Test: `tests/snapshot/test_tracker.cpp` (`[midi]` cases + goldens), `tests/unit/app/test_samples_e2e.cpp` (`[trk][midi]` e2e: load MIDI → song note → bytes at the DIN port; measure command updates SEND EARLY via a fake result event)

- [ ] Step 1: Failing snapshot / app tests: LOAD INSTRUMENT shows MIDI; MIDI page both knob pages; POOL badge; footer; INSTRUMENT MENU; clash + monitor warnings; MEASURE result lines; e2e bytes.
- [ ] Step 2: FAIL. Step 3: implement. Step 4: `tests_app`, `tests_snapshot` (1 expected fail: sampling_edit), `tests_gui`, `tests_surface` PASS; re-record only goldens this task changes. Step 5: Commit.

### Task A7b: USB-A host devices as MIDI slot ports

Developer 2026-12-22: "ideally we need to use the USB-A for midi devices too". The unit's kernel has SND_USB_AUDIO (class-compliant
USB MIDI on the USB-A host port shows up as an ALSA rawmidi card); Imx6MidiSystem::ports() already lists such cards by name as
further ports (hub slots 2+, beside the fixed DIN / USB-B slots), and MidiHost tracks them (slots_, attached).

**Files:** `src/model/TrackerInstrument.h` (MidiPortSel gains `Host = 3`, appended; MidiInstrument gains `std::string hostPort`,
next free tag; empty = none), codec test; `src/domain/TrackerEdits.{h,cpp}` (InstrumentField MidiHostPort appended; label "USB <name> CH 02"
for host ports), `src/engine/voice/PoolSettings.h` (PoolMidi gains `std::uint32_t hostMask = 0` = resolved hub slot bits; portMask
stays DIN / USB-B), SongBuilder / poolSettingsOf (copy), `src/app/SampleHost.cpp` or `MidiHost` (resolve hostPort name → hub slot
mask whenever the port list changes or the slot changes; send PoolSettings again), `PoolMidiOut` (send to din/usb per portMask plus
hostMask; a mask change = slotChanged: Offs at the OLD address while the old port is still attached, else just clear the held entries),
`LatencyProbe` (pings go to hostMask too), `InstrumentScreen` (PORT knob: DIN · USB · BOTH · then each attached host device by name;
a saved host port that is unplugged shows "NOT CONNECTED" and stays selected; info line `PORT USB HOST (name)`).

Rules: matching by the ALSA port name (exact, then case-insensitive); two devices with the same name: the first attached; a device
replugged comes back to the same slot without user action; no allocation on the audio thread (masks only).

- [ ] Steps: failing tests — codec round-trip + old data; domain field + label; engine: a host-port slot's note reaches only that
hub slot; mask change ends held notes; unplug (mask 0) sends nothing and holds nothing; app: a fake extra port attached / detached
re-resolves the mask; snapshot: PORT knob lists a host device, NOT CONNECTED. → FAIL → implement → tests_engine, tests_midi,
tests_app, tests_snapshot (1 expected), tests_services, lints → commit.

### Task A8: Manual + Track A wrap-up

**Files:** `site/src/content/docs/…` new page "MIDI instruments" under Instruments (wiring, LOAD › MIDI, audio return + its FX chain, MEASURE / SEND EARLY, MONO / POLY, shared channels + PROGRAM NONE, limits: pads lag, RENDER excludes external audio, one stereo LINE IN), `site/astro.config.mjs` sidebar, POOL / LOAD / reference pages; `tests/snapshot/test_manual.cpp` shots for the MIDI page; `docs/tracker/STATUS.md`.
- [ ] Step 1: Write the pages (rules: `site/WRITING.md`); `cd site && npm run build` passes.
- [ ] Step 2: `scripts/manual-shots.sh` → new shots present.
- [ ] Step 3: Full `ctest -j1` in the worktree's build/linux-gcc (leaks ON) PASS. Step 4: Commit + push the branch.

---

## Track B — `feat/chord-phrases`

### Task B1: Model + domain for phrase columns

**Files:** `src/model/Project.h` (`Phrase::columns` 1–4 default 1, tag 6; `PhraseRow` gains `note2, note3, note4` (int8, −1 empty, −2 OFF) tags 3–5 and `velocity2…4` tags 6–8, default 127), `src/model/fields.def`, `src/domain/TrackerEdits.{h,cpp}` (phrase edits take a column), test `tests/unit/services/test_phrase.cpp`, `tests/unit/services/test_model_codec.cpp`, `tests/unit/domain/test_tracker_edits.cpp`.

**Interfaces — Produces:**
- `std::int8_t PhraseRow::noteAt(int column) const noexcept; void PhraseRow::setNote(int column, std::int8_t)`; same for velocity (column 0 = `note` / `velocity`).
- Phrase edit functions gain `int column = 0` (existing callers unchanged); `bool trackerSetPhraseColumns(edit::CommandBus&, int instrument, int phrase, int columns)` (1–4, one undo step "COLUMNS"); line insert / delete (`trackerShiftPhraseLines`) shift all 4 columns.

- [ ] Step 1: Failing tests: old phrase file loads `columns == 1`, notes 2–4 empty; round-trip of a 3-column phrase; set note in column 2 + undo; COLUMNS clamps 1–4 and reducing keeps the hidden notes; shift lines moves every column.
- [ ] Step 2: FAIL. Step 3: implement. Step 4: `tests_services`, `tests_domain`, `tests_model` PASS. Step 5: Commit.

### Task B2: PhrasePlayer chords

**Files:** `src/engine/seq/PhrasePlayer.h` (`PhraseImage`: `static constexpr int kColumns = 4; int columns = 1; std::array<std::array<std::int8_t,kMaxLines>,kColumns> note; …velocity` — column 0 = today's arrays; update every user), `src/engine/notes/NoteEvent.h` (`std::uint8_t voice = 0;` 0–3), the phrase image builder (`SongBuilder.cpp` / app SampleHost::sendPhrase), `src/engine/sources/SampleInstrument.cpp` (ignore events with `voice > 0`), plug-in pool source (route `voice` to distinct note ids so Offs match), test `tests/unit/engine/test_phrase_player.cpp` (`[phrase][chord]`).

**Interfaces — Produces:** PhrasePlayer emits, per line, one On per non-empty column c with `voice = c`, same INSTRUMENT lock / transpose / velocity scaling; a column's OFF or new note ends only that column's note (Off with that voice); stop / next song note → Off for every voice (or the track's AllOff as today). Single-column phrases emit exactly today's events (golden comparison).

- [ ] Step 1: Failing tests: `single column unchanged` (event list equals the pre-change expectation); `three-note chord` (3 Ons, voices 0–2, same frame); `column off ends only its note`; `transpose applies to every column`; `sample instrument plays column 0 only` (voice 1 events start no voice); `plugin gets every column` (fixture synth sees 3 notes, 3 Offs).
- [ ] Step 2: FAIL. Step 3: implement. Step 4: `tests_engine` all PASS, `tests_plugin` PASS. Step 5: Commit.

### Task B3: PHRASE screen columns

**Files:** `src/gui/screens/tracker/PhraseScreen.cpp`, `PhraseView.h`, `src/app/views/track/Tracker.cpp` (phrase commands carry the column: `trk.phrase*` c bits per existing packing — add a column field, documented in the command's comment), test `tests/snapshot/test_tracker.cpp` (`[phrase][chord]`).

Decisions: COLUMNS is knob 6 on PHRASE's settings strip (visible label `COLS 1–4`, also in the info line); columns drawn side by side (NOTE · VEL each); SHIFT + SELECT turn and ← → move field by field across columns; pads / keyboard / OFF / Delete / Insert / Backspace act on the cursor's column (Insert / Backspace shift all columns); on a SAMPLE instrument columns 2–4 are dimmed with the hint "CHORDS PLAY ON MIDI / PLUGIN SLOTS"; TRACKER phrase audition plays chords (same player).
- [ ] Steps: failing snapshot cases (1 / 2 / 4 columns, cursor movement, write into column 3, dim hint) → FAIL → implement → `tests_snapshot` (1 expected), `tests_app` PASS → commit.

### Task B4: Manual + Track B wrap-up

Phrases page: chords, COLUMNS, which slot kinds play them; shot via test_manual. Full `ctest -j1` (leaks on) in the worktree; commit + push.

---

## Integration — `feat/0.10.0` (main session)

### Task I1: Merge + MIDI chords

- [ ] Branch `feat/0.10.0` from main; merge `feat/chord-phrases`, then `feat/midi-instrument`; resolve fields.def / PhrasePlayer / NoteEvent conflicts.
- [ ] Failing tests `[poolmidi][chord]`: POLY slot phrase chord → 3 Note Ons on its channel and 3 Offs; MONO slot → whole chord sent, then released together before the next line's chord (held-table owner = (track, any voice) for MONO); SEND EARLY shifts phrase notes started by an early song note.
- [ ] Implement in `PoolMidiOut` (owner key includes `voice`); PASS; commit.

### Task I2: Release prep

- [ ] SP16_TRACKER_VERSION 0.10.0 in CMakeLists.txt, CHANGELOG-TRACKER.md [0.10.0], README feature list, STATUS.md / CLAUDE.md "Next step".
- [ ] Full `ctest -j2` (leaks ON), `linux-release` build (`cmake --preset linux-release -DAPP_BUILD_TESTS=OFF && ninja -C build/linux-release`), SP-16 build `scripts/unit-build.sh sp16-toolchain:v2-gcc13 -j4`; lints.
- [ ] Commit + push `feat/0.10.0`; branch CI green.

### Task I3: On the unit (with Developer)

- [ ] Backup stick binary to `backup/sp16-tracker-0.9.0`, copy the 0.10.0 build, `ctl.sh start` (setsid), md5 check.
- [ ] Developer tries: MIDI to their gear on DIN / USB, LINE IN return + FX, MEASURE, MONO / POLY, chord phrases; measure unit CPU with two returns × 2 FX.
- [ ] Merge to main only on Developer's go-ahead (a merge releases).
