---
title: Phrases
description: Reference for the INSTRUMENT page and the PHRASE screen — short patterns that live inside an instrument.
---

A **phrase** is a short pattern that lives inside an instrument. A note in the pattern then plays the whole phrase,
transposed. This page is the reference; for a guided first phrase, start with
[Your first phrase](/sp16-tracker/start/phrases/).

## How phrases play

- A phrase is up to **64 lines** of notes, in 1–4 columns (see [Chords](#chords)). An instrument holds up to **16 phrases**.
- When an instrument has a playing phrase, a note on it in the pattern **plays the phrase**, transposed by
  (the note − BASE).
- Write an arpeggio once at C-4. Then trigger it with F-4, G-4 … to follow a chord progression.
- A single note can pick another of the instrument's phrases, or none, with
  [`Zxx`](/sp16-tracker/tracker/commands/fx-column/).
- On **TRACKER** you **hear the phrase** as you enter or play a note: EDIT on or off, the transport running or
  stopped. Releasing the pad or key stops it.

## The INSTRUMENT page

The INSTRUMENT page lists the instruments with their phrases, and shows the selected one's settings. Open it with
<kbd>SHIFT</kbd> + <kbd>STEP 13</kbd> on **TRACKER**, or **PHRASES** on the
[INSTRUMENT MENU](/sp16-tracker/instruments/menu/).

![INSTRUMENT: the list of slots with their phrases, and the selected instrument's settings](~/assets/shots/instrument.png)

| Rail button | What it does |
|---|---|
| **LOAD** | [LOAD INSTRUMENT](/sp16-tracker/instruments/loading/) for the slot. |
| **PHRASE** | Edit the playing phrase, or make the first one. <kbd>SHIFT</kbd> + **PHRASE** = another new phrase. |
| **PLAYBACK** | [PLAYBACK](/sp16-tracker/instruments/playback/). |
| **AMP ENV** | [AMP ENVELOPE](/sp16-tracker/instruments/envelope/). |
| **KNOBS** | The knob page: SAMPLE › ENVELOPE › SLICES. |

<kbd>SELECT</kbd> push opens the slot: an empty slot opens LOAD INSTRUMENT, a plug-in its parameters, a sample its
phrase (a new one if it has none).

| Knob page | Knobs |
|---|---|
| **SAMPLE** | INSTRUMENT · PHRASE (which phrase plays; OFF = none) · START · END · LOOP · PITCH (<kbd>SHIFT</kbd>: cents) |
| **ENVELOPE** | INSTRUMENT · VOLUME · ENV · ATTACK · HOLD · RELEASE |
| **SLICES** | INSTRUMENT · SLICES (SLICED notes on / off) |

For a plug-in instrument, the PHRASE rail and the PHRASE knob work as for a sample, and knob 3 is **OUT TRK**: the track its audio plays through. PLAYBACK and AMP ENV are sample-only.

A MIDI slot has its own INSTRUMENT page: its **PHRASE** rail button opens its phrases, and <kbd>SHIFT</kbd> + **PHRASE** makes a new one (see [MIDI instruments](/sp16-tracker/instruments/midi/)).

## The PHRASE screen

![PHRASE: one column of notes with its line numbers, and the phrase knobs: LINE, PHRASE, NOTE, LINES, LPB, COLS](~/assets/shots/phrase.png)

The PHRASE screen edits one phrase. Its controls are the TRACKER's.

| Control | What it does |
|---|---|
| <kbd>REC</kbd> | EDIT on / off. |
| Pads | Enter a note (pad 1 = C of the octave) and move **EDIT STEP** lines down. |
| <kbd>SHIFT</kbd> + pad | Write OFF. |
| <kbd>SELECT</kbd> turn | Move to a line. |
| <kbd>SELECT</kbd> push | Write OFF on an empty line, else clear it. |
| <kbd>SHIFT</kbd> + <kbd>SELECT</kbd> push | Move the cursor between the **NOTE** and **VEL** fields. |
| <kbd>SHIFT</kbd> + <kbd>SELECT</kbd> turn | Move the cursor field by field across the columns. |
| <kbd>BAR 1</kbd>–<kbd>BAR 4</kbd> | Jump to line 0 / 16 / 32 / 48. |

EDIT STEP and the octave are the TRACKER's settings.

| Knob | What it does |
|---|---|
| 1 <kbd>LINE</kbd> | Move to a line. |
| 2 <kbd>PHRASE</kbd> | Which phrase plays. Below 01 = OFF: notes play the plain sample. Past the last phrase it shows **NEW**: turn once more for a new phrase. |
| 3 <kbd>NOTE</kbd> | The line's note; the cursor stays on the line. Below the lowest note = OFF. On the VEL field: the velocity, 4 per detent (<kbd>SHIFT</kbd>: 1). |
| <kbd>SHIFT</kbd> + 3 <kbd>NOTE</kbd> | Right: insert an empty line at the cursor. Left: delete the line. |
| 4 <kbd>LINES</kbd> | The phrase length. <kbd>SHIFT</kbd>: LOOP on / off. |
| 5 <kbd>LPB</kbd> | Lines per beat. |
| 6 <kbd>COLS</kbd> | How many note columns the phrase shows, 1–4. |

Tap the strip's tab (**PHRASE 1/2** ↔ **PHRASE 2/2**) for the second page.

| Knob (page 2) | What it does |
|---|---|
| 1 <kbd>BASE</kbd> | The note that plays the phrase untransposed. |

## Chords

A phrase can have up to **4 note columns**. Notes on the same line sound together, so one line can be a chord.

![PHRASE with four columns: a chord on every fourth line, each column with its NOTE and VEL](~/assets/shots/phrase-chords.png)

- Turn knob 6 <kbd>COLS</kbd> to set the number of columns, 1–4. Columns sit side by side, each with **NOTE** and
  **VEL**. Lowering COLS hides a column; its notes are kept.
- The cursor is in one column. Pads, the note keys, <kbd>SELECT</kbd> push (OFF / clear) and <kbd>Delete</kbd> act on
  the cursor's column.
- Move between columns with <kbd>SHIFT</kbd> + <kbd>SELECT</kbd> turn, or <kbd>←</kbd> <kbd>→</kbd> on a keyboard. They
  step through NOTE, VEL, then the next column.
- **OFF** in a column ends only that column's note. The other notes of the chord keep sounding.
- Inserting or deleting a line (<kbd>SHIFT</kbd> + 3 <kbd>NOTE</kbd>, <kbd>Insert</kbd> / <kbd>Backspace</kbd>) moves all
  the columns together.
- Hit a pad on **TRACKER** and you hear the whole chord.

Which slots play the chord:

| Slot | Columns played |
|---|---|
| Sample | Column 1 only. Columns 2–4 are dimmed, and the screen says `CHORDS PLAY ON MIDI / PLUGIN SLOTS`. |
| Plug-in | Every column. |
| MIDI, `POLY` | Every column: one note-on each. |
| MIDI, `MONO` | Every column, as one chord: the line's notes start together, and the next line's chord or note ends them all. An **OFF** in any column releases the whole chord. |

Phrases from earlier versions have one column and play as before.

### With a computer keyboard

As on **TRACKER**: the note keys enter notes, <kbd>Delete</kbd> clears the line, <kbd>Insert</kbd> /
<kbd>Backspace</kbd> insert / delete a line, <kbd>←</kbd> <kbd>→</kbd> move between fields, <kbd>`</kbd> writes OFF.
The edit step and octave keys work too. See [USB keyboard](/sp16-tracker/unit/usb-keyboard/).
