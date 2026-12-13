---
title: Troubleshooting network audio
description: What to check when the SP-16's network audio does not arrive, is silent, clicks or distorts.
---

Find what you see below, then work through the checks in order. The
[PipeWire page](/sp16-tracker/network/audio/pipewire/#checking-what-pipewire-does) has the commands that show what
the computer is doing.

## No SP-16 sources on the computer

The announcements do not arrive.

- Is **NETWORK AUDIO** ON, and does **STREAM** show streams (not `OFF` or `FAILED`)?
- Is the firewall letting UDP port **9875** in?
- Is the config file in `~/.config/pipewire/pipewire.conf.d/`, with a name ending in `.conf`?
- Did you restart PipeWire after writing it?
- `journalctl --user -u pipewire` shows errors in the file.
- Wait 5 seconds: the SP-16 announces its streams every 5 s.

## The sources are there but silent

- PipeWire 1.6 or later needs the line `rtp.destination.ip = "0.0.0.0"`. Without it the sources record silence.
- Is the firewall letting UDP **5004–5012** in?
- Does **SEND TO** name this computer? The **STREAM** row shows where the unit sends.
- A track's stream is its output after its fader: a muted track or a fader at zero is silent.

## Silence after lowering sess.latency.msec

It is now below PipeWire's buffer, probably a forced one. The log says
`Delay to device (1024) is higher than the target buffer size`. Raise `sess.latency.msec` again, or lower the forced
buffer first: see [Lower latency](/sp16-tracker/network/audio/pipewire/#lower-latency).

## Clicks and dropouts

- Raise `sess.latency.msec` (40–60).
- Use a cable on the computer instead of Wi-Fi.
- Send **MAIN** instead of **MAIN + TRACKS**.
- At small buffers, check PipeWire has real-time priority (`could not set nice-level` in its log).

## DROPPED on the SP-16

The unit's sender fell behind (a very busy unit), and audio was lost on all streams for a moment. Lighten the load
(see [CPU usage](/sp16-tracker/network/cpu/)) and tell us: see
[Limitations](/sp16-tracker/reference/limitations/#reporting-problems).

## FAILED: SEND TO …

**SEND TO** is empty or not an IPv4 address. Push it and type the computer's address.

## Only one computer gets the streams

That is expected: the SP-16 sends to one address. To reach several computers, use a multicast **SEND TO**: see
[Good to know](/sp16-tracker/network/audio/#good-to-know).

## Distorted sound

The SP-16's mix is too hot. The stream is 24-bit but cannot go above full scale. Lower the master or the tracks.
