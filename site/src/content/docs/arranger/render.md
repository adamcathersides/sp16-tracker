---
title: Render to audio
description: RENDER AUDIO writes the song, one pattern or single tracks as WAV files, exactly as playback sounds.
---

**RENDER AUDIO** turns the song into WAV files: the whole mix, single tracks as stems, or both. Use it to keep a
take, share a sketch, or load a bounce back into the pool. Open it from **PROJECT › RENDER AUDIO**.

A render plays the song the way PLAY does: the same instruments, phrases, slices, envelopes, plug-in instruments,
VOL and Wxx commands, mixer and FX. It runs on its own, faster than real time.

![RENDER AUDIO: the MIX and track targets on the left, RENDER MODE, REMAINDER and DESTINATION on the right](~/assets/shots/render.png)

## What gets rendered

**RENDER MODE** picks the music:

| Mode | Plays |
|---|---|
| **SONG** | The ARRANGER's order list once, from position 00 to its end. The ARRANGER loop is ignored and the song does not wrap round. With an empty order list: TRACKER's pattern once. |
| **PATTERN** | TRACKER's pattern, repeated as often as the **REPEATS** knob says (1×, 2×, 4×, 8×). |

The length comes from the rows, the LPB and the tempo. The toast at the end shows it in bars and BPM.

**RENDERED TARGET** picks the files. Each target that is on makes one file:

| Target | File |
|---|---|
| **OUT1-2 MASTER** | The mix, with the send and master FX |
| **TRACK 1–16** | That track alone, through its own FX1 / FX2, with no send or master FX |

A track with no notes in the song is greyed out. A stem plays even when the track is muted.

## Settings

| Control | What it does |
|---|---|
| **REMAINDER** `CUT` | The file ends exactly at the song's end |
| **REMAINDER** `LEAVE` | Sounds still ringing at the end play out (up to 10 s) |
| **REMAINDER** `WRAP` | The ringing tail is mixed onto the start: the file loops seamlessly |
| knob 1 <kbd>REPEATS</kbd> | PATTERN only: how many passes |
| knob 2 <kbd>BIT DEPTH</kbd> | `16-bit`, `24-bit` or `32-bit float` |
| knob 3 <kbd>NORMALIZE</kbd> | `ON` raises the peak to −1 dBFS |

## Where the files go

| Destination | Result |
|---|---|
| **LIBRARY** | The library's **RenderedAudio** folder |
| **TO POOL** | The same files, each also loaded into the next empty pool slot (01–64) as a sample instrument |
| **EXTERNAL** | Not available yet |

TO POOL needs one empty slot per file; the line above **RENDER** says when there are not enough. One undo
(<kbd>Ctrl</kbd> + <kbd>Z</kbd> on a keyboard) takes the whole batch out of the pool again. The files stay in the
library.

Files are named after the project: `My Song_SONG_1.wav`, `My Song_PAT03_1.wav`, and stems add the track:
`My Song_SONG_T05_1.wav`. The number at the end counts up, so nothing is overwritten.

## Render

1. Turn on the targets: tap them, or turn <kbd>SELECT</kbd> to one and push it.
2. Pick **RENDER MODE**, **REMAINDER** and **DESTINATION**.
3. Press **RENDER**. A progress window shows the file it is on; **CANCEL** stops the batch.

When it is done, a toast shows how many files were written, the last file's peak, and its length.
