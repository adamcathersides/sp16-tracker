# freesp16 tracker — status

## B0 — build baseline: DONE (2026-12-06 00:35)
- Work tree: ~/git/sp16-tracker, local branch `tracker` from upstream dbcbceb (no GitHub fork yet — needs approval).
- Tools: cmake 4.5.1 + ninja in venv ~/src/.fs16-tools (PATH it in). libasound2-dev installed (apt).
- Memory: session limit ~3.8 GB → build sanitizer presets with `-j2` (-j8 was OOM-killed).
- headless: build OK, ctest 1828/1828 passed (18 skipped: need 3rd-party plugins / USB / fx memory budget). Log: build-b0.log
- linux-gcc (desktop, ASan): build OK, ctest 1830/1830 passed (18 skipped). Log: build-desktop.log
- smoke-boot: app runs, 440 Hz tone rendered (439.8 Hz, -18 dBFS, 0 xruns). With default ASan it exits 1 on a
  ~92 KB leak inside the system's pipewire-jack libjack.so (dlopen'd by deck's JACK probe) — environmental, not
  freesp16 code. Run smoke with `ASAN_OPTIONS=detect_leaks=0` → exit 0. Logs: smoke.log, smoke-noleak.log
- Not yet done: unit (armel/Docker) build, emu-smoke.

## B1 — tracker screen over existing model: FIRST CUT COMMITTED (2026-12-06, local commit c9b362e5)
- New: src/domain/TrackerEdits.{h,cpp}, src/app/views/track/Tracker.cpp, src/gui/screens/tracker/{TrackerScreen.cpp,TrackerView.h};
  wiring in Screens.{h,cpp}, TrackArea.cpp, TrackShared.h, SurfaceHost.cpp (captures pads/steps/bars), CMakeLists.
- Entry: SEQUENCE screen, SHIFT + SELECT push.
- Tests: tests/unit/domain/test_tracker_edits.cpp (6 cases, 62 assertions, pass);
  tests/snapshot/test_tracker.cpp (3 cases, pass; writes artifacts/tracker-<view>.ppm). Lint: all three CI lints ok.
- Screenshots: shots/tracker-*.png (rendered by the snapshot harness with demo data).
- Full-suite regression run: build-b1.log (in progress at time of writing).
- Known gaps in B1: no audition when entering notes from pads (pads are captured); density/octave/step not saved;
  not yet tried interactively in the desktop window or on the unit; no copy/paste/block ops; no hex/dec row toggle.
- 01:22 618f86e6: TRACKER button on SEQUENCE (user couldn't reach it via SHIFT+Enter on desktop; cause not reproduced).
- 01:32 2528a789: knobs ROW · TRACK · NOTE | VEL · OCT·STEP (SHIFT: edit step) · VIEW; SHIFT+SELECT turn = track
  (user feedback: desktop arrows changed the note). SP-16 binary rebuilt 01:33: deliverables/unit-armel/freesp16.
- Toolchain image sp16-toolchain:v2-gcc13 built locally; deck checkout at ~/git/deck (8d3297f).
- 01:56 e3dda8f1: pads audition the note they enter (trk.audition → EngineBridge::postNote as a MIDI-style LiveNote,
  key 60 = no transpose); VIEW/OCTAVE/EDIT STEP persisted as settings tracker.view/.octave/.editStep.
  Tests: snapshot [tracker] 9 cases/51 assertions; app [tracker] 3 cases/43 assertions; lints ok.
  Desktop deliverable 01:56; SP-16 deliverable 01:58 (contains the new strings; glibc/ABI check ok).
  Not verified by ear: audition goes through the same engine path as MIDI-in notes but untested with audio.
- 08:0x 2e103747: EDIT (REC) / FOLLOW (SHIFT+REC, setting tracker.follow); playhead separate from cursor
  with FOLLOW off; live record at playing row (nearest row); BLOCK mark/copy/cut/paste/clear (SHIFT+BAR1-4, Ctrl+C/V,
  Delete). Tests: snapshot [tracker] 13/72, domain 7/82, app 4/67; lints ok. Frame: shots/tracker-edit.png.
  Desktop deliverable 07:48 (includes all src changes); SP-16 deliverable rebuilt after commit.
  Gaps: live record quantises to nearest row (no micro-offset yet); no "insert/backspace pull-up"; REC lamp not driven.
- 13:15 714a93b7 (B1.5): live record keeps micro timing (trk.noteAt → cell offset ±23/24); insert/delete row
  (SHIFT+STEP 15/16, trk.insertRow/deleteRow, locks move); REC lamp = EDIT (ShellPort::screenRecLamp, UiState.screenRec).
  Tests: snapshot [tracker] 14/81, domain 9/105, app 5/75, surface 32/671; lints ok. Desktop 13:11, SP-16 13:21.
- Note: the 08:2x build was suspended for ~4.5 h (machine/gateway paused) and resumed by itself at ~13:05.
- Phrases added to DESIGN.md §6a/§6b (after B2, B3). Next: B2 instrument pool (engine sample bank per track;
  LockSlot::Instrument appended; SampleInstrument picks the buffer per On event).

## B2 — instrument pool (in progress)
- 14:0x engine groundwork (this commit): `LockSlot::Instrument` (appended, last), track default param
  `tracker.instrument` (Track.trackerInstrument, tag 100, −1 = the track's own sound), engine instrument pool
  (128 buffers, `EngineBridge::installPoolSample`, `InstallKind::PoolSample`), SampleInstrument plays a step's pool
  buffer (whole sample, no slice/loop/stretch; track envelope, pitch, FX), TrackVoice::start takes a per-note buffer.
  Tests: engine 400 cases pass (+2 voice.pool tests), params 14, model 13 (Track field count 28 → 29), edit 15,
  services 141 (stock import/export unaffected); lints ok.
- Not yet: Project instrument list + loading pool samples (app/SampleHost), INSTR column in the tracker, instrument
  screen, the track default param reaching the engine (B2 uses the lock written with each note).
- 18:0x–18:25 B2 pieces: 3c87b377 model (Project.instruments), 6d3bdafc SampleHost loads instruments into the engine
  pool, b7646d67 domain (trackerSetInstrument, INSTR on notes), 19c726a7 app view/commands, 0a815ff2 screen (INS
  column, SHIFT+TRK·INS knob = current instrument, SHIFT+STEP 14 = capture the track's sample). Tests: domain 11,
  app 6, snapshot 15 tracker cases pass; lints ok. Desktop 18:23, SP-16 18:25 (glibc/ABI ok).
- Not verified: hearing a pool instrument in the running app (no automated audio test of the full path yet).

## Phrases (first playable cut, 2026-12-06 20:05)
- 84913d9e model, c2d27085 PhrasePlayer, e0f0bd73 engine wiring, cb95f593 domain/app + engine install,
  c992f281 PHRASE screen (SHIFT+STEP 13 from TRACKER). Tests: engine 409 cases (7 phrase), domain 12, app 7,
  snapshot 18 (tracker + phrase) pass; lints ok. Desktop 20:02, SP-16 20:05.
- Known gaps: pad audition in PHRASE plays the selected track's own sample, untransposed by BASE (not the instrument /
  not the phrase); no Zxx / keymap / offset tracking; no "create phrase from block"; no INSTRUMENT list page;
  phrase playback not yet heard in the running app (engine path tested, not by ear).

## tracker-first (branch `tracker-first`, design docs/tracker/DESIGN-v2.md)
- M1.1 song model: model/TrackerSong.h (TrackerSong, TrkPattern sparse sorted TrkCell, TrkTrack, order, lpb, speed;
  limits in model::trk), Project.song (tag 101); domain/TrackerSong (cellAt, setCell, ensurePattern, setPatternRows,
  undoable). Tests: domain [trk] 2 cases, codec 10 (new song round-trip), model 13 pass; lints ok.
- M1.2 engine: engine/seq/TrackerPlayer.h (SongImage of the order list end to end; rows at LPB from the start; notes with
  pitch (semitones = note − 60), INSTRUMENT lock on any track, volume → velocity, delay; OFF → AllOff, CUT → Choke;
  phrases started from instruments; loops) + seq/SongBuilder.cpp (model::TrackerSong → SongImage). Tests [trkplay] 4
  cases pass; lints ok. Not yet wired into the engine (mode switch) — next.
- M1.3 wiring: Sequencer plays the installed SongImage instead of the patterns' steps (tracker mode; null = step
  sequencer), InstallKind::Song with retire, trackerRow(); app: setting `tracker.mode` (0/1) + `tracker.pattern`,
  a frame hook sends the song to the engine when the project changed (an empty order list loops the edited pattern).
  Tests: engine [seq],[trkplay] 34 cases (new tracker-mode case), app 7 pass; lints ok. No screen for it yet (M1.4).
- M1.4 PATTERN in song mode (default on this branch: setting tracker.mode = 1): the tracker screen shows and edits the
  song pattern (`tracker.pattern`, SHIFT + VIEW knob), up to 256 rows, note / INS / VOL / delay as cell columns, OFF /
  CUT shown; the playhead from the engine (UiFeed.trackerRow); SHIFT + STEP 12 toggles song ↔ step mode; BAR keys =
  quarters of the pattern. Block ops disabled in song mode (gap). Tests: app 9, snapshot 20, domain 14 pass; lints ok.
- 690de8cc tracker is the main screen (start on it, HOME toggles tracker ↔ freesp16 HOME, BACK → HOME). Snapshot 140
  pass (2 expected). Builds 08:02 desktop / 08:03 SP-16.
- ad8ce842 pads play the current instrument: LiveNote.instrument (−1 = the track's own sound) → an INSTRUMENT lock
  on the On (NoteRouter, a ring of per-event lock sets; PLAY/TRACK/SCALE pads and MIDI-style notes; SLICE keeps its
  slice lock); trk.audition b = note | (instrument + 2) << 8 from TRACKER and PHRASE. test_surface_host's rig now runs
  in step mode (5 cases had failed since 690de8cc: the app started on the tracker). Tests: engine 415 (413 + 2
  skipped), app 150 all pass, snapshot 140 (2 expected); lints ok. Desktop 18:28, SP-16 18:29 (glibc/ABI ok).
  Gaps: PHRASE pads play the instrument's sample, not its phrase; HOME's pads (Performer) still play the track's sound.
  Not verified by ear.
- feecdcfe BLOCK ops on the song: trk.copy / cut / paste / clearBlock edit the song pattern (domain::trk::block /
  copy / clearBlock / paste: whole tracks incl. every note column, rows 0–255, clipped at the pattern's edges, one undo
  step); song mode keeps its own clipboard (TrackerPart::songClip). Tests: domain 99, app 151 all pass, snapshot 140
  (2 expected); lints ok. Desktop 18:5x.
- Per-note instruments: a song cell's INS plays that pool sample on any track (INSTRUMENT lock per note). Limits now:
  one voice per track (a new note cuts the last), the whole sample (no region / loop / slice per instrument), the
  track's envelope / pitch / FX.
- a6e2cd56 classic tracker (Developer's decision 2026-12-07, DESIGN-v2 §2): buildSong fills an empty INS with the track's
  last instrument (before the first one: the instrument the track ends the song with, as the song loops; a track that
  never names one plays its own sound; OFF / CUT do not change it). Tests: engine 416 all pass (new [trkplay] case),
  app 151, snapshot 140 (2 expected); lints ok. Desktop 19:0x.
  Gaps: the PATTERN screen shows an empty INS as blank (no dimmed inherited value); pads with no current instrument
  (INS --) audition the track's own sound, which may differ from what playback inherits.
- M2.1 instrument playback (d84bd59a engine, afbe1bce UI): TrackerInstrument start / loopStart / length / loop /
  reverse / transpose / fine / volume (tags 5–12); engine voice::PoolSettings per pool instrument
  (InstallKind::PoolSettings, copied then retired; engine::seq::poolSettings converts), SampleInstrument plays the
  region / loop / reverse, adds the pitch, scales velocity by volume; SampleHost sends changed settings.
  Fix: a pool note on a track with no sample of its own was silent (SampleInstrument::render dropped the start).
  INSTRUMENT page: knobs INSTRUMENT · PHRASE · START · END · LOOP (OFF, then loop start) · PITCH (SHIFT: cents);
  rail REVERSE replaces PHRASES (the PHRASE knob already turns phrases off); info line PLAY / LOOP / PITCH / VOLUME.
  trk.insParam a = instrument, b = domain::InstrumentField, c = value; domain::trackerSetInstrumentField (START keeps
  END; knob turns coalesce to one undo). Tests: engine 417, domain 100, app 152 all pass, snapshot 141 (2 expected),
  codec round-trip; lints ok. Frame: build/linux-gcc/artifacts/instrument-play.png. SP-16 deliverable 19:28.
  Gaps: START / END / LOOP need the sample loaded (disabled until then); no waveform view.
- c98c21c2 M2.2 instrument envelope + volume: TrackerInstrument envelope / attack / hold / release (tags 13–16);
  PoolSettings.volume / envelope / attack / hold / release; SampleInstrument::instrumentEnvelope merges them into the
  note's locks (env VELOCITY = VOLUME when < 127; ATTACK / HOLD / RELEASE when ENV is on; a note's own lock wins), so
  the amp envelope bank plays them (replaces M2.1's velocity scaling). INSTRUMENT page: rail FROM TRACK · PHRASE (new,
  else edit) · REVERSE · ENVELOPE; ENVELOPE binds a second knob strip (Shell::bindStrip): INSTRUMENT · VOLUME · ENV
  (TRACK / ON) · ATTACK · HOLD · RELEASE; info line ENV. Tests: engine 417 (slow-attack + volume checks), domain 100,
  app 152, snapshot 142 (2 expected), codec; lints ok. Frame: build/linux-gcc/artifacts/instrument-env.png.
  Gaps: ENV values are the track envelope's display indices (no ms readout yet); not heard.
- a2fb2270 M2.3 slices as offsets: TrackerInstrument.slices (tag 17; 0 = off, 2–64 equal slices of START–END);
  SampleInstrument: note semitone n (C-4 = 0) plays slice n+1 untransposed (instrument PITCH still applies), outside
  the slices = silent; the slice loops inside itself when LOOP is on. INSTRUMENT rail 4 = KNOBS (Option: SAMPLE ›
  ENVELOPE › SLICES); SLICES page knobs INSTRUMENT · SLICES; info line SLICES. Tests: engine 418, domain 100, app 152,
  snapshot 143 (2 expected), codec; lints ok. Desktop + SP-16 19:58 (glibc/ABI ok).
  Gaps: equal slices only (no moved points / transient detection / waveform); no slice-by-command (Sxx, M5).
- M2 done apart from the gaps above. Next: M3 plugin + MIDI instruments (DESIGN-v2 §4, §7).
- 2026-12-07 evening: the one-sample-per-track experiment (drop INS / INSTRUMENT / PHRASE) was dropped before it
  built; it is kept in `git stash` ("WIP one-sample-per-track …"). Developer: back to the instrument pool, made clearer and
  quicker to reach; slots hold samples or CLAP plugins; plugin audio goes through an OUTPUT TRACK (DESIGN-v2 §2).
- 5b87eda1 STEP / BAR pick the instrument: STEP 1–16 = slot of the page, BAR 1–4 = page (64 slots, setting
  tracker.slotPage); lamps (UiState.screenStep* → ShellPort::screenSlots → LampModel slotLamps): selected white,
  holding amber dim, page BAR lit. Cursor track now via TRK knob / SHIFT + SELECT. Instruments shown 01–64 decimal
  (TRACKER, INSTRUMENT, PHRASE; selection capped at 64). Tests: app, engine, domain 100, surface 33 all pass, snapshot
  144 (2 expected); lints ok. Desktop 20:50. SP-16 not rebuilt. Not tried on hardware (lamps untested on the unit).
  Gaps: SHIFT + STEP 1–11 now unused; live pattern queueing (old §6) has no keys yet.
- c104e020 TRACKER footer: `INS 03 · SMP · name` (loading / MISSING), empty → "BROWSE loads a sample or plugin here".
- 82f4fe69 loading without detours: the selected slot's STEP again opens it (empty → LOAD INSTRUMENT, else INSTRUMENT
  page); LOAD INSTRUMENT = BROWSE's list loading into the slot (browse.loadInstrument, domain::trackerLoadInstrument);
  desktop BROWSE on TRACKER loads into the slot; INSTRUMENT rail FROM TRACK → LOAD. The SP-16 has no hardware BROWSE
  key (ext.browse is the keyboard's). SP-16 deliverable 21:09 (steps 1–3).
- 5396b1ed M3a engine: InstallKind::PoolPlugin, PoolSettings.outputTrack; SourceBank routes INSTRUMENT-locked notes from
  any track to the pool plug-in, renders it on its OUTPUT TRACK; one channel per track for tracker notes.
- 0adbc975 M3b–d: model TrackerInstrument.plugin (tag 18) / outputTrack (19); domain trackerLoadPluginInstrument,
  trackerRecordInstrumentState (no undo), InstrumentField::OutputTrack; host: PluginTracks pool mode (always live,
  installs as PoolPlugin), app/PluginHost::pool() reconciled from the project (only a new plug-in id remounts),
  autosaved states recorded in the instrument; UI: LOAD INSTRUMENT rail PLUGIN → LOAD PLUGIN list (trk.insPlugin;
  OUTPUT TRACK = the selected track), plugin slots blue on STEP, footer PLUG, INSTRUMENT page for a plug-in (OUT TRK
  knob 3, SELECT push → INSTRUMENT PLUGIN = freesp16's plug-in page on the pool slot, plugin.target; presets off there).
  Tests: engine, domain, app (PluginHost pool case with the fixture synth), services 143, snapshot (2 expected), surface;
  lints ok. Desktop 23:04, SP-16 23:07 (glibc/ABI ok). Not heard / not tried on hardware.
  Gaps: instrument PITCH / VOLUME do not apply to plug-ins; no phrases on plug-ins; RENDER AUDIO leaves pool plug-ins
  out; no presets on a pool plug-in's page; an undo of another instrument edit restores an older state id (the live
  plug-in keeps going; the next autosave records it again); one OUTPUT TRACK per plug-in (by design).

- 0acf8ba5 FIX (Developer: "the pads make a sound while I input but PLAY is silent"): Tracker.cpp syncSong resent the song
  only when CommandBus::generation() changed — that counts project replacements, not edits — so the engine kept the
  start-up (empty) song. Now compared by value with the song sent last. New e2e tests in test_samples_e2e.cpp [trk]
  (the second fails on the old code). Tests: app 155, engine 419, snapshot 145 (2 expected); lints ok.
  Desktop 23:22, SP-16 23:23 (glibc/ABI ok). Lesson: generation() is not an edit counter.

## One pool re-plan (2026-12-08, DESIGN-v2 §2a / §7 P1–P6)
- Developer confirmed PLAY sounds after 0acf8ba5 (heard on desktop).
- Decisions: the pool is the only source of sounds (tracks = mixer channels, no own sound, old projects not migrated);
  POOL side panel; JAM page with KIT + KEYS pads, STEP keys queue patterns there; remove the old groovebox sequencer;
  instrument FX chains (≤ 2 per instrument, DSP cap) automatable from pattern fx columns;
  keep freesp16's sample manipulation + slicing (retargeted to instruments) and the XY FX pad.
- Next: P1 one pool.
- b995f3fb P1a/P1b: TrackerInstrument = freesp16's Playback / AmpEnvelope / SliceSettings + sliceNotes (tags 20–23;
  the M2 fields 5–17 and sample 2 retired; no migration). Engine: a pool note's track takes the instrument's whole
  sound — playback with step locks on top (stretch included), its slice table (moved / added points; SLICED notes:
  C-4 + n = slice n + 1), its amp envelope on the track's lane (curves, sync, retrigger, bypass; the track's own back
  for an own-sound note); edits reach a sounding note (SampleInstrument::poolChanged). SampleHost sends the slice table
  built for the loaded sample. Tracker mode: PLAYBACK / AMP ENVELOPE knobs (ModelParamSource → domain::instrumentParam)
  and SET SLICE + waveform (Shared::soundInstrument, slice::Target::ofInstrument) edit the SELECTED INSTRUMENT
  (tracker.currentInstrument); INSTRUMENT rail LOAD · PHRASE · PLAYBACK · AMP ENV · KNOBS. The M2 knob pages still
  work (they write the freesp16 fields). Tests: engine 422 (new: moved slice points, live edit, envelope swap),
  domain 103, app 156, services 143, snapshot 145 (2 expected); lints ok. Desktop 01:01.
  Gaps: the PLAYBACK / SET SLICE header still shows the track box, not the instrument; GRID SNAP is per track; not
  heard. SP-16 01:04.
- 213048ab P1c: BROWSE in tracker mode loads into the selected slot only (FOLDER → TRACKS = consecutive slots from
  it; LOAD TO SLICES = SLICED notes on; freesp16's load defaults: whole-file region, the file's loop point). A slot
  is always current (01 by default; no "INS --"); a song track that never names an instrument plays 01. SHIFT +
  STEP 14 / trk.instFromTrack (FROM TRACK) removed. Tests: app 157, engine 422, domain 103, services 143, snapshot
  145 (2 expected); lints ok. Desktop 01:19.
  SP-16 01:20.
- e8df6fac P1d: in tracker mode a SAMPLING take lands in the selected slot (domain::trackerAssignSample, freesp16's
  load rules, the instrument's other settings kept); DISCARD restores the slot (Take::before,
  trackerRestoreInstrument); EDIT (SAVE SELECTION / NORMALIZE / FADE) works on the instrument's sample. Tests: app 158
  (new take-into-slot case), engine 422, domain 103, services 143, snapshot 145 (2 expected); lints ok. Desktop 01:34.
  P1 DONE apart from these gaps: LIVE SAMPLING still loops on its track (its own design, with JAM); a pool take is
  not protected by the bus guard (an undo during recording could change the slot); the selected slot when the take
  FINISHES is where it lands; HOME's pads (Performer) play the track's sound (P3 JAM); step mode keeps track sounds
  until P4; PLAYBACK / SET SLICE headers show the track box. None heard yet. SP-16 01:35.
- ec55f227 (+ lint fix after it) P2 POOL panel: in tracker mode the context bar's slot C is the INSTRUMENT chip
  ("INS 03  Amen Break", PLUG badge) instead of SCENE | PATTERN; a tap opens POOL (gui/popups/PoolPanel.cpp, popup
  "pool"), docked right over any screen: 01–64 with SMP / PLUG / MISS badges, "n / 64 USED", current slot ✓; SELECT
  turn / push (or tap twice) selects + closes; LOAD (BROWSE into it), EDIT (INSTRUMENT page), DUP (next empty slot,
  domain::trackerDuplicateInstrument), CLEAR (tap twice). Tests: domain 104, snapshot 146 (2 expected), app 158,
  engine 422, services 143; lints ok. Frame: shots/pool-panel.png. Desktop 02:1x.
  Gaps: no RENAME yet; the panel shows 8 rows (scrolls); no hardware key opens it (touch / open("pool") only — the
  SP-16 screen is touch, but a key would help: ask Developer); a duplicated plug-in mounts a second instance.
  SP-16 02:09.
- 1ca4c13f P3a JAM pads: in tracker mode HOME's pads were silent (no track sounds). KIT (PLAY / TRACK pad modes):
  pad n plays TrackerSong::kit[n] (tag 6; −1 / missing = slot n) on track n; KEYS (SCALE pad mode): the selected
  instrument on the selected track. Engine ControlId::PadInstrument → NoteRouter::setPadInstrument (a pad note
  without its own instrument takes it); app GuiHost::syncPadInstruments (step mode: none). Tests: engine 423 (KIT /
  KEYS), codec kit round-trip, domain 104, app 158, snapshot 146 (2 expected); lints ok. Desktop 02:39.
  Gaps: no way to change the kit yet (P3b: JAM page, hold pad + STEP); HOME still looks like freesp16's (track tiles show
  track sounds, mostly empty in tracker mode); syncPadInstruments has no app-level test (GuiHost needs a renderer).
  (The SP-16 build at 02:41 may mix this commit with the next one's edits — superseded, see below.)
- da926788 P3a+: SLICE pad mode in tracker mode plays the selected instrument's slices on the selected track: pad n
  = slice 16 · AREA + n of its own table (SET SLICE points; AREA = its windowOffset, PadInstrument index 17). Router
  emits INSTRUMENT + SLICE locks. Tests: engine 425 (+ lock case, + sampler case on a moved point), domain 104,
  app 158, services 143, snapshot 146 (2 expected); lints ok. Desktop 02:56, SP-16 02:57 (clean tree, glibc/ABI ok).
  Untested: time-stretch (RESAMPLE / MASTER TEMPO) on pool instruments is passed to the voice but not covered.
- 2026-12-08 morning, Developer: (1) a hardware key for POOL too, (2) the JAM page as proposed (4×4 pads with their
  instruments, KIT / KEYS, hold a pad + STEP assigns).
- 379e67d0 P2+: in tracker mode the SCENE key opens / closes POOL (lamp lit while open; SHIFT + SCENE and step mode
  unchanged). ShellPort::poolKey / togglePool, UiState::poolOpen. Tests: surface 35 (+2), engine 425, domain 104,
  app 158, services 143, snapshot 146 (2 expected); lints ok. Desktop 07:52.
  SP-16 07:54.
- 361812bd P3b JAM page (layout approved by Developer): HOME in tracker mode toggles TRACKER <-> JAM; the context bar's
  TRACKS → freesp16's HOME. 4×4 tiles as the pads (pad 1 bottom-left): track colour, kit instrument, hit flash,
  MUTED; header KIT / KEYS / SLICES / MUTE from the pad mode (UiState::padMode); hold a pad + STEP = kit assign
  (trk.kitAssign → trk::setKit, one undo step); STEP alone selects the instrument; BAR = slot page; STEP / BAR lamps
  as on TRACKER. Tests: domain 105, snapshot 147 (2 expected), surface 35, app 158, engine 425, services 143; lints
  ok. Frame shots/jam.png. Desktop 08:13, SP-16 08:1x (glibc/ABI ok).
  Gaps: KEYS tiles show "+n" (semitones from the pad), not note names of the scale; no knobs on JAM yet; pattern
  queueing on STEP is P3c.
- 2026-12-08 late morning, Developer: JAM plays well; JAM's STEP keys should queue patterns; freesp16's HOME must go
  (the tracker is home); instruments get the TRACK MENU (sound, PLAYBACK, SET SLICE, AMP ENV, FX1, FX2, LFO,
  SAMPLING, LIVE SAMPLING); tracks = mixer channels with up to 2 FX ("a channel on a mixing desk"); instrument FX
  are self-contained (process only that instrument's sound, before the channel); HOME toggles TRACKER <-> JAM; one
  LFO per instrument. DESIGN-v2 §2b.
- 5c90d339 the tracker is HOME (tracker mode): Navigator::setRootAlias — HOME / open("home") / BACK chains /
  breadcrumb end on the tracker (no parent); HOME on it → JAM; the first menu button reads TRACKER. Step mode keeps
  freesp16's HOME. Tests: snapshot 147 (2 expected), engine 425, domain 105, app 158, services 143, surface 35;
  lints ok. Desktop 10:06, SP-16 10:07.
- Plan for instrument FX (step 3): each track gets 4 insert units — 2, 3 = the INSTRUMENT FX lane (first), 0, 1 =
  the channel's FX1 / FX2; a note's start loads its instrument's FX settings into its track's units 2, 3 (as the
  envelope); the track's LFO lane takes the sounding instrument's LFO (FX destinations → its units). Same
  instrument repeating keeps its tails; another instrument cuts / fades them. kInsertUnits 2 → 4 moves the slot
  numbering (send / master, scene snapshots, FX pages) — do it as its own careful commit; OnDemand instances keep
  memory down on the unit.
- e4c325b6 INSTRUMENT MENU + OFF. "instrument.menu" = freesp16's TRACK MENU panel on the selected pool slot:
  identity (slot, SMP / PLUG, name), PLAYBACK · AMP ENVELOPE (the instrument's) · FX1 · FX2 · LFO ("COMING", step 3),
  header PHRASES · BROWSE · SAMPLING/EDIT; plug-in: PLUGIN card + LOAD; no MIXER / SEQUENCE / MOTION. STEP-again and
  POOL EDIT open it. OFF (Developer: "the tracker needs a note stop"): TRACKER in EDIT — the MUTE key writes OFF (cursor or
  the playing row), the NOTE knob goes below the lowest note to OFF then CUT; trk.off; kCaptureMuteKey. Tests:
  app 159, snapshot 149 (2 expected), surface 36, engine 425, domain 105, services 143; lints ok. Frame
  shots/instrument-menu.png. Desktop 10:28, SP-16 10:29.
  Gaps: FX1 / FX2 / LFO are placeholders.
- 535fdd00 LIVE SAMPLING into the selected slot (tracker mode): the take via trackerAssignSample; LOOP AFTER REC
  plays the instrument on the recording's track (LiveSampler loop note + INSTRUMENT lock, LiveTakeReady b = slot +
  1); UNLOAD / DISCARD restore the slot. INSTRUMENT MENU header: PHRASES · LIVE SAMPLING · BROWSE · SAMPLING/EDIT.
  Tests: engine 426, app 159, snapshot 149 (2 expected), surface 36; lints ok. Desktop 10:55, SP-16 10:5x.
- Instrument FX design (refined): a SECOND FxSlotBank (instFx_, 16 tracks × 2 units; no renumbering of the main
  bank — its FxMeterFeed running mask is 64 bits); the mixer's per-track insert hook runs instFx_ then fx_; before
  the parallel track render, a track whose pending note start names another instrument loads that instrument's FX
  settings into its lane (PoolSettings gets the FxSlotSettings of its 2 FX); TrackSlot's tail checks include
  instFx_. On the SP-16 (OnDemand instances) the app pre-provisions each lane with the types its instruments can
  bring (song / kit / selected instrument); a missing type plays dry once and is requested.
- e0e54e6c instrument FX1 / FX2 (DESIGN-v2 §2b step 3): TrackerInstrument::insertFx (tag 24); engine instFx_ (a second
  FxSlotBank: one lane per track = the FX of the instrument the track plays, before the track's own FX1 / FX2);
  loaded at a note start with another instrument (same instrument keeps tails; own sound empties the lane; edits
  reach holding lanes); on demand (SP-16) the bridge builds lane instances (the first note plays dry). UI: effectValue
  instrument mode (instrumentFxScene), UiState::fxInstrument (INSTRUMENT MENU sets, TRACK MENU clears), real FX1 / FX2
  cards on the INSTRUMENT MENU. SampleHost syncs the pool once per sync (not 256×). Tests: engine 428, app 160,
  snapshot 149 (2 expected), surface 36, domain 105, services 143; lints ok. Desktop 11:4x, SP-16 after it.
  Gaps: plug-in FX on instruments refused; plug-in instruments have no lane (their FX cards say COMING); the FX meter
  panel on an instrument's FX page shows the track slot's meter; the instrument LFO (next); CPU / memory on the unit
  unmeasured (Developer).
- 2ff29d4f the instrument LFO: TrackerInstrument::lfo (tag 25); the track's LFO lane runs the playing instrument's
  (LfoStage::setLaneOverride) into a second ModMatrix applied to the instrument FX bank (FX1 / FX2 destinations = its
  own FX); lfo.* / DESTINATION from the INSTRUMENT MENU edit it. Tests: engine 429, app 162. Desktop 12:05, SP-16 12:07.
- 5f1f2a46 CHANNEL menu: MIXER (tracker mode) → SELECT push or a second tap on the channel's chip → "channel.menu" (FX1 ·
  FX2 · MIXER of the track). Tests: snapshot 150 (2 expected), app 162; lints ok. Frame shots/channel-menu.png.
  The §2b list is done apart from pattern queueing on JAM (P3c, next).
- d1109466 P3c pattern queueing (Developer: JAM's STEP keys queue patterns): STEP n on JAM = pattern n of the BAR bank, starting
  where the playing pass ends (engine TrackerPlayer::queue, InstallKind::SongNext, the bridge rotates ownership after
  the swap); the playing one's STEP again = back to the SONG; lamps playing / queued (blink) / with notes. Tests: engine
  430, app 163 (e2e queue), snapshot 150 (2 expected), surface 36, domain 105, services 143; lints ok. Desktop 12:4x.
  Gaps: quantise is always the pattern end (no bar / beat setting yet); an edit of the song while a pattern is queued
  re-sends the playing loop at once (the queue stays); no "hold two STEP keys = loop a range"; a live take of the
  loop into the order list is not there yet.
  ALL of Developer's §2b list is done. Next candidates (ask Developer): P4 remove the old step sequencer (clean-up); plug-in
  instruments' FX lanes; plug-in FX on instruments; queue quantise setting; PHRASE pads; KEYS note names.
- Developer chose P4 (remove the old step sequencer), 2026-12-08 afternoon.
- 185a5179 P4a: the tracker is the only mode (tracker.mode / trk.mode / SHIFT + STEP 12 gone; checks unconditional;
  the TRACKER's view and edits song-only). BROWSE DELETE counts instruments; a pool live take blocks OPEN / NEW.
  Step-mode tests removed; surface-host rig on JAM, popup-stack harness on the MIXER; 46 v1 goldens re-recorded
  (chrome-only differences). Tests: engine 430, domain 105, app 150, services 143, snapshot 147 (2 expected),
  surface 36; lints ok. Desktop 14:17.
  Next (P4b): remove the step-sequencer screens + their app views / tests: HOME, SEQUENCE, SCENE MANAGER, ARRANGER
  (the context bar's 4th button → JAM), MOTION, the old TRACK MENU registration, TRACK SETTING (unreachable now),
  the MIDI-track pages (NOTE / CC1 / CC2 / SET SCALE MIDI, track-type popups); the surface's step entry / SCENE &
  PATTERN key modes / their chords. Then P4c engine (Sequencer step playback, ScenePatternSwitcher, Arranger,
  ChainPlayer, MotionPlayer, step FX locks), P4d domain / model (StepEdits, SceneOps, Arrangement, patterns).
- 431cb184 fix: BACK / breadcrumb from a page opened by the INSTRUMENT MENU or CHANNEL menu return there (Navigator
  opener rule: a deep page opened from outside its parent chain takes its opener as parent). SP-16 14:24.
- 03c87827 P4b (screens): HOME, SEQUENCE, SCENE MANAGER, ARRANGER, MOTION, TRACK SETTING, MIDI-track pages and the old
  TRACK MENU unregistered + deleted; sound / FX / LFO / BROWSE / sampling pages parented to the INSTRUMENT MENU; menu
  buttons TRACKER · MIXER · XY FX · JAM · UTILITY (SHIFT + ext.mixer = JAM). Tests: engine 430, domain 105, app 150,
  services 143, snapshot 129 (1 expected: sampling_edit), surface 36; lints ok; 29 goldens re-recorded (chrome only).
  Desktop 14:53, SP-16 14:54 (glibc/ABI ok).
  Next (P4b views): remove the app views of the deleted screens (app/views/track/Sequence.cpp, Motion.cpp,
  FrameArea's registerArranger / registerSceneManager + FrameState rows) and their app tests (test_ui_router,
  test_frame_area, test_frame_engine cases); RENDER's ARRANGEMENT mode (reads the arranger view) → off; surface SCENE /
  PATTERN key modes + chords. Then P4c engine, P4d domain / model (PROJECT's EXPORT / IMPORT SCENE too).
- 2026-12-08 ~15:00, Developer: DSP load on the SP-16 "seems ok so far" with instrument FX (first look, not a stress test).
- 5be5051f P4b (views): app views of the removed screens deleted (Sequence.cpp, Motion.cpp; FrameArea's arranger /
  sceneManager views + arranger.* / scene.* / pattern.* / steps.* / track.* commands); kept edit.undo / redo and the
  scene follow-up until P4c. RENDER's ARRANGEMENT mode is disabled (no arranger view). Tests: engine 430, domain 105,
  app 142, services 143, snapshot 129 (1 expected), surface 36; lints ok. Desktop 15:34, SP-16 15:35 (glibc/ABI ok).
  Next (P4b surface): the surface's SCENE / PATTERN key modes and their chords, step entry leftovers (InputRouter,
  StepKeys, LampRules track length, SurfaceHost Destination::SceneManager). Then P4c engine, P4d domain / model.
- a14b55fc P4b (surface): STEP / BAR always go to the shell — the screen's own use (TRACKER, JAM,
  PHRASE) or, on any other screen, STEP = pool slot of the page, BAR = page (Shell::pickSlot / pickSlotPage, toast
  "INS nn"); slot lamps on every screen but PHRASE (GuiHost fills them off TRACKER / JAM). Gone: step entry, SCENE /
  PATTERN / LENGTH key modes, SHIFT + SCENE (SCENE MANAGER), SHIFT + PATTERN, PATTERN + pad; stepHeld no longer set
  (no parameter locks). Tests: engine 430, domain 105, app 142, services 143, snapshot 129 (1 expected), surface 30;
  lints ok.
- Developer, 2026-12-08 ~16:00: the rest of P4 (dead code: GUI leftovers, StepKeys, engine step playback, domain / model)
  is DEFERRED — "make a note of everything that needs to be cleaned up. We'll do that later." The list:
  docs/tracker/CLEANUP.md.

## Developer's tracker notes (2026-12-08 evening) — decisions and plan
1. STOP must silence everything (one-shot samples rang to their end: Off is ignored by a trigger-mode sample).
2. MUTE key mutes tracks (Developer chose: tap = the cursor's track, MUTE held + pad n = track n; muted columns dimmed).
   OFF moves to SHIFT + SELECT push: an empty cell gets OFF, anything else is cleared.
3. "The INS column shows the track number" — the pad path writes the selected slot (tests agree); not reproduced.
   Found instead: TRACKER kept a stale copy of the selected slot when it was picked from POOL / another screen
   (fixed: re-read each frame). Ask Developer to re-check after the build (notes entered with pads, EDIT on).
4. Insert / delete cells: SHIFT + NOTE knob right = insert at the cursor (notes below move down), left = delete.
5. Rename tracks: track names in the TRACKER column headers (instead of the leftover SMP type tag), rename from the
   CHANNEL menu (freesp16's TRACK NAME keyboard).
6. BACK on the tracker: hidden on the top screen (slot A shows PROJECT there).
7. Track FX: they exist (CHANNEL menu FX1 / FX2) but were hard to find — Developer chose: tap a track's header in
   TRACKER (again on the selected one) opens its CHANNEL menu.
8. ARRANGER, first version = the sequence list: positions → patterns, insert /
   delete / clone / move, pick a pattern per position, playhead, jump to edit, loop a range. The per-track mute
   matrix later.
Plan: commit A = 1, 2, 3 (stale slot), 4, 6; commit B = 5 + 7; commit C = 8.
Developer: "yes OFF should stop all notes" — a song OFF now releases one-shot notes too.
- a8307e29 commit A (notes 1, 2, 3 stale slot, 4, 6, OFF; and the header half of 5 + 7): STOP chokes every track;
  song OFF releases one-shots (AmpEnvelopeLanes: EvRelease from the sequencer ignores the gate); MUTE tap / held +
  pads; SHIFT + SELECT push OFF / clear; SHIFT + NOTE insert / delete; headers = track names (MUTE while muted), a
  tap on the selected header opens the CHANNEL menu (its TRACK NAME row renames — not yet tried end to end); no BACK
  on the tracker. Tests: engine 430, app 142 (new STOP + OFF e2e), domain 105, surface 30, model 13, services 143,
  snapshot 131 (1 expected: sampling_edit; 8 popup goldens re-recorded); lints ok. Desktop 16:5x.
  Waiting on Developer: re-check note 3 (INS column) on this build. Next: commit C = ARRANGER (DESIGN-v2 §2c).
- b4a50523 ARRANGER commit (C, DESIGN-v2 §2c; Developer: reach it from the context bar AND a menu button; FOLLOW follows the song):
  domain::trk::editOrder (NEW / CLONE / REPEAT / DELETE / MOVE; an empty order starts from the edited pattern),
  setOrderPattern, setLpb, freePattern, placeOf / patternRows; app view "arranger" + arr.op / arr.pattern / arr.rows /
  arr.lpb (Tracker.cpp); app::syncSongPlace (UiSync, called by GuiHost): the context bar readout = POS · PAT · ROW
  (tap → ARRANGER) and FOLLOW sets tracker.pattern to the playing pattern; ARRANGER screen
  (gui/screens/tracker/ArrangerScreen.cpp: list, rail NEW · CLONE · REPEAT · DELETE · EDIT, knobs POSITION · PATTERN
  · ROWS · LPB · MOVE; a tapped rail button leaves SELECT on the list — RailOwner::railTapKeepsBodyFocus); menu
  buttons TRACKER · ARRANGER · MIXER · XY FX · JAM · UTILITY (6 × 78 px); TRACKER shows patterns in decimal.
  Tests: engine 430, app 143 (+ arranger / follow e2e), domain 107, surface 30, model 13, services 143, snapshot 132
  (1 expected; 19 menu-bar goldens re-recorded); lints ok. Not yet on the unit / not tried by Developer.
  Gaps: loop a range of positions; pattern names; the pattern matrix (per-track mutes per position); ROWS edits all
  positions playing that pattern (it is the pattern's length).
- Later (Developer, 2026-12-08: "I'll do that investigation later"): a shell on the unit over the LINK (Ethernet) port —
  first a read-only probe app from the boot menu (uname, os-release, cpuinfo, /sys/class/net, dmesg → a file on the
  stick), then a dropbear / busybox telnetd app on a direct cable. Also asked: could a desktop tracker's ARM build run on the
  unit? (needs an armhf userland on the stick, X on the framebuffer, ALSA; the kernel age decides — see the probe.)
- a3410512 (+ 1340af15 test) Sxx play-from-slice (Developer: "use the slices like any normal sample … play from offset"): a cell's fx1 `S xx` makes the
  note start at slice xx of its instrument's slice table (SET SLICE points; works without SLICED notes, the note keeps
  its pitch). Engine: SongEvent.slice → a SLICE lock beside the INSTRUMENT lock (SongImage::finish); SongBuilder reads
  fx1 / fx2 'S'. UI: TRACKER SHIFT + VEL knob = SLICE (below 01 = none), cell FX field shows S01… (WIDE / FULL
  densities only — VIEW knob). Command trk.slice. Test: engine [trkplay] Sxx lock case (the voice side = the SLICE pad tests). Not heard.
- 43e8f857 SLICE pads on TRACKER (Developer: "SLICE on the pads just changes the pitch"): in SLICE pad mode pad n enters C-4 + Sxx
  (slice 16 · AREA + n of the current instrument) and auditions that slice (LiveNote.slice → SLICE lock).
  trk.note c bits 16–23 / trk.noteAt bits 24–30 = slice + 1; trk.audition c bits 8–15 = slice + 1. Tests: app
  tracker area (+ Sxx cases), engine, surface, snapshot (1 expected); lints ok. Desktop 19:30, SP-16 19:31 (built from 43e8f857).
- aaae417e USER MANUAL (Developer 2026-12-09: "comprehensive user documentation, maybe as a github page, with screenshots"):
  docs/index.md + docs/manual/*.md (getting started, concepts, panel, TRACKER, instruments + POOL, JAM, ARRANGER,
  mixer, commands, quick reference, limitations), GitHub-Pages ready (docs/_config.yml: just-the-docs remote theme,
  excludes docs/tracker/). Screenshots: tests/snapshot/test_manual.cpp (hidden tag [.manual], demo song) →
  scripts/manual-shots.sh → docs/manual/img/*.png (30 frames, rendered by the GUI code; waveforms empty: no audio in
  the demo). Re-run the script after UI changes. Developer: no other products' names in the docs or code.
  Fix found by it: gui::StatusRow::layout wrote a 9th index into its 8-slot array with an 8-segment breadcrumb
  (ASan stack-buffer-overflow; reachable on the unit through long page chains) + regression test in
  test_status_strip. Pages NOT enabled: GitHub Pages on this private repo would publish the site publicly — needs
  Developer's go-ahead (and the repo-public question).
- Personal-info clean-up (Developer, 2026-12-09): the user's name → "Developer" in every tracked file (notes, code
  comments, test names); home-folder paths → `~/src/...`; this repo's commits now use the GitHub noreply address
  (repo-local `git config user.email`; the global config is untouched). Older commits keep the personal email in
  their metadata (only a history rewrite would remove it). The manual (docs/index.md, docs/manual/, screenshots)
  was checked: no personal data, PNG metadata = timestamps only.
- HISTORY REWRITE + PUBLIC (Developer, 2026-12-09: "make the GH page live"; Pages needs a public repo on the free
  plan; Developer chose: rewrite, then publish). git-filter-repo over the fork's own commits only
  (dbcbceb6..tracker, dbcbceb6..tracker-first; `main` and every upstream commit keep their hashes): author /
  committer email → the noreply address, the user's name → "Developer" and "/home/adam/" → "~/" in every file version and
  message (binaries untouched). Tip trees identical except the frozen `tracker` branch's STATUS.md path. ALL FORK
  COMMIT HASHES CHANGED (the ones quoted in these notes were remapped from filter-repo's commit-map); other clones
  must re-fetch and reset. Old hashes may stay viewable on GitHub by direct SHA until GitHub's GC (or support) purges
  them. Then: repo made public, GitHub Pages enabled from tracker-first /docs.
- README rewritten for the fork (Developer, 2026-12-09): what it is, status / not-official-freesp16 note, features,
  install via the boot menu (build it yourself; no releases), build, the fork's files, branches, licence (AGPL only;
  freesp16's commercial licence does not cover the fork's changes), trademark / non-affiliation note; links the
  manual on GitHub Pages.
- No other products named anywhere in the repo (Developer, 2026-12-09): mentions of other trackers reworded in
  CLAUDE.md, docs/tracker/*, code comments and a test comment (text only). Tests: engine 431, app 143, domain 107,
  snapshot 133 (1 expected); lints ok.
- `main` merged from `tracker-first` (Developer, 2026-12-09): a fast-forward (main was upstream v0.5.0 = the fork
  point dbcbceb6); README's branch list updated. Development continues on tracker-first, merged into main.
- RELEASE PIPELINE (Developer, 2026-12-09): fork version SP16_TRACKER_VERSION 0.1.0 in CMakeLists.txt (app info
  name sp16-tracker, id io.github.adamcathersides.sp16tracker, APP_VERSION, log line); CHANGELOG-TRACKER.md (0.1.0
  Unreleased); scripts/tracker-release.sh (main, clean, dated changelog, release commit, annotated tag
  tracker-v<x.y.z>, asks, pushes main + tag, fast-forwards tracker-first); .github/workflows/release.yml (on
  tracker-v*: check tag / version / dated changelog / on main → ci.yml via workflow_call → unit build in the toolchain
  container → scripts/tracker-release-package.sh → artifact + `gh release create`); ci.yml: workflow_call, branches
  main + tracker-first (upstream's v* tags / v2/** dropped). README: install from releases, Releases section.
  Fix for CI's Clang -Werror build (first run of upstream CI on the fork): unused constants kModeTrack (JamScreen),
  kFieldReverse (InstrumentScreen), kModeKey (TrackerScreen) removed. Packaging tested locally on the 19:31 unit
  binary (refuses undated changelog / wrong version; sums verify). Not yet run on GitHub: first real run = the first
  tracker-v tag (Developer's call when to cut 0.1.0).
- CI FIXES + Developer's two bugs (2026-12-09). The first CI runs of the fork failed beyond Clang: (1) gui suite
  (never in the local routine): a Shell had no screen at all — Navigator's root "home" was deleted in P4b — so tests
  that open a popup without a screen got no input; the Shell now starts on TRACKER when "home" is missing. (2)
  LeakSanitizer (CI runs it, the local routine had detect_leaks=0): EngineBridge's destructor never freed the fork's
  song_, songNext_ and phrases_ (leak at shutdown only). Full local `ctest -j2` (1900, leaks on) passes.
  Bugs: a bypassed module's card (FX1 / FX2 / LFO / …, TrackMenuScreen) now opens its page (the stock unit refuses);
  the context bar's track box in tracker mode = the cursor's track: number, own name or "TRACK nn", track colour,
  MUTED badge — no SMPL / stretch / loop / "No sample"; a tap opens its CHANNEL menu; TRACKER headers get a strip in
  each track's colour, the cursor's track's name in its colour. New snapshot test (track box). Manual updated
  (panel, tracker, mixer, limitations; issues link), screenshots re-rendered.
  Asked by Developer: copy / paste / duplicate patterns — CLONE (ARRANGER) and BLOCK copy / paste across patterns
  exist; offered an ARRANGER COPY / PASTE pair (pattern incl. length) — waiting on the answer.
- Manual: DESKTOP chapter (docs/manual/desktop.md: build with linux-release, folders ~/.config/freesp16 and
  ~/.local/share/freesp16, the key map from deck's KeyMap.cpp — Super = the "Cmd" shortcuts on Linux, mouse,
  settings). Corrected: the SP-16 platform reads no computer keyboard (only linux / pi5 do), so the "USB keyboard"
  section and "undo needs a USB keyboard" were wrong. FOUND: the SP-16 has NO undo / redo at all (only ext.undo /
  ext.redo from a keyboard; no panel chord, no on-screen control) — ask Developer about a panel undo.
- BRANCHES (Developer, 2026-12-09: "main is my main … further dev in new branches"): main = the default branch
  (already GitHub's default; Pages already from main /docs). Local main tracked upstream/main by mistake — now
  origin/main; local `upstream-main` tracks freesp16's main; the upstream remote's push URL is disabled locally.
  `tracker-first` fast-forwarded into main and deleted (local + origin); the frozen `tracker` branch deleted, kept
  as tag `archive/tracker` (ea074b5a). CI on pushes to main + pull requests; tracker-release.sh no longer touches
  tracker-first. New work: a branch per change from main, merged back after tests.
- RELEASE ON EVERY MERGE (Developer, 2026-12-09: "I want the release to be handled by the pipeline too", chose "every
  merge to main"): release.yml runs on pushes to main (+ workflow_dispatch), one at a time (concurrency, queued);
  scripts/tracker-next-version.sh picks the version from the tags (tested with fake tags: 0.1.0 → 0.1.1 … 0.1.10 →
  0.1.11; a raised series 0.2.0 starts at 0.2.0); the build gets it by sed in the runner; gh release create tags the
  commit (nothing committed back). Notes: changelog section for the version, else commits since the previous tag
  (both tested locally with the 12-08 unit binary; sums verify). scripts/tracker-release.sh removed; ci.yml no longer
  runs on main pushes (release.yml calls it). First real run = the first merge after this: it releases 0.1.0.
- DESKTOP IN THE RELEASE (Developer, 2026-12-09: "publish the desktop app too", "use the CI build to publish"): CI's
  builds are debug / ASan / headless-test builds (none is the shipped SP-16 or desktop binary), so instead the release
  builds run in parallel with CI (release.yml jobs unit + desktop, artifacts → release job): wall time = the longest
  of them, not CI + build. Desktop: linux-release, tests off, smoke boot, x86-64 tarball with INSTALL.txt (runs on
  Ubuntu 24.04+ with ALSA / X11 / EGL). tracker-release-package.sh packages it when deliverables/linux-release is there.
  Found by the first local linux-release build: ArrangerScreen's 64-byte text buffer is too small for the JAM
  live-loop line (63 characters + a 3-digit pattern; GCC -O3 -Werror=format-truncation fails the build; CI builds
  only Debug so it never saw it) → 96. Desktop release built + smoke-booted locally (439.6 Hz, -18 dBFS); packaging
  of both builds tested (sums verify).
- CI NOT TWICE (Developer, 2026-12-09: "if the CI step completely passes, why build everything again?"): release.yml's
  check job asks the API for a successful ci.yml run on the same commit (head_sha); found → its ci job is skipped and
  the release job accepts a skipped CI. Merging a green branch with --ff-only keeps the commit, so a release then
  takes only the build time; merge commits / squashes / direct pushes still run CI first.
  Developer (v0.1.1: "this isn't publishing the desktop binary" — it was only inside the tarball): the desktop app is
  also a loose asset now, `sp16-tracker-linux-x86_64` (the SP-16 one keeps the name `sp16-tracker`: the file name
  names its data folder on the stick).
- NO REPEATED CI (Developer, 2026-12-11: "a lot of repeated builds"): 0.1.2 ran CI three times on the same code
  (branch push, its PR, and the release, because the merge button's merge commit has a new hash). Now ci.yml skips
  its jobs on a PR from this repo's own branch (the push ran them), and release.yml's check compares the source TREE
  with every successful non-PR ci.yml run (a merge-button merge of an up-to-date branch = the branch tip's tree →
  CI skipped; only the two release builds run). Checked against f67d9fd9 / 2001dc01 (same tree).
- Developer's notes, 2026-12-11 (branch `feat/live-mode-pattern-look`):
  (1) BUG "with JAM on I can never return to the arrangement": the only way back was the looping pattern's STEP
  again on JAM, and `tracker.livePattern` (a saved setting) kept the live loop across STOP and restarts. Now an
  explicit mode, ARRANGEMENT ↔ LIVE: LIVE page header chip (tap) / SELECT push (to LIVE = the pattern the arrangement
  plays now, ArrangerView::songPattern; back = trk.queue −1 at the loop's end), ARRANGER rail MODE (LIVE loops the
  cursor's pattern); start-up always resets to ARRANGEMENT (TrackerPart::syncSong's first send). JAM renamed LIVE
  (title, menu button, strip, manual docs/manual/live.md + img/live-*.png; screen id `track.jam` and JamScreen.cpp
  kept). LIVE numbers patterns 00–255 like ARRANGER / TRACKER (it showed n + 1 before).
  (2) ARRANGER pattern NAME (rail, the shell's Dialog keyboard, ArrangerView::setName → domain::trk::setPatternName,
  ≤ 16 UTF-8 characters) and COLOUR (knob 6, −1 / 0–15 = theme::trackColour, TrkPattern::colour tag 4,
  setPatternColour coalesces knob turns; arr.colour); shown on the list, the info panel and TRACKER's footer
  (`PAT 03  Chorus` in its colour). Rail now NEW · CLONE · REPEAT · DELETE · NAME · MODE (EDIT dropped: SELECT push /
  tap edits).
  (3) TRACKER: SELECT push = OFF / clear (was SHIFT + push), SHIFT + SELECT push = NOTE ↔ VEL. PHRASE keeps SHIFT +
  push = clear line (not asked).
  CHANGELOG-TRACKER.md [0.1.4] written for the release notes (0.1.3 = the CI change, merged first).
- 0.1.5 fixes (Developer, 2026-12-11: "check the linux build from the GH release"; "make the flaky MIDI test more
  tolerant"). (1) The v0.1.4 desktop download drew NO TEXT: "renderer: no atlas resources/atlas/atlas-inter-4.1-1.bin"
  — only the sp16 build embedded its atlas; the release ships the desktop app as one file. The linux platform now
  embeds 0.625 + 1.0 (src/gui/CMakeLists.txt, EmbeddedAtlas.cpp); release.yml's desktop job fails when the atlas bytes
  are not in the binary (it fails on v0.1.4's). Verified: linux-release build copied out of the repo, windowed, empty
  HOME → "atlas 1.000", text renders. (2) The flaky CI test was a real race, not slowness: PortManager's writer
  thread drained its merge queues at start-up, discarding input merged right after attach(); the drain moved into
  attach(). Stress (4 busy CPUs): before 13 / 300 failures, after 0 / 200. Lesson: check a "fix" build actually
  compiled before trusting a stress loop (one loop ran the old binary after a -Werror unused-variable failure).
- NETWORK investigation (Developer, 2026-12-11; probe 0.1.1: the report goes to <stick>/sp16-probe-report/ — 0.1.0 failed on the unit, its folder name was the program file's; bootmenu.log already shows eth0:16 = 169.254.16.16, BusyBox 1.20.2, branch `feat/network-investigation`: "get the network interface up …
  a static IP or an IP from DHCP"). Found: nothing in freesp16 / deck configures an interface (deck only lists them;
  PRO DJ LINK binds to whatever address exists). But the boot menu's launcher.sh (freesp16/bootmenu image/) already
  runs `ifconfig eth0 up` + an alias eth0:16 = 169.254.16.16/16 on every start (unless `ssh=0` in bootmenu.conf),
  and `ssh_dhcp=1` runs `udhcpc` (if the unit has it) for a lease on eth0:17; its dev images add a Dropbear SSH
  server there (needs the unit's AES key to build the image). Apps run as root. The USB-B port (the square
  "printer" socket at the back) is a gadget port: g_midi2 / g_mass_storage2 via /root/pdj/usb_gadget.sh — a
  g_serial / g_ether module, if the kernel has one, would give a USB console.
  New: tools/sp16-probe (probe.c + build.sh + README): a read-only boot-menu app writing <stick>/sp16-probe/
  report.txt (system, network, USB gadget, modules, tools / busybox applets, processes), dmesg.txt, config.gz.
  Tested: desktop build and the armel build under qemu (glibc 2.13 / softfp check ok). Not yet run on the unit.
  The report holds unit details (MAC, serials): never commit it.
  PROBE RESULTS (unit, 2026-12-11, probe 0.1.1; the report itself stays off the repo): kernel 3.0.101 (i.MX6, 2019),
  BusyBox 1.20.2, apps run as root (uid 0). eth0 = the fec driver, 100 Mb/s full duplex with a cable in; it had a DHCP
  lease from the router (192.168.1.x/24, default route, /etc/resolv.conf filled), most likely taken by the stock
  software at power-on — no DHCP client was running while the probe ran, so nothing renews the lease — plus the boot
  menu's eth0:16 = 169.254.16.16/16. On the unit: busybox ifconfig / route / udhcpc / telnetd / inetd / nc / wget /
  ntpd, /sbin/ip, ethtool, strace, /usr/sbin/dropbear (dropbearmulti), /root/pdj/gdbserver; getty on the serial
  console ttymxc0 (inside the case). USB-B: only Pioneer's own gadget2 modules (g_midi2, g_mass_storage2, g_audio2);
  the kernel has no serial / Ethernet / FunctionFS / configfs gadget (CONFIG_USB_G_SERIAL, CONFIG_USB_ETH not set,
  no /sys/class/udc) — a USB console would need kernel modules built for this kernel: dropped. Access route instead:
  the unit's own dropbear, started by a small boot-menu app with a public key from the stick (no AES key needed).
- NETWORK in the app (Developer, 2026-12-11: "the tracker to have a dhcp client running and ssh [server] for debug
  access … enabled in the settings"): app/NetworkHost (unit only: Bootstrap starts it when platform.id() == "sp16";
  conf `network=0` turns it off) follows UTILITY › SYSTEM › NETWORK — net.mode DHCP (default) / STATIC / OFF, net.ssh
  OFF (default) / ON, text prefs net.address / net.netmask / net.gateway / net.dns (STATIC rows, keyboard Dialog with
  an IPv4 check; shown only while STATIC); STATUS / SSH info rows (UtilityView::network, netStatus, sshStatus,
  setNetText; SystemArea::fillNetwork). It writes one script to <temp>/net/net.sh: udhcpc's event script (ifconfig /
  route / resolv.conf; eth0:16 kept), `static`, and `ssh` (authorized_keys from <data>/ssh — on the stick
  sp16-tracker-data/sp16-tracker/ssh/ — copied CR-free to /root/.ssh in RAM, RSA host key made once and kept there,
  exec the unit's dropbearmulti dropbear -F -E -s -g -p 22). Children: udhcpc -f (restarted 5 s after it exits),
  dropbear (retried every 30 s after a failure; NO KEY until the file exists); stale ones of a crashed run are
  stopped via their pid files. Manual: docs/manual/network.md (old dropbear: ssh-rsa options for OpenSSH).
  Tests: tests/unit/app/test_network_host.cpp (stand-in udhcpc / ifconfig / route / dropbearmulti through PATH and
  NetworkPaths, iface lo: DHCP, STATIC, OFF, SSH), snapshot test_utility row lists. Not yet on the unit: the unit's
  dropbear version (RSA / ed25519 keys, -s -g options) is unknown until it runs there.
- WEB DISPLAY design note (Developer, 2026-12-11: "host the app over the ethernet so the user can load a webpage and the
  gui is visible and usable"): docs/tracker/WEB-DISPLAY.md — stream the DrawList (Fill / Stroke / Text / Image) over a
  WebSocket to a Canvas2D client with the same glyph atlas; input back as touch / keys / an on-page panel; first step
  a read-only mirror. Its own branch later.
- SSH on the unit (2026-12-11): the server runs (dropbear 0.52; DHCP gave <unit address>). Fixed on the way:
  9b73fafc the unit's dropbearmulti only picks its program by argv[0] (`dropbearmulti dropbear` printed its list:
  "FAILED: 'scp' - secure copy") → symlinks in /root/.ssh/bin; a6a2b9d3 "/root must be owned by user or root, and not
  writable by others" (ssh.log on the stick) → chmod go-w on root's home. Clients need KexAlgorithms
  +diffie-hellman-group1-sha1, HostKeyAlgorithms +ssh-rsa, PubkeyAcceptedAlgorithms ssh-rsa (manual network.md).
  VERIFIED on the unit (a6a2b9d3): ssh root@<unit address> logs in (key only); our udhcpc holds the lease ("Lease of
  <unit address> obtained, lease time 86400", status bound), default route + resolv.conf from net.sh, the boot menu's
  169.254.16.16 kept. Not yet tried on the unit: STATIC, OFF, a lease renewal, the web display.
- WEB DISPLAY first step (now on `feat/network-web`; Developer 2026-12-11:
  "start building the web-display"): app/web/WebServer (HTTP + WebSocket, own thread, poll loop, newest frame wins,
  maxFps cap, a connecting browser asks GuiHost for a frame), WebProtocol (SHA-1 / base64 / accept key, frame
  headers, masked client frames, DrawList → binary frame message), WebPage (one embedded HTML / JS canvas page:
  Fill / Stroke / Text with the browser's font; Image = grey box). Start: app option web_port=<port> (web_fps=15).
  The socket calls carry lint-ok (deck's os layer has UDP only; TCP belongs there). Tests: test_web_display.cpp (RFC
  6455 examples, encoding, loopback end to end); app 2998, gui, snapshot (1 expected) pass. Checked: desktop app +
  headless Chrome shows the live TRACKER screen. Next: the glyph atlas in the browser (exact text), input (touch /
  keys / on-page panel), a WEB DISPLAY row in UTILITY › SYSTEM › NETWORK, then CPU on the unit.
- BINARY NAME (Developer, 2026-12-11: "make sure the binary is called sp16-tracker"): the CMake target is
  `sp16-tracker` (was freesp16), so builds are build/<preset>/src/app/sp16-tracker and deliverables/<preset>/
  sp16-tracker (no renaming for the stick); CI / release.yml / scripts / README / manual follow. Kept: the app identity
  "freesp16" (the desktop's data folders ~/.config/freesp16, ~/.local/share/freesp16), the AppImage's internal layout,
  upstream's release-package.sh names. Checked: desktop build + smoke boot (439.9 Hz), tests_plugin 2819, unit build.
- DECK IN THIS REPO (Developer, 2026-12-11: "freesp16 is archived. Lets just fix it in ours", chose "inside this
  repo"): git subtree of freesp16/deck 8d3297f at deck/ (history kept); cmake/Deck.cmake always uses it
  (FETCHCONTENT_SOURCE_DIR_DECK forced), presets' toolchain file ${sourceDir}/deck/…, scripts' DECK_DIR default
  $root/deck, CI / release.yml no longer fetch freesp16/deck.
- HEADPHONES lost after an xrun (Developer: "the headphone output is not working, the main outs seem fine"): on the
  unit only hw:ak4458 (MAIN) was open; the run's log: "1 xruns". deck's CodecGroup::reopen() (every stream closed and
  opened again after a MAIN xrun) reopened only the secondary streams still open, so one failed reopen dropped PHONES
  (+ LINE IN, the filter loop) until a restart; the converter itself was fine (aplay of silence over SSH worked). Fix
  in deck/: want*_ flags from open(), each secondary stream tried 3 × (5 ms apart), one still missing → up to 5 later
  full restarts 2 s apart (run()), AudioStats::auxLost counted and in the "stopped after" line. Not yet on the unit.
  Unknown: what caused the xrun (SSH key making / sessions / the web display streaming?) — log_file=1 to see it live.
- 0.1.6 RELEASED (PR #6, merge 40bd0a1b; branch CI green, release CI skipped as the tree was tested): everything above.
  Old branches deleted (feat/network-investigation, feat/web-display, chore/binary-name, feat/network-web; their
  changes checked line by line in main first). 0.1.7 (branch docs/web-display): the manual's web display section +
  screenshot (docs/manual/img/web-display.png, from headless Chrome on the desktop app), README, Limitations.
- WEB DISPLAY settings (Developer, 2026-12-11: "set a max frame rate for the web gui in the options? up to 30fps"):
  UTILITY › SYSTEM › NETWORK rows WEB DISPLAY (web.display OFF / ON), FRAME RATE (web.fps 5–30, default 15) and a WEB
  info row (address + watchers, or FAILED: reason) on every platform; Bootstrap starts / stops the server from them
  twice a second (web_port in the settings still forces it on and picks the port, web_fps overrides);
  WebServer::setMaxFps (live, clamped 1–60); AppContext::webDisplay feeds UtilityView::webStatus. Tests: app 3006,
  snapshot (1 expected; row lists), gui; desktop run with the setting alone served the page.
- 0.1.7 RELEASED (PR #7, merge c61c5b0b, 2026-12-12): the WEB DISPLAY / FRAME RATE rows + the manual's web display
  section. SP-16 build of it put on Developer's stick (old binary in the stick's backup/).
- 0.1.8 (branches fix/pattern-toast → feat/pattern-colour-picker, fast-forwarded into main; Developer 2026-12-12):
  (1) FIX: TRACKER's SHIFT + VIEW toast named the pattern after the one selected ("PATTERN 02" while the knob showed
  01): the handler re-read view().songPattern after trk.pattern had already changed it and added the turn again.
  Computed once now. Regression test (fails on the old code); the snapshot fixture gained `onCommand` so a test can
  update its view as the app does. (2) PATTERN COLOUR picker (Developer: "select a colour from a colour picker … keep a
  history of previously picked colours"): gui/screens/tracker/PatternColourScreen.cpp (screen track.patternColour,
  parent ARRANGER): HUE × SAT field + BRIGHT bar (touch / drag), knobs HUE · SAT · BRIGHT, NEW / WAS + #RRGGBB, RECENT
  row (8, newest first; SELECT turn / tap), rail OK (also SELECT push) · NONE · CANCEL. Opened by the COLOUR button
  in ARRANGER's info panel (UiState::colourPattern / colourStart). TrkPattern::colour is now 0xRRGGBB (−1 none,
  model::trk::kColourMax) under tag 5; tag 4 (the 0–15 index of 0.1.4–0.1.7) retired: old patterns load with no
  colour, the rest intact (codec test). arr.colour c = 1 (from the picker) → app TrackerPart::rememberColour → list
  preference arranger.recentColours ("RRGGBB" lines) → ArrangerView::recent. Knob 6 still steps NONE + the 16 track
  colours (as RGB; "OWN" for a picked one). Names drawn in text colour, the swatch carries the colour (dark picks stay
  readable). (3) LIVE STEP lamps: a pattern with notes lights dim in its colour (TrackerView::patternColour →
  UiState::screenStepColours → ShellPort::ScreenSlots::colours → LampModel, surface::ledFromRgb = the hue at full
  saturation / level, greys white); playing / queued stay white (Developer chose "colour only for idle"). (4) ARRANGER
  list: the pattern as "03", not "PAT 03" (Developer: "looks messy"); names moved left (kNameX). Manual: arranger.md
  (colour picker section + img/pattern-colour.png), live.md lamps, reference.md. CHANGELOG [0.1.8].
  Tests: full ctest (see the commit), lints ok. Not yet tried on the unit by Developer (a pre-merge SP-16 build of
  the picker is on the stick).
- 0.1.8 release run FAILED (2026-12-12, PR #8 merge bc451207): the desktop job's GCC -O3 -Werror=null-dereference on
  vector::insert(begin()) in TrackerPart::rememberColour (CI builds Debug only). fix/release-build (PR #9): the
  recent colours built front to back; reproduced + verified with a local linux-release build of main + the fix.
  CLAUDE.md: build linux-release before merging to main.
- 0.2.0 (branch feat/next-release, cut from the 0.1.8 branch; SP16_TRACKER_VERSION 0.2.0; Developer 2026-12-12's five
  requests; CHANGELOG [0.2.0]):
  (5) 9c2e9e30 TRACKER knob page 2: a tap on the strip's tab (StripOwner::stripTabTap; TRACKER 1/2 ↔ PATTERN 2/2) =
  PATTERN · ROWS · LPB · COLOUR (arr.rows / arr.lpb / arr.colour, trk.pattern); TrackerView.lpb.
  (2) 3d7a712e ENTRY VEL: AmpEnvelope::entryVelocity (fork tag 100), param env.entryVelocity on AMP ENVELOPE knob 6
  (PADS = 0); TRACKER / PHRASE pads write + audition it (TrackerView InstrumentPlay.entryVelocity). LIVE pads (engine
  path) still use the pad's velocity.
  (3)+(4) 991cc5be VEL / VOL / Wxx: TrkCell volume → velocity (tag 6 kept), level = VOL 0–128 (tag 10); SongEvent
  level / send (note −1 = controls only); TrackerPlayer holds level_ / send_ per track (reset at start / stop);
  Sequencer::songLevel / songSend; Engine::applySongControls → LevelInsert per track (first in the insert chain,
  before the instrument lane; 1-block ramp) and ModSource::Song (new, below Ribbon) Override on SendAmount; Wxx 00–FF
  → 0–127. TRACKER fields NOTE · VEL · VOL · FX (SHIFT + SELECT push cycles, tap picks; knob 3 = FX CMD on FX, knob 4
  = VEL / VOL / FX VALUE; SELECT push clears the VOL / FX field); trk.level, trk.fx (fx1). One FX column shown.
  (1) c6eeb8e0 web input: WebProtocol input lines (p / r / t / v <control> [n], d / m / u <x> <y> canvas lpx),
  WebServer::takeInput / publishLamps, GuiHost::setWebDisplay (lamp sink → "L name:rrggbb …" at ≤ 15 Hz),
  SurfaceHost::setLampSink; page: touch on the canvas, the desktop key map, panel (pads with velocity by height,
  STEP, BAR, knobs + SELECT, SHIFT latch, keys) lit by the lamps, PANEL toggle. Tried with the desktop app over a
  WebSocket client (REC, pad → C-4, knobs, touch → PROJECT, lamps) and in headless Chrome (screenshot in the manual).
  Tests: engine (VOL / Wxx hold), app (trk.level / trk.fx, web input, VOL e2e: a playing note at half level after
  VOL 40), snapshot (knob page, ENTRY VEL, fields; 7 + 8 popup goldens and AMP ENVELOPE re-recorded), services codec,
  domain, model; lints ok. Not heard / not on the unit yet; web input's CPU on the unit unmeasured.
- 0.2.0 RELEASED (PR #10, 2026-12-12; full ctest 1926 with LeakSanitizer, linux-release + SP-16 builds checked first).
  SP-16 build on Developer's stick (0.2.0 in its backup/).
- 0.2.1 (branch feat/cursor-fields; Developer 2026-12-12): 00740d18 SHIFT + SELECT turn moves the cursor field by field
  across the tracks (TrackerBody::moveField: NOTE VEL VOL FX, then the next track; knob 2 still jumps tracks);
  884fdb39 ROW DIRECTION (setting tracker.rowDirection, UTILITY › PADS & STRIP › KNOBS: CW = DOWN / CW = UP;
  gui/screens/tracker/RowDirection.h) for TRACKER's ROW knob + SELECT, PHRASE's LINE knob + SELECT, ARRANGER's
  POSITION knob + SELECT — the web display's / desktop's ↑ ↓ turn the selected knob, so CW = UP makes ↑ go up.
  Tests: snapshot (fields across tracks, CW = UP), utility row list; linux-release + SP-16 builds ok.
- Asked by Developer (2026-12-12): a USB computer keyboard plugged into the unit. deck has an evdev keyboard reader +
  the desktop key map for pi5 (deck/platforms/pi5/io/Evdev.cpp); the sp16 platform reads its panel / touch over SPI,
  no evdev. Unknown: the unit's kernel (3.0.101) USB HID / evdev support — check the probe report's config.gz on the
  stick (CONFIG_USB_HID, CONFIG_HID_GENERIC, CONFIG_INPUT_EVDEV) or over SSH (/proc/bus/input/devices with a
  keyboard in).
- 0.2.1 RELEASED (PR #11, 2026-12-12).
- 0.2.2 (branch feat/unit-keyboard; PR to main — see CLAUDE.md "Next step"):
  efa5e342 USB keyboard on the unit: deck's evdev reader moved pi5/io → platforms/shared/linux/input (namespace
  shared::linux_input; pi5_io needs the GPIO v2 uAPI the unit's toolchain lacks) + EvdevInput::rescan (hot-plug, every
  2 s from Imx6Platform::pumpEvents); Imx6Platform (SP-16 only, not under X, keyboard=0 off): UnitPanel = the panel
  link + the keyboard's events; keyBindings() → KEYBOARD MAP.
  Found on the unit (SSH 2026-12-12): the kernel (3.0.101) has USB_HID / HID / INPUT_EVDEV / EHCI, no OTG whitelist,
  a hub works (stick on 1-1.2), but the Developer's Varmilo keyboard reports Apple's ids (05ac:024f) and the kernel has
  no HID_APPLE: hid devices without a driver, no /dev/input/event*. Hence usbfs: EvdevInput reads USB boot keyboards
  (class 3/1/1) whose HID devices have no driver (detach usbhid, claim, SET_PROTOCOL boot, SET_IDLE 0, interrupt URBs,
  decodeBootReport + hidUsageKey, key repeat 400 / 40 ms). Verified on the unit: "keyboard 1" in the log, the
  interface on usbfs; keys reached the app ("its getting there").
  e5b79f5c classic tracker keyboard (Developer: "exactly like a traditional tracker", "all keys customizable",
  everywhere, notes on every screen): Controls ext.note.1–32, ext.rowUp/rowDown/pageUp/pageDown/top/bottom/
  fieldLeft/fieldRight/trackPrev/trackNext/octaveDown/octaveUp/stepDown/stepUp/insPrev/insNext/insertRow/deleteRow/
  noteOff/playStop (keyboard-only, appended to the X-macro). KeyMap: defaultBindings() (key + Ctrl / Shift; Cmd =
  Ctrl; Shift-bindings win, else Shift = panel SHIFT), repeats(), Alt = fine (SHIFT wrap). KeyBindings: chords
  (code | mods << 24), any key bindable, Esc cancels; old overrides dropped (pads no longer have keys). New key
  codes kKeyPageUp … kKeyKpMultiply (X11, evdev, HID). App: TrackerBody::keyboardKey, PhraseBody::keyboardKey,
  Shell::keyboardFallback (other screens: notes audition, ← → knob 1–6 + toast, ↑ ↓ turn it, PgUp / PgDn SELECT,
  octave / step / instrument / track), InputRouter ExtPlayStop toggle, web page sends raw keys (k / x lines) →
  GuiHost::webKeys_ (KeyMap with the platform's KEYBOARD MAP as resolver), KEYBOARD MAP labels (Controllers.cpp
  keyRowLabel). Defaults: notes Z…/ (S D G H J L ;) and Q…] (2 3 5 6 7 9 0 =), ↑↓ rows, PgUp/PgDn 16, Home/End,
  ←→ fields, Tab / Shift+Tab, Esc EDIT, Space PLAY/STOP, ` OFF, Delete clear, Insert / Backspace rows, Num / * and
  F9 / F10 octave, Ctrl+↑↓ edit step, Ctrl+←→ instrument, Return SELECT push, Ctrl+B BACK, Ctrl+H HOME, Ctrl+C/V/Z,
  Ctrl+Shift+Z, Ctrl+1–4 screens, F1–F4 BAR, F5–F8 pad modes, F11 SCENE (POOL), F12 PATTERN.
  Tests: deck keyboard tests (not in the app's ctest: compiled standalone, 149 + 42 assertions pass), snapshot
  [keyboard], app (web key lines, labels), surface, gui; lints ok. Not yet tried on the unit with the new layout.
  Deck's own test suites (deck/tests) are NOT built by the app's CMake — run them standalone (see the commit) or add
  them to the build (open item).
- 0.2.2 RELEASED (PR #12 merged 2026-12-12; branch CI green + local linux-release ok). Developer: "the keyboard feels
  good" on the unit.
- 0.3.0 PLAN (branch feat/phrases-arranger-loop, cut from 44a9c2d2; Developer 2026-12-12, answers recorded here so a
  new chat needs no re-asking):
  (1) PHRASES: same control as TRACKER on the PHRASE screen (Delete was broken; the NOTE knob jumps to the next cell
  on a pick — should not); hear the phrase on TRACKER as you enter a note (audition phrase player in the engine);
  per-note choice = "instrument default + Zxx override": no Z = the instrument's phrase (as now), Z00 = a plain hit,
  Z01–Z16 = that phrase of the instrument. Engine side written (uncommitted at first: SongEvent.phrase, the
  all-phrases table InstallKind::Phrase index ≥ 128, SongBuilder 'Z'); also fixed: a phrase edit now reaches the
  song's running phrases (TrackerPlayer's PhrasePlayer was not retargeted).
  (2) LOGO: new, modern, stylish, reminiscent of trackers / 8-bit music tech; everywhere: start-up splash, UTILITY ›
  ABOUT (logo + version), boot menu icon, web display page (header + favicon), README, manual / Pages (favicon),
  docs and repo.
  (3) ARRANGER LOOP: rail LOOP = loop the cursor's position (one pattern); SHIFT + LOOP at another position extends
  it to a range; LOOP on a looped position again = loop off; shown as a bracket on the list and in the context bar.
  (4) ARRANGER JUMP while playing: SHIFT + SELECT push / SHIFT + tap on a row jumps IMMEDIATELY (next row tick) to
  that position's row 0; stopped = moves the start point.
- 0.3.0 phrases (branch feat/phrases-arranger-loop; this commit): Zxx (SongEvent.phrase; the all-phrases table:
  InstallKind::Phrase scene k + 1 = phrase k of instrument `index`, EngineBridge phraseAll_, Sequencer::installPhraseAll,
  TrackerPlayer::setPhraseAll; SampleHost::sendPhrase sends every phrase that changed; TRACKER FX command list
  -- S W Z, Z shown decimal, knob 4 one phrase per detent 00–16, `HIT` for Z00). Phrase audition on TRACKER:
  trk.audition c bits 16–23 (0 plain, 1 the instrument's, k + 2 phrase k; TrackerBody::phraseBits = the cell's Zxx
  else 1) → LiveNote.phrase → EngineBridge::pushLive → Sequencer::auditionPhrase (auditionPlayer_, its own clock at
  the tempo, plays while stopped); a release / plain note on the track → auditionStop (an AllOff next block).
  Other screens' keyboard notes stay plain. Fix: Sequencer::installPhrase retargets the song's running phrases too.
  PHRASE = TRACKER's controls: NOTE knob keeps the line (it moved one per detent), below the lowest note = OFF;
  SELECT push OFF / clear, SHIFT + push NOTE ↔ VEL field (knob 3 = VEL there, 4 per detent); Delete (ExtClear) clears;
  Insert / Backspace + SHIFT + NOTE = trk.phraseShift (domain::trackerShiftPhraseLines, std::rotate); EDIT STEP and
  OCTAVE = tracker.editStep / tracker.octave. SP16_TRACKER_VERSION 0.3.0; CHANGELOG [0.3.0]; manual instruments.md,
  commands.md (Zxx), reference.md, tracker.md. Tests: engine 434 (Zxx, audition), domain (line shifts), app 158,
  snapshot 143 (1 expected; tracker audition strings carry the phrase bits; new PHRASE controls case); lints ok.
  Not heard / not on the unit. In parallel (agents, own worktrees): feat/logo, feat/arranger-loop — merge both into
  this branch, then full ctest + linux-release, then the 0.3.0 PR (Developer's go-ahead).
- LOGO (0.3.0, branch feat/logo; Developer: "modern and stylish but reminiscent of trackers and older 8-bit music
  tech", "a modern pastel palette"): pixel art on a unit grid — icon 16 × 16 (dark ink tile, five tracker rows of note ·
  instrument · volume · fx fields, the middle one under a peach playhead bar) and wordmark 69 × 10 ("SP16" peach,
  "TRACKER" cream, 5 × 7 dot-matrix, over a 16-step lamp row: beats lavender, the playing step mint). Single source:
  the rows in src/gui/widgets/Logo.cpp (drawn as rounded rectangles: crisp at any size, replayed by the web display);
  tools/logo/make-logo.py parses them and writes assets/logo/*.svg (dark, light, mono, icon, favicon) + png/,
  resources/icons/app-icon.png (the boot menu's app-info icon via deck_app_info, shrunk to 128; the AppDir icon),
  docs/assets/images/logo.png + favicon (just-the-docs `logo` / `favicon_ico`), src/app/web/WebLogo.h. Shown on: a
  start-up splash (GuiHost::setSplash, 1.2 s from the FIRST frame — i.e. after the document / audio start, not during
  it; any key / touch skips; splash=0, splash_ms), UTILITY › ABOUT (the INFORMATION tile renamed; logo + version +
  credits under the rows), the web display (header + /favicon.svg, /logo.svg), README (<picture> dark / light), the
  manual (logo, favicon, getting-started + img/about.png; utility.png re-rendered). Tests: snapshot 143 (1 expected:
  sampling_edit; new [logo] ABOUT + splash), app 158 (web display serves both SVGs); lints ok. Not on the unit yet.
- RELEASE SPLIT (Developer 2026-12-12: "everything but the arranger stuff released on 0.3.0, once the arranger is
  done release that on 0.4.0"): 0.3.0 = phrases + logo (branch feat/phrases-arranger-loop, merged with feat/logo);
  the ARRANGER loop + jump (agent branch feat/arranger-loop) goes into a new branch from main after 0.3.0 with
  SP16_TRACKER_VERSION 0.4.0 and its own CHANGELOG [0.4.0].
- 0.3.0 ARRANGER LOOP + JUMP (branch feat/arranger-loop; Developer's decisions, DESIGN-v2 §2c "loop a range"):
  model TrackerSong.loopStart / loopEnd (order positions, inclusive, −1 = none; tags 7 / 8). Engine: SongBuilder →
  SongImage::loopStart / loopEnd (rows, [start, end)); TrackerPlayer keeps an anchor (startRow_ at startPpq_) and walks
  runs of rows (Path: from the anchor, [song wrap], then the loop range or the whole song repeating) — rowAt / collect /
  the P3c queue boundary (end of a run) all use it; a new image while playing re-anchors at the playing row (loop /
  LPB changes go on from there); locate(row): playing = jump at the next row tick, stopped = cue for the next start
  (once). ControlId::SongLocate (appended), Sequencer::songLocate / songCued, UiFeed.trackerCue. Playing from outside
  the loop: plays on (wrapping at the song's end) until it enters it. App: arr.loop (a = pos, b = 1 SHIFT extend;
  domain::trk::loopAt: LOOP = that position, LOOP inside = off, SHIFT = from the loop's start to pos / from pos to its
  end; editOrder keeps the loop on its positions), arr.jump (a = pos; refused in LIVE), domain::trk::orderRow /
  hasLoop; songToPlay drops the loop for LIVE / implicit loops. UI: ARRANGER rail NEW · CLONE · REPEAT · DELETE · LOOP
  (value OFF / 02–05) · MODE; NAME moved to an info-panel button beside COLOUR; list bracket (mod colour) + START
  marker (stopped cue); LOOP info line; SHIFT + SELECT push / SHIFT + tap a row = JUMP (ownsShiftPush); context bar:
  UiState::positionTag "LOOP 02–05" replaces the POS · PAT · ROW caption. Manual arranger.md (Loop, Jump) +
  reference.md. Tests: engine [trkplay] (loop, cue, jump, re-anchor, queue with a loop) 436 all pass, domain 109,
  app 159 (arr.loop / arr.jump e2e), snapshot 143 (1 expected), codec round-trip; lints ok. Not on the unit / not
  heard. Manual screenshots not re-rendered (img/arranger.png shows the old rail with NAME).
- 0.3.0 held for a gap Developer found ("how can I create a new phrase?"): only an instrument's FIRST phrase could be
  made. Now PHRASE's PHRASE knob past the last phrase shows NEW (PhraseBody::newPending_), one more detent right =
  trk.phraseNew (toast NEW PHRASE nn, max 16); INSTRUMENT: SHIFT + the PHRASE rail = a new phrase (rail value NEW
  while SHIFT is held). Snapshot test; manual instruments.md; CHANGELOG [0.3.0]. Merge this into feat/arranger-0.4.0
  too.
- 0.3.0 RELEASED (PR #13, merge 8c413929): phrases + logo + the new-phrase fix. 0.4.0 RELEASED (PR #14, merge
  cc4854cf): ARRANGER LOOP + JUMP, the START point persistent (Developer: "start point should stay until I change
  it"; TrackerPlayer::start keeps cue_). 0.4.0 went out on the branch's green CI without a local full ctest
  (Developer's call). On the unit: the 0.4.0 SP-16 build (218f1434). Handoff: CLAUDE.md "Next step".
- d285a506 0.5.0 TRACK WAVEFORMS (branch feat/track-scopes; Developer 2026-12-12: "classic trackers had a waveform per track …
  at the top of each track … toggled"; chose: track output post-fader, OFF / SMALL / LARGE, knob page 2 + key +
  UTILITY; then "smoother", "slightly thinner", "make it a setting", "call it waveform", "optionally a VU meter too,
  like the ones in the mixer"). Engine: engine::TrackScopes (Engine.h; 16 × 256 int8 points, (L + R) / 2 of each
  track's post-fader block (BlockBuffers::track, Mixer::stripOutputMask) every 4th frame ≈ 21 ms) filled in
  accumulateScopes() only while Engine::setScopes(true), published per period through its own SeqLock (scopes_);
  the ring is cleared once when they go off. App: GuiHost::frame turns them on while setting tracker.scope > 0 AND
  TRACKER is the screen, copies them into gui::EngineFeeds (ScopeSnapshot, scopesToFill / setScopesLive / scope(t)).
  GUI (TrackerScreen): a lane under the headers (headH() = kHeadH + 0 / 20 / 40; visibleRows() follows), drawScope:
  128 of the points from the latest rising zero crossing, gain up to ×4 (peak floor 32), one 1.6 lpx column per unit
  pixel, interpolated ends + the line's thickness (tracker.scopeLine FINE / THIN / MEDIUM / THICK, half widths
  0.5 / 0.7 / 1.0 / 1.4 lpx); muted 35 %; flat when silent. drawLaneMeter (tracker.scopeMeter): two 4 lpx bars from
  EngineFeeds::track (the MIXER's levels), −48 … +3 dB, the mixer's zones + peak line; narrow columns (RAIN, COMPACT)
  show the meter alone. Knob page 2: knob 5 WAVEFORM, knob 6 METER (toasts); keyboard Control ext.scope (appended to
  the X-macro, default Ctrl + O, label WAVEFORM) cycles; UTILITY › DISPLAY rows WAVEFORM / WAVEFORM LINE / WAVEFORM
  METER. dirty(): also while stopped if any lane meter moves or a waveform is not flat. User-facing name = WAVEFORM
  (code / setting keys keep "scope"). Manual tracker.md "Track waveforms" (+ img/tracker-waveforms.png), reference,
  desktop keys; CHANGELOG [0.5.0]; SP16_TRACKER_VERSION 0.5.0.
  Tests: engine [scope] (only the sounding track, both signs, fader flattens, nothing published while off), snapshot
  [scope] (knobs 5 / 6, Ctrl + O, lane sizes, the meter), utility row lists; full ctest + linux-release before merge.
  VERIFIED on the unit by Developer (pre-merge SP-16 builds over SSH): "looks great", "much smoother", "this is great".
  Not measured: the GUI's CPU with LARGE + METER on the unit (the lane redraws each frame).
- 0.6.0 NETWORK AUDIO (branch feat/network-audio; Developer 2026-12-13: "implement uncompressed audio over IP",
  receiver = PipeWire on Linux, plain RTP chosen over full AES67). Findings first (read-only over SSH): the unit's
  audio clock is an external 22.5792 MHz oscillator (pll4 bypassed, fed by anaclk_1) wired to the codecs — 44.1 kHz
  only, 48 kHz would need a hardware change; the kernel has no FEC_1588 (no hardware PTP timestamps) and no MXC_ASRC
  driver. So: no PTP, the unit's own clock, 44.1 kHz; the receiver adapts its rate.
  Engine: engine/taps/StreamTap.h (SPSC ring of 64 StreamBlocks ≈ 93 ms; MAIN as handed to the device + each track's
  post-fader output, Engine::writeStreamTap at the end of stepTaps; written only while on, a full ring counts a drop).
  App: app/stream/RtpProtocol (RTP header, L24 big-endian, SDP, SAP v1 packets, IPv4 parse) + AudioStreamer (own
  thread, 1 ms poll of the tap, 48 frames per packet, MAIN = 2 ch on 5004, MAIN + TRACKS adds four 8-channel streams
  on 5006–5012 (tracks 1–4 … 13–16, L R each), DSCP EF, SAP every 5 s to 224.0.0.56 (PipeWire's default) and
  239.255.255.255, deletions on stop; a gap in the engine's frames restarts the packets with the marker bit).
  Bootstrap follows UTILITY › SYSTEM › NETWORK rows (every platform): NETWORK AUDIO (stream.on), SEND TO (text pref
  stream.dest, keyboard Dialog with the IPv4 check), CHANNELS (stream.channels MAIN / MAIN + TRACKS), STREAM info
  (streams, destination, Mbit/s, DROPPED, FAILED); conf: stream_to=<addr> (+ stream_tracks=1) forces it on,
  stream_port, stream_frames, stream_ttl, stream_sap=0. The streamer stops before the engine at shutdown (an ASan
  use-after-free found by the first desktop run).
  VERIFIED on this desktop with PipeWire 1.0.5 (temporary module via pw-cli, user config untouched): module-rtp-sap
  created all five nodes by itself ("SP-16 MAIN", "SP-16 TRACKS 1-4" …, 44.1 kHz, 2 / 8 ch); with create-stream
  media.class = "Audio/Source" they are recordable sources (without it: playback streams routed to the speakers);
  pw-record of a 1 kHz test sine: exact level and frequency, no gaps, the track tone on the right channel; the real app
  (gui=0 stream_to=127.0.0.1 stream_tracks=1, throwaway XDG folders) makes the nodes too. Debug desktop xruns are the
  same with streaming off (702) and on (608) — environmental. PipeWire ignores the SDP i= channel names (no
  positions; ports receive_FL / FR on MAIN).
  Tests: app [stream] 6 cases (encoding, SDP / SAP, tap, loopback MAIN continuity + gap marker, five ports, bad
  options; hidden [.pipewire] sine sender for a real receiver), engine [stream] (StreamTap from the engine), snapshot
  utility row lists; app 166, engine 440, snapshot 150 (1 expected), gui all pass; lints ok. Manual network.md
  "Network audio" (PipeWire steps, ports, firewall, latency estimate), README, index, CHANGELOG [0.6.0],
  SP16_TRACKER_VERSION 0.6.0. SP-16 build on Developer's stick (0.5.0 in backup/sp16-tracker-0.5.0-pre-netaudio).
  Not yet: tried on the unit; CPU of the sender on the unit (5 streams ≈ 4.6k packets/s; sendmmsg is an option);
  measured latency; full ctest + linux-release before merging.
  ON THE UNIT (2026-12-13, Developer playing, streaming MAIN + TRACKS to the desktop over its Wi-Fi): five sources
  appeared; 20 s per-thread sample: GUI 54 % of a core, audio 25 %, the stream thread 21 % (≈ 4.8k packets/s, 40 Mbit/s
  on eth0; sendmmsg would cut the syscalls), whole unit ≈ 27 % of 4 cores. FOUND: MAIN streamed silence while tracks
  carried audio — MAIN came from the device's MAIN port, which OutputRouterStage scales by the MAIN OUT pot (down while
  Developer listens on headphones). Fix: the tap takes b.master (after master FX and the analog filter, before the pot
  and trim). New SP-16 build on the stick (previous in backup/sp16-tracker-0.6.0-pre1).
  STUDIO PC (Developer's wired desktop, PipeWire 1.6.2, 2026-12-13): the sources appeared but recorded digital silence
  although the packets carried audio (tcpdump decode: MAIN peaks ≈ −4 dBFS). Cause, read in PipeWire 1.6.2's
  module-rtp-source.c make_socket(): a unicast source.ip is bound as INADDR_ANY and then connect()ed to
  source.ip:source.port, so only packets FROM that address / port are accepted; module-rtp-sap fills source.ip from
  the SDP c= line (= the receiving computer itself) → every packet dropped (Udp:NoPorts). 1.0.5 bound to the address
  and took any sender. Fix (receiver config, both versions checked): create-stream rtp.destination.ip = "0.0.0.0" (the
  rule's props are applied before session_load_source builds source.ip from rtp.destination.ip). Also: the SDP now
  says a=mediaclk:sender (no PTP; "direct=0" claimed a reference clock), manual: sess.latency.msec 30 (the studio PC's
  graph quantum 1024 > a 10 ms target). The receiver configs on the laptop and the studio PC are in place (studio PC:
  40 ms; ufw rules for 5004–5012 / 9875 added there but ufw is inactive). Levels from the unit were at full scale
  (MAIN 0.0 dBFS, track 1 −0.4 dBFS): clipping on the unit's mix, not the stream.
  PRE-MERGE (2026-12-13): full ctest 1952 / 1953 — the one failure was a LeakSanitizer leak in the new engine
  [stream] test (the sample buffer not freed; fixed as test_track_scopes does). linux-release built clean (also after
  the last changes). Found on the unit: the SDP origin was 169.254.16.16 (the stream started 25 s after boot, before
  the DHCP lease) — pickOrigin now takes a link-local address only when nothing else is up, and every SAP round looks
  again (a changed address = a new SDP version). Docs: new manual chapter docs/manual/network-audio.md (set-up, the
  receiver config line by line, lower latency incl. Ubuntu Studio's forced quantum, recording / listening,
  troubleshooting, technical details) + img/network-audio.png (test_manual); network.md points to it; nav_order of
  reference / limitations +1; limitations, README, index, CHANGELOG.
  Studio PC latency (Developer chose 256): Ubuntu Studio forces clock.force-quantum from
  ~/.config/pipewire/jack.conf.d/ubuntustudio.conf node.latency at login (ubuntustudio-pwconfig-start →
  `ubuntustudio-audio-config startup`); set 256/48000 there (backup ubuntustudio.conf.bak-1024), applied now, SP-16
  sess.latency.msec = 15: 60 s recording, no under / overruns in the log. Per-source low latency (sess.latency.msec 8)
  cannot beat a forced quantum: the source then plays silence ("Delay to device (1024) is higher than the target").
  The studio PC's PipeWire has no RT priority ("could not set nice-level") — Developer may add the audio group.
- 0.6.0 RELEASED (2026-12-13, main fast-forwarded to 6e8ac587 after the branch CI passed; release run: CI skipped, SP-16
  + desktop builds, v0.6.0 published; branch deleted).
- 0.6.1 (branch feat/network-audio-in-audio; Developer: "Put the network audio settings in the audio section", "release
  when done"): the NETWORK AUDIO rows (stream.on, SEND TO, CHANNELS, STREAM) moved from SYSTEM › NETWORK to their own
  section NETWORK AUDIO on UTILITY › AUDIO (after OUTPUT CHANNEL MAP; SettingsList kNetworkAudio). Same keys, so saved
  settings are kept. Snapshot row lists, the manual screenshot (now opened from UTILITY › AUDIO), network-audio.md,
  CHANGELOG [0.6.1]. Full ctest + linux-release before the merge.
- 0.6.1 RELEASED (2026-12-13). Then (Developer: "Are you absolutely sure it is fixed at 44.1"): a silent timing test on
  the unit (app stopped, a script on the stick): both codecs accept 44.1 / 48 / 88.2 / 96 kHz in ALSA, but 10 s of
  frames take 10.03 / 10.93 / 20.03 / 21.80 s — the hardware always runs at 44.1 kHz (one 22.5792 MHz oscillator;
  the drivers set no clock). 48 kHz only by resampling (services/library/Resampler: 40 taps, NEON).
- WEBRTC SPIKE (branch spike/webrtc; Developer: "webrtc sound pretty ideal … lets try it out on a branch"):
  docs/tracker/WEBRTC.md (results, findings, the integration plan) + tools/webrtc-spike/ (server, page, build script).
  libdatachannel v0.24.9 (data channels) + mbedTLS 3.6.8 build for the unit (2.0 MB stripped, glibc ≤ 2.13, softfp);
  unit → laptop over Wi-Fi: 0 lost of 16156, jitter p99 ≈ 3 ms, 15 ms buffer without underruns, ≈ 11 % of a core.
  Found: no IPv6 on the unit; mbedTLS's /dev/random blocks there (urandom now); keep DataChannel shared_ptrs.
- 0.7.0 WEB AUDIO (branch spike/webrtc; Developer: "lets give it a go … only the MAIN sent to the browser … keep the
  original RTP pipewire stuff"): built as docs/tracker/WEBRTC.md "Integration (0.7.0)". On the unit (Developer, own
  browser): "clean", "seems in sync", buffer 22 ms, out 30 ms, 3 dropouts; headless Chrome over Wi-Fi: buffer
  23–25 ms, picture held +55–59 ms; CPU ≈ +17 % of a core while listening. Found: AudioWorklet needs a secure page
  (the player schedules AudioBuffers instead); request paths kept a "?query" (404 for /?listen=1; fixed); libjuice
  logs "UDP socket creation failed, errno=97" once (IPv6 absent) and goes on. Licences: libdatachannel / libjuice
  are MPL-2.0 (weak copyleft) — THIRD_PARTY.md's rule for the commercial dual licence; flagged to Developer.
  Manual: network.md "Listening in the browser"; CHANGELOG [0.7.0]; SP16_TRACKER_VERSION 0.7.0.
  Full ctest 1957 (leaks on) + linux-release ok before the layout fix. Developer: "the sp16 logo on the web gui clashes
  with the main text … listen, panel and volume slider clash … move them into the middle … the listen stats clash
  too": the page's logo / status / LISTEN / volume / PANEL floated over the screen; now a bar of its own above it
  (logo left, controls centred, status right, cut with … ; phones: status on a second row), the listening status
  shortened ("audio 22+30 ms · 3 drops · picture +55 ms", the long form as a tooltip). img/web-display.png re-shot.
  Still open (not asked): the panel under the screen overflows a phone's width.
  RESTART / BOOT MENU (Developer: "reboot the app without a powercycle, maybe a system settings menu option"; "the
  easiest route" = into 0.7.0): the boot menu's runner (/tmp/bootmenu/run.sh) reads /tmp/bootmenu/request when the
  app exits — "run <id>" starts it again (re-copying the binary from the stick when its size / time changed), "menu"
  shows the menu. app/BootMenuSession (detect: BOOTMENU_APP_ID + runner.pid; request), UTILITY › SYSTEM rows RESTART
  / BOOT MENU (needs:bootMenu, a confirm message), Bootstrap writes the request and quits as usual (it saves). For
  deliveries over SSH: /tmp/bootmenu/ctl.sh update [ID] < BIN (installs + restarts) or ctl.sh start — no power cycle.
- 0.7.0 MERGED (2026-12-13, Developer "yes"): main fast-forwarded to c9ad9c68 after the branch CI passed and a local
  linux-release build of the final code; release run 49146967642 queued at the handoff (check it). Branch spike/webrtc
  deleted. The handoff notes are on docs/handoff-0.7.0 (unmerged: a merge releases).
- 0.7.0 RELEASE RUN 49146967642 passed (CI skipped, both builds, v0.7.0 published with all assets).
- 0.7.1 NEW MANUAL (branch docs/manual-v2; Developer 2026-12-13: "revise the docs … much easier to navigate and
  clearer … nested sections … annotated pictures of what the knobs and buttons do … the freesp16 manual's style as a
  guide but its own vibe, the logo's colours … step-by-step guides … important links … a prominent repo link"; chose
  Starlight (Astro), "trace" a product photo for the panel; previewed locally and approved: "looks good, lets get it
  released"). The manual moved from docs/ (Jekyll, just-the-docs) to site/ (Starlight 0.43 / Astro 7):
  site/astro.config.mjs = the sidebar (Start here › guides, The unit, Concepts, TRACKER › Pattern commands,
  Instruments › INSTRUMENT MENU, LIVE, ARRANGER, Mixer, Network › SSH / Network audio (RTP) › PipeWire,
  troubleshooting / Web display › Listen, Panel, Frame rate / CPU usage, Desktop app, Reference), 59 pages;
  site/WRITING.md = the voice + markup rules; theme site/src/styles/sp16.css (logo palette, Space Grotesk / Inter /
  JetBrains Mono via @fontsource, <kbd> key caps, a lamp-row line under the header), a repo banner on every page
  (src/components/RepoBanner.astro). Pictures: tools/manual/panel-diagram.py (the panel traced from a product photo,
  no maker logos, the real TRACKER render on its screen: overview with 17 numbered callouts + 5 labelled close-ups)
  and tools/manual/screen-diagram.py (the screen's 10 areas, a cell's fields) → site/src/assets/panel/;
  scripts/manual-shots.sh now writes site/src/assets/shots/ and redraws both. Old /manual/*.html URLs redirect
  (site/public/manual/). Published by .github/workflows/pages.yml (Pages source switched to GitHub Actions);
  tools/logo/make-logo.py writes the site's favicon + logos. Fixed on the way (writers checked the code): VEL vs VOL
  in the old cell table, "no desktop downloads" (there are), `freesp16 --help` → sp16-tracker, row marks every 4 / 16
  rows (not by LPB), stale limitations; two code comments named another product (XY FX) — reworded.
  Web display: a MANUAL link beside PANEL (WebPage.h). Not yet checked by Developer: the four step-by-step guides
  and the reference pages in detail; the AMP ENVELOPE SETTING "bypass" wording and the INSTRUMENT page's ENVELOPE
  knob page (old fields?) were flagged by the writers for a check on the unit.
- 0.7.1 RELEASED (2026-12-13, main 171e6407; release run 49150381795: CI + both builds + v0.7.1 published; pages run
  49150381826: the manual live, old /manual/*.html URLs redirect). On the unit: v0.7.1 over SSH (0.7.0 in backup/),
  md5 of the stick file = the running copy, restarted with ctl.sh (no power cycle); the unit's web page has the MANUAL
  link. Branches docs/manual-v2 and docs/handoff-0.7.0 deleted. Handoff branch docs/handoff-0.7.1 (unmerged) also
  fixes the home page's tab title ("Home | SP-16 Tracker"; site build checked).
- 0.8.0 CLEAN-UP, PART 1 (branch chore/cleanup = main's local merges, 2026-12-14; Developer: "commit and push/release
  what we have"): f4dc5ff7 fixes (REC off the non-recording pages, touch calibration, scene 0 on open; RETRIGGER and
  the SEQUENCE rows off), 83bc494a unused repo files, e5293c8c stock SP-16 project support removed (interop, packages,
  zlib; tags retired), 80a2701d RENDER renders the tracker song (SONG / PATTERN, TO POOL; domain/TrackerEngine shared
  with SampleHost), 10780b91 midi/Profiles, 3325598a surface (StepKeys, step lamps, SHIFT + REC, ERASE), fdbcee57 GUI
  (lock UI, track types, SCENE | PATTERN chip). CLEANUP.md blocks 1 + 2 done; SP16_TRACKER_VERSION 0.8.0; CHANGELOG
  [0.8.0]. Found by the pre-push full ctest (LeakSanitizer, the two RENDER tests): pool sample references were
  never released — EngineBridge's destructor now clears the engine's pool samples, and freeMsg releases a dropped /
  refused PoolSample message (it handled Sample / Preview only). Full ctest + linux-release before the push to main.
  LEFT (CLEANUP.md): stragglers (PadModes.cpp noteTrack, catalogue.def track type, a ProjectScreen comment); block 3
  engine (ScenePatternSwitcher, Arranger / ArrangementPlan, ChainPlayer / ChainPlan, PatternBuilder / PatternData,
  FxLocks, MotionPlayer, Sequencer's step path, bridge switch msgs; decide Retrigger / PerfStage / SceneImage);
  block 4 domain / model (StepEdits, SceneOps, Arrangement, Performer step calls, Pattern.h, scene patterns,
  per-track sound fields, Track.trackerInstrument); block 5 docs.

- 0.9.0 CLEAN-UP, PART 2 (branch chore/cleanup-2, cut from docs/handoff-0.8.0; Developer 2026-12-22: "I would like all
  of this clean up done. Do what you feel is the best approach"). Commit 1 = CLEANUP.md block 3 (engine) + the step
  recorder: ChainPlayer / ChainPlan, Arranger / ArrangementPlan, MotionPlayer, PatternData / PatternBuilder, FxLocks,
  PerfStage + Retrigger (RETRIGGER was already off since 0.8.0; a future Qxy command would live in TrackerPlayer) and
  the Sequencer's step path (patterns, swing, offsets, gates + pending Offs, live recording, ERASE, PAD STARTS SEQ) are
  gone — the Sequencer = the song (TrackerPlayer), the phrase audition and STOP's chokes. Bridge: InstallKind Pattern /
  Motion / Chain / Arrangement, SwitchOp SongMode / ArrangerStart, ControlId Erase / RecordArm removed; the feed's
  arrangerRow / arrangerRemaining / patternPass. EngineEvent RecordedHit / ErasedStep and domain::Recorder removed;
  EngineSync sends no patterns / motion / arrangement. Performer: the step / pattern calls, REC arm, PRE-COUNT (never
  reachable: nothing armed REC since 0.8.0) gone — UTILITY › PLAYBACK › METRONOME's COUNT IN row removed with it.
  Straggler: PadModes' "no SLICE on a MIDI track" rule (noteTrack). Kept on purpose: ScenePatternSwitcher (the pass
  grid of the ribbon REPEAT / live sampling / XFADER, the mute latch, scene 1 activation) and SceneImage (the mixer /
  FX / track settings of scene 1); NoteRouter's LiveHitSink (tests use it as a probe).
  Tests: engine 382 (the step tests went), domain 95, app 168, surface 28, snapshot 138 (1 expected: sampling_edit;
  utility row list), all other suites pass; lints ok.
  Commit 2 = CLEANUP.md block 4 (domain / model) + block 5 (docs): domain StepEdits, Arrangement, SceneOps' clipboard /
  swaps / resets / scene name, TrackerEdits' B1 step edits (notes, velocity, clear, block, shift rows); model Pattern
  cells / locks / trackLength (tags 4, 5, 7 retired), StepCell / StepLock, motion lanes + MOTION REC (Track tags 27,
  14), Track.trackerInstrument (100), SequencerSettings RETRIGGER / OFF SET / SHIFT AREA (1–4), ProjectSettings
  playArrangement / recQuantize / padStartsSequence (7, 12, 13), Project.arrangement (4) — old files keep them as
  unknown fields (codec test). edit::SetStepCell / SetStepLock / StepAt / arrangementSlot and Structure Cells / Locks /
  Motion / Arrangement; the ParamSource step-lock interface (ModelParamSource, FxKeys, UiRouter). Catalogue:
  MOTION REC, SHIFT AREA, ARRANGEMENT, REC QUANTIZE, PAD STARTS SEQ gone; RETRIGGER CNT / SPD, OFF SET, INSTRUMENT
  lock-only (the lock-slot table needs one parameter per slot); CC 54 maps to nothing now. Kept on purpose (CLEANUP.md
  "Kept on purpose"): the switcher, SceneImage, model::Pattern's length / mutes / XFADER groups, the lock slots.
  OPEN for Developer (CLEANUP.md "Open"): BPM/QUANTIZE's SWING + QUANTIZE (shown, do nothing; removing them changes the
  context bar everywhere) and the per-track sound types (THRU / MIDI / AS-1 / PLUGIN tracks: a planned piece of
  work, since Track.playback / ampEnv / lfo carry the pool instruments' sound parameters).
  Tests (sanitizer suites, leaks off): engine 382, domain 70, app 168, model 12, services 100, edit 14, midi 78,
  surface 28, snapshot 138 (1 expected: sampling_edit), all others pass; lints ok. Test fixes done by three agents
  in parallel (edit-only, syntax-checked), built and run here.
  Pre-merge checks (2026-12-22): full ctest 1791 / 1791 with LeakSanitizer on; linux-release (GCC -O3 -Werror) built
  clean. SP16_TRACKER_VERSION 0.9.0, CHANGELOG [0.9.0]. Not merged (a merge releases); not on the unit.
  ON THE UNIT (2026-12-22, Developer chose to try it before merging): the 0.9.0 SP-16 build of 45b17ab5 on the stick
  (md5 = the running copy; 0.8.0 in the stick's backup/sp16-tracker-0.8.0), restarted with ctl.sh; the log shows a
  clean start. The stick is mounted at /media/usb1/sda1 now (was /media/sda1).
- FIX (Developer on the unit, 2026-12-22: "all of the instruments are being cut short … the live pads … everything is
  cut short and there is a huge delay"; 0.8.0 fine, the engine-only commit 8483f877 not): installing a phrase into an
  empty slot started it on EVERY idle track — PhrasePlayer::retarget(nullptr, image) matched the idle runs (image
  null). 8483f877 pointed Sequencer::installPhrase's retarget at the audition player (its clock always runs), so a
  project with a phrase (the autosave's new instrument 07) had all 16 tracks playing it, retriggering each line.
  Before, the retarget went to the step phrase player (never processed in tracker mode) and the song's player (cleared
  by every start) — latent since 0.3.0. retarget now ignores a null old image. Regression test [seq][phrase];
  reproduced and verified on the desktop with Developer's autosave + its samples (hidden [.diag] tests in
  test_samples_e2e.cpp: SP16_DIAG_BUNDLE / SP16_DIAG_LIB; also through GuiHost's frame loop).
  VERIFIED on the unit (build of 0a1b8a2e, md5 aad5c5fe…): Developer: "that fixed it, sounds like 0.8.0 now". The
  stick holds it as sp16-tracker; backup/ has sp16-tracker-0.8.0 and sp16-tracker-0.9.0-pre (the broken pre-fix build).
- 0.9.0 MERGED (2026-12-22, Developer: "merge it and release 0.9.0"): after the full ctest 1792 / 1792 (leaks on),
  linux-release and the branch CI (run 51045703784) passed, main fast-forwarded to ed852c6a; release run 51050015479
  started. The unit runs the local build of 0a1b8a2e (same code); the OFFICIAL release binary is not on it yet (next
  chat: CLAUDE.md "Next step").
- v0.9.0 PUBLISHED (release run 51050015479: CI skipped (same tree passed), both builds, all assets). The release's
  SP-16 binary is byte-identical to the unit's copy (md5 aad5c5fe… = stick file = running copy), so the official
  release is on the unit without a copy.
- 1.0.0 TRACK B — CHORD PHRASES (branch feat/chord-phrases, 2026-12-22; Developer: "expand the phrases so that they could play
  chords"): phrases have 1–4 note columns. Model Phrase.columns (tag 6), PhraseRow note2–4 / velocity2–4 (tags 3–8); domain
  column-aware edits, trackerSetPhraseColumns (COLUMNS, knob turns coalesce). Engine: PhraseImage [column][line]; PhrasePlayer
  emits one note per column (NoteEvent.voice = column); a column's OFF / next note ends only it; a run replaced / stopped /
  ended / COLS lowered sends Offs for its held voices 1–3. Samples play column 1 only; pool plug-ins get every column
  (SourceBank: song notes = one held note per (track, voice), a full live table ends the evicted note — older plug-in
  projects no longer pile up overlapping notes). PHRASE screen: COLS = knob 6 (BASE moved to knob page 2), columns side by side,
  field-by-field cursor, dimmed columns + "CHORDS PLAY ON MIDI / PLUGIN SLOTS" on samples. Plug-in slots can now have phrases
  (INSTRUMENT PHRASE rail; enginePhrase / trackerAddPhrase no longer sample-only). Manual phrases.md Chords + shots.
  Commits 2b8d60fd..4b01a050; full ctest -j1 (leaks on) 1822 / 1822. Not heard / not on the unit.
- 0.10.0 Track A, A1 (branch feat/midi-instrument; this commit): model / domain for the MIDI pool slot — model::MidiInstrument
  (enabled, port DIN / USB / BOTH, channel, program, bank MSB / LSB, transpose, MONO / POLY, audioIn, sendEarlyTenthsMs;
  tags 1–10), TrackerInstrument::midi (tag 26), isMidi() / used(); domain trackerLoadMidiInstrument ("LOAD MIDI"),
  InstrumentField::Midi*, label "MIDI DIN CH 01"; a sample / plug-in load makes the slot plain. Tests: codec [midi] 2,
  domain [trk][midi] 1; services, domain, model, app suites pass; lints ok. Engine / UI not yet (A2+).
- 1.0.0 TRACK A — MIDI INSTRUMENTS (branch feat/midi-instrument, 2026-12-22; Developer: MIDI instruments with an audio
  return, SEND EARLY + MEASURE, MONO / POLY): a pool slot can be a MIDI instrument (LOAD › MIDI). Model MidiInstrument
  (TrackerInstrument tag 26: port DIN / USB / BOTH / a USB host or desktop port by name, channel, program, bank MSB / LSB,
  transpose, MONO / POLY, AUDIO IN OFF / STEREO / L / R, SEND EARLY 0–100 ms); domain trackerLoadMidiInstrument, Midi*
  fields, label "DIN CH 01". Engine: a MIDI slot's note starts no sample voice (it cuts the track's sample); the pool
  MIDI sender (midi_rt/PoolMidiOut: held table per (owner, voice), MONO / POLY, programs before notes, mutes, no lost
  Off — refused Offs retried, Ons held back behind them); SEND EARLY (TrackerPlayer: a MIDI slot's song notes and their
  phrases leave early, an early PhrasePlayer, NoteEvent songTime / SongLane Early / Shadow / Cancel; cancels on JUMP,
  queue, edits, STOP; robust to a moving tempo); MEASURE (LatencyProbe: 5 pings, median round trip on the raw return
  input → SEND EARLY, own undo step); the audio return (ReturnLanes: LINE IN stereo / L / R through the slot's FX1 /
  FX2 + LFO into its OUTPUT TRACK, shared returns, 20 ms fades, clash message). App: MidiHost host ports by name, the
  quit order ends held notes on the wire before the ports close. UI: the MIDI slot's INSTRUMENT page (MIDI / AUDIO knob
  pages, MEASURE, PHRASE, LOAD), LOAD INSTRUMENT's MIDI, INSTRUMENT MENU, POOL badge, STEP lamps green, footer. Manual
  instruments/midi.mdx + shots. Final review A fixes b201f12c (SEND EARLY under a moving tempo, on-time phrases after a
  backward locate, catch-up spacing). Commits 25c001aa..b201f12c (29); ctest 1894 / 1894 (leaks on) at A8.
  Per-commit notes (A1 …) were kept in the branch's ledger, not here.
- 1.0.0 I1 — MERGE (feat/midi-instrument b201f12c into feat/1.0.0, 2026-12-22): MIDI slots play chord phrases.
  PoolMidiOut keys notes by (owner, NoteEvent.voice); an Early Off ends its voice, the track's held-note end is an
  Early AllOff; PhrasePlayer: the early player's guard + chord endVoices in start, stopBefore sends the chord Offs
  (stamped with its lane + row time), stopFrom forgets them (the Cancel AllOff ended them), STOP / PLAY reset() drops
  owed Offs (Track B carry-in), the no-SEND-EARLY branch flushes; emit uses stop(t, at) everywhere. MIDI MONO holds the
  line's chord whole (§7.2: started and released together). chordsPlay / enginePhrase / trackerAddPhrase /
  InstrumentScreen PHRASE by used() (MIDI too). NoteRouter kMaxEvents 64 → 128. Manual: Chords links, MONO chords.
  CI: test_audio_return float → double cast (Clang -Wdouble-promotion); every changed TU checked with a real Clang.
  Tests: 11 new wire-level chord cases (test_pool_midi_out [chord]) + a combined old-data codec case; engine 501 (2
  skipped), midi 83, app 172 (1 skipped), plugin 83 (3 skipped), domain 76, services 105, gui 7, snapshot 153 (1
  expected: sampling_edit); lints ok; full ctest -j2 (leaks on) 1946 / 1946; site build ok.
  Not heard / not on the unit. Next: I2 (version 1.0.0, CHANGELOG).
- 1.0.0 ON THE UNIT for Developer to try (2026-12-22): SP-16 build of a175039d (feat/1.0.0 = main + chord phrases + MIDI
  instruments, SP16_TRACKER_VERSION 1.0.0), md5 0021dfdf… = stick file = running copy, restarted with ctl.sh (clean start).
  0.9.0 in the stick's backup/sp16-tracker-0.9.0. Not merged (a merge releases). Left for I2: CHANGELOG [1.0.0],
  linux-release build, branch CI green (Clang fix in), then Developer's go-ahead.
- 1.0.0 pre-merge checks (2026-12-22): Developer tried the unit build ("its looking good … all the midi stuff seems to be
  working very well"; a flat waveform / dim pads once, not reproduced — investigated: no code path, most likely a solo /
  mute or a quiet signal; guard test 4c35b6c4). CHANGELOG [1.0.0] 47e845e2; release-build fixes 84f95a7a (GCC -O3
  null-dereference in PoolMidiOut::freeEntry / TrackerPlayer::remember); full ctest -j2 with LeakSanitizer passed;
  linux-release built + ran. Developer: "yeah go for it" → merge to main = release 1.0.0.
- 1.0.0 RELEASED (2026-12-22, Developer: "yeah go for it"): main fast-forwarded to 2c5d76d6 after the branch CI (run
  51190682212, all jobs incl. linux-clang) passed; release run 51195332203: CI skipped (same tree), SP-16 + desktop builds,
  v1.0.0 published with all assets. The release's SP-16 binary (md5 b7910c22…) is NOT yet on the unit: the unit runs the
  pre-release build of a175039d (md5 0021dfdf…; same features, without the release-build fix 84f95a7a, the changelog and the
  guard test). Merged branches deleted (local + origin): feat/1.0.0, feat/chord-phrases, feat/midi-instrument,
  docs/handoff-0.9.0, chore/cleanup-2, docs/handoff-0.8.0, docs/handoff-0.7.1; old worktree branches removed.
  The unit's stick mount point changes between boots (/media/sda1 or /media/usb1/sda1): check `mount` first.
- v1.0.0 OFFICIAL ON THE UNIT (2026-12-22, Developer: "yes"): the release's SP-16 binary (md5 b7910c22…) = stick file
  (/media/sda1 this boot) = running copy, restarted with ctl.sh. The pre-release build is in backup/sp16-tracker-1.0.0-pre.
