# Task B3 report: PHRASE screen columns

Changes
- PhraseView.h: columns, chordsPlay, extraNote / extraVelocity (columns 2-4), noteAt / velocityAt helpers.
- PhraseScreen.cpp: 1-4 columns side by side (NOTE · VEL each); columns 2-4 dimmed + hint "CHORDS PLAY ON MIDI / PLUGIN SLOTS" when the slot is not a plug-in; info line "COLS n". Knob 6 = COLS (visible label). BASE moved to knob page 2 (tap the strip's tab, "PHRASE  1/2" / "PHRASE  2/2", knob 1 = BASE). SHIFT + SELECT turn and the keyboard field keys move field by field across columns; SHIFT + push toggles NOTE/VEL of the cursor's column; pads, keyboard notes, OFF, Delete, SELECT push, NOTE / VEL knob act on the cursor's column. Insert / Backspace use trk.phraseShift (domain shifts all columns).
- Tracker.cpp: fillPhrase fills the columns; plug-in instruments are no longer excluded from the view (chordsPlay = isPlugin); trk.phraseLine c bits 16-17 = column; new command trk.phraseColumns (a = instrument, b = phrase, c = 1-4).
- Audition on TRACKER: verified the phrase image (domain/TrackerEngine.cpp) carries columns, so the same player plays chords; nothing re-implemented.
- Tests: 5 new cases [phrase][chord] in tests/snapshot/test_phrase.cpp (written first, 17 failed assertions before the implementation).

Results: tests_snapshot 143 cases, 1 expected failure (sampling_edit); tests_app 168 (167 + 1 skipped); tests_gui all pass (7 cases); 3 lints ok.
Goldens touched: none (the tab rename to "PHRASE  1/2" changed no golden).
Frames: build/linux-gcc/artifacts/phrase-cols1.ppm, phrase-cols2.ppm, phrase-cols4.ppm, phrase-cols3-sample.ppm (dimmed + hint) in the chords worktree (.png for cols4 and cols3-sample also there).

Uncertainties
- BASE moved to page 2 to make room for COLS on knob 6 (builder's call); LOOP stays on SHIFT + LINES.
- Plug-in instruments now reach the PHRASE view, but nothing else in the UI creates phrases on them yet.
- Hint text position (next to "COLS n") not visually checked on the sample frame; not measured for overlap.
