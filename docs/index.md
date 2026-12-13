---
title: Home
nav_order: 1
---

![SP16 TRACKER](assets/images/logo.png)

# SP-16 Tracker — user manual

The SP-16 Tracker turns the Pioneer TORAIZ SP-16 into a **tracker-first instrument** while keeping the parts that make the SP-16 a groovebox: the pads, mutes, the touch strip, the
analog filter, sampling and the mixer. It is built on [freesp16](https://github.com/freesp16/freesp16), the open
firmware for the SP-16, and is licensed AGPL-3.0 like it.

![The TRACKER screen](manual/img/tracker.png)

> **Status: early and experimental.** Everything in this manual exists and is covered by automated tests, but much of
> it has not yet been played on the hardware by ear. The screenshots are rendered by the firmware's own drawing code
> from demo data, so they show exactly what the unit draws (waveforms are empty because the demo has no audio
> loaded). See [Limitations](manual/limitations.md).

## The idea in one paragraph

You write music as **patterns**: grids of rows (time, top to bottom) and **16 tracks** (left to right). Each cell can
hold a note, the **instrument** that plays it, a volume and a command. Instruments live in one **pool** of 64 slots
(samples or CLAP plug-in synths) and any track can play any instrument. The **song** is a list of patterns played in
order (the **ARRANGER**). Tracks are **mixer channels** — volume, pan, sends and two insert effects — not sound
holders. When you want to play rather than write, the **LIVE** page turns the 16 pads into a drum kit or a keyboard and
lets the STEP keys queue patterns live.

## Contents

| Chapter | What it covers |
|---|---|
| [Getting started](manual/getting-started.md) | Your first beat in ten steps |
| [Concepts](manual/concepts.md) | Song, patterns, rows, tracks, cells, instruments, the pool |
| [The panel and the screen](manual/panel.md) | What every key, knob and screen area does, globally |
| [TRACKER](manual/tracker.md) | The pattern editor: entering notes, EDIT / FOLLOW, live recording, blocks, mutes, views |
| [Instruments and the POOL](manual/instruments.md) | Loading samples and plug-ins, the INSTRUMENT MENU, playback, slices, envelope, FX, LFO, sampling, phrases |
| [LIVE](manual/live.md) | The pads as a kit or a keyboard, queueing patterns live |
| [ARRANGER](manual/arranger.md) | The song's order list |
| [Mixer and channels](manual/mixer.md) | Tracks as mixer channels, CHANNEL menu, track FX, XY FX |
| [Pattern commands](manual/commands.md) | OFF, CUT, volume, `Sxx` and what comes next |
| [Desktop version](manual/desktop.md) | Running it on a Linux PC: build, keys, mouse, settings |
| [Network, SSH and web display](manual/network.md) | The LINK port: DHCP or a static address, the SSH server for debug access, the screen in a browser |
| [Network audio](manual/network-audio.md) | MAIN and every track as uncompressed audio streams to a computer (PipeWire on Linux) |
| [Quick reference](manual/reference.md) | Every control on one page |
| [Limitations](manual/limitations.md) | What is missing or not yet verified |

## Where this comes from

This firmware is a personal fork. It replaces freesp16's step sequencer (scenes × patterns × steps, one sound per
track, parameter locks) with a tracker song model, and keeps freesp16's audio engine, effects, mixer, CLAP host,
MIDI, sync, sampling, library and user-interface framework. It does not read or write stock SP-16 projects.
