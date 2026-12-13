---
title: Network audio
nav_order: 13
---

# Network audio

The SP-16 can send its sound over the **LINK** (Ethernet) port to a computer as uncompressed audio: **MAIN** as a
stereo stream and, if you want, **every track's output** separately, ready to record in your recording software
(DAW) or listen to. No audio interface or cables beyond the network are needed.

- **Uncompressed**: 24-bit, 44.1 kHz (the SP-16's own rate), nothing lost.
- **Standard**: plain RTP, the transport AES67 and RAVENNA use. A Linux computer with **PipeWire** picks the
  streams up by itself, because the SP-16 announces them on the network (SAP).
- **Low latency**: an estimated 8–15 ms from the SP-16 to the computer's output (not yet measured on the unit) —
  about what its analog outputs through an audio interface would give.

![UTILITY › SYSTEM › NETWORK with NETWORK AUDIO on](img/network-audio.png)

## What is sent

| Stream (the source's name on the computer) | Channels | UDP port |
|---|---|---|
| **SP-16 MAIN** | MAIN L, R | 5004 |
| **SP-16 TRACKS 1-4** | 1 L, 1 R, 2 L, 2 R, 3 L, 3 R, 4 L, 4 R | 5006 |
| **SP-16 TRACKS 5-8** | tracks 5–8, the same way | 5008 |
| **SP-16 TRACKS 9-12** | tracks 9–12 | 5010 |
| **SP-16 TRACKS 13-16** | tracks 13–16 | 5012 |

- **MAIN** is the master as MAIN plays it (master FX and the analog filter included) but **before the MAIN OUT
  volume knob**, like a line output: turning the knob down, or listening on headphones, does not change the stream.
- **A track** is its output as the MIXER hears it: after its FX, fader and pan, muted = silent. Its sends (the send
  FX) and the master FX are only in MAIN.
- **MAIN** alone is ≈ 2.3 Mbit/s; **MAIN + TRACKS** ≈ 36 Mbit/s (the LINK port is 100 Mbit/s).

## On the SP-16

**UTILITY › SYSTEM › NETWORK** (SHIFT + HOME, then SYSTEM; the rows are at the end of the page):

| Row | |
|---|---|
| **NETWORK AUDIO** | **OFF** (default) / **ON**. |
| **SEND TO** | The receiving computer's IPv4 address (push: the keyboard). |
| **CHANNELS** | **MAIN** or **MAIN + TRACKS**. |
| **STREAM** | What it is doing: `5 STREAMS TO 192.168.1.20:5004  36.1 Mbit/s`; `DROPPED n` if the unit fell behind (audio was lost); `FAILED: …` (e.g. SEND TO is empty); `OFF`. |

The settings are kept. Changing a row restarts the streams at once. The SP-16 needs the network to be up first
(UTILITY › SYSTEM › NETWORK › STATUS shows its address; see [Network](network.md)).

## On the computer (Linux with PipeWire)

Most current Linux distributions use PipeWire for sound (check with `pipewire --version`).

1. **The computer's address**: `ip -4 addr` (e.g. `192.168.1.20`). Put it in the SP-16's **SEND TO**.
   A **wired** connection on the computer is best, above all for MAIN + TRACKS: Wi-Fi adds dropouts and delay.
2. **Tell PipeWire to accept the SP-16's streams.** Create the file
   `~/.config/pipewire/pipewire.conf.d/sp16-rtp.conf` with:

   ```
   # SP-16 Tracker NETWORK AUDIO: an audio source for each stream the SP-16 announces.
   context.modules = [
     { name = libpipewire-module-rtp-sap
       args = {
         stream.rules = [
           { matches = [ { rtp.session = "~SP-16.*" } ]
             actions = { create-stream = {
                 media.class = "Audio/Source"
                 node.virtual = false
                 sess.latency.msec = 30
                 rtp.destination.ip = "0.0.0.0"
             } } }
         ]
       }
     }
   ]
   ```

   then restart PipeWire: `systemctl --user restart pipewire pipewire-pulse wireplumber`
   (or log out and in). It stays set up from then on.
3. **The firewall**, if the computer runs one: let UDP **5004–5012** (the audio) and **9875** (the announcements)
   in from your network. With ufw:

   ```
   sudo ufw allow from 192.168.1.0/24 to any port 5004:5012 proto udp
   sudo ufw allow from 192.168.1.0/24 to any port 9875 proto udp
   ```

   (use your own network instead of `192.168.1.0/24`; `sudo ufw status` says whether ufw is on at all).
4. **Turn NETWORK AUDIO on** on the SP-16. Within about 5 seconds (it announces its streams every 5 s) the sources
   **SP-16 MAIN**, **SP-16 TRACKS 1-4** … appear on the computer, like microphones or audio-interface inputs.

What the lines in the file do:

- **`media.class = "Audio/Source"`** makes the streams inputs you can record. Without it PipeWire treats them as
  something to play and sends them to the speakers.
- **`rtp.destination.ip = "0.0.0.0"`** accepts the packets from any sender. **PipeWire 1.6 and later need it**:
  without it they only accept packets coming *from* the computer's own address, and the sources record silence.
  Older versions do not mind it (tried with 1.0.5 and 1.6.2).
- **`sess.latency.msec`** is the buffer that evens out the network: 30 ms is safe. It must be larger than
  PipeWire's own buffer (often 1024 samples ≈ 21 ms). When your recording software runs PipeWire with a small
  buffer (128 or 256), 10 ms works on a quiet wired network. PipeWire's default is 100 ms.

### Lower latency

The delay on the computer is mostly two buffers: PipeWire's own (its *quantum*, often 1024 samples ≈ 21 ms) and the
SP-16 sources' `sess.latency.msec`.

- **Each SP-16 source asks PipeWire for a buffer of half its `sess.latency.msec`**, and PipeWire runs at the smallest
  buffer an active source or program asks for. So lowering `sess.latency.msec` to **10–15** usually shrinks
  PipeWire's buffer by itself while an SP-16 source is in use, and it goes back afterwards.
- **A forced buffer wins over that.** Some set-ups fix PipeWire's buffer for the whole computer (Ubuntu Studio does:
  its *Audio Configuration* / `~/.config/pipewire/jack.conf.d/ubuntustudio.conf` sets `clock.force-quantum`; so does
  `pw-metadata -n settings 0 clock.force-quantum <n>`). Then `sess.latency.msec` must stay larger than that buffer
  (the log says `Delay to device (1024) is higher than the target buffer size` when it is not, and the source plays
  silence). Lower the forced buffer itself (e.g. to 256 in Ubuntu Studio's Audio Configuration, or your recording
  software's buffer size), then `sess.latency.msec` to about 15.
- Tried: a PCI audio card forced to 256 samples with `sess.latency.msec = 15` ran a minute with no dropouts. Below about
  6–8 ms nothing is gained: the SP-16 sends its audio in bursts of 5.8 ms.
- **Real-time priority** matters at small buffers. If PipeWire's log says `could not set nice-level`, add yourself to
  your distribution's audio group (e.g. `sudo usermod -aG audio $USER`) and log in again.

### Ubuntu Studio

Ubuntu Studio sets one buffer for the whole computer and keeps it: *Ubuntu Studio Audio Configuration* writes it to
`~/.config/pipewire/jack.conf.d/ubuntustudio.conf` (`node.latency = 1024/48000`), and at each login it is applied as
`clock.force-quantum`. To lower it:

1. In *Ubuntu Studio Audio Configuration*, set the buffer size (e.g. **256**); or edit that line to
   `node.latency = 256/48000` and run `ubuntustudio-audio-config startup` (it applies the file now).
2. In `sp16-rtp.conf`, set `sess.latency.msec = 15` and restart PipeWire.
3. Check: `pw-metadata -n settings 0 clock.force-quantum` shows the new value.

Programs using JACK may change the buffer for everyone when you change theirs (Ubuntu Studio's
`jack.global-buffer-size = true`): keep `sess.latency.msec` above whatever they set.

## Checking what PipeWire does

| Question | Command | What to look for |
|---|---|---|
| Is the module loaded? | `pw-dump \| grep -c module-rtp-sap` | 1 or more. 0: the file is not read (its place / name, `.conf` ending) or has an error (`journalctl --user -u pipewire`). |
| Are the SP-16 sources there? | `pw-cli ls Node \| grep SP-16` or `wpctl status` | `SP-16 MAIN`, `SP-16 TRACKS 1-4` … They appear up to 5 s after PipeWire starts (the next announcement); with NETWORK AUDIO off they go about 90 s later (or at once when it is turned off cleanly). |
| Do packets arrive? | `cat /sys/class/net/<interface>/statistics/rx_bytes` twice, a second apart | grows by ≈ 0.3 MB/s for MAIN, ≈ 4.8 MB/s for MAIN + TRACKS. |
| What buffer runs? | `pw-top` | `QUANT` of the sound card; `ERR` counts dropouts. |
| Is a buffer forced? | `pw-metadata -n settings` | `clock.force-quantum` other than 0. |
| The source's settings | `pw-dump \| grep -A40 '"SP-16 MAIN"'` | `node.latency` (half of `sess.latency.msec`), `rtp.source.ip` (should be `0.0.0.0`), `audio.rate` 44100. |
| The log | `journalctl --user -u pipewire -f` | `Delay to device … higher than the target buffer size`: raise `sess.latency.msec`. `receiver read underrun` now and then while nothing is coming in is normal; many while the SP-16 plays: packets are lost (Wi-Fi?) or the buffer is too small. |

The **desktop app** sends the same streams (UTILITY › SYSTEM › NETWORK, or start it with
`stream_to=127.0.0.1 stream_tracks=1`): set up and check the receiving side on the computer before trying the SP-16.

## Recording and listening

- **In recording software**: pick **SP-16 MAIN** or a **TRACKS** source as the input, like an audio interface's.
  Programs that use JACK run on PipeWire's JACK layer: start them with `pw-jack <program>` if they do not see
  PipeWire by themselves. In a TRACKS source the channels are named `AUX0` … `AUX7`: `AUX0` / `AUX1` = the first
  track's L / R, `AUX2` / `AUX3` = the second track's, and so on.
- **With a patchbay** (qpwgraph, Helvum): each SP-16 source is a box; drag its outputs to the speakers to listen,
  or to a program's inputs.
- **From a terminal**:
  - record MAIN: `pw-record --target "SP-16 MAIN" take.wav`
  - record tracks 1–4: `pw-record --target "SP-16 TRACKS 1-4" --channels 8 tracks.w64` (some `pw-record`
    versions cannot write an 8-channel `.wav`; `.w64` works)
  - listen to MAIN on the speakers: `pw-link "SP-16 MAIN:receive_FL" <speaker>:playback_FL` and the same with
    `FR` (`pw-link -i` lists the speakers' ports); `pw-link -d …` disconnects.

## Troubleshooting

| What you see | Why, and what to do |
|---|---|
| No SP-16 sources on the computer | The announcements do not arrive: the firewall (port 9875), the config file's name / place, PipeWire not restarted. `journalctl --user -u pipewire` shows errors in the file. |
| The sources are there but silent | PipeWire 1.6 or later without the `rtp.destination.ip = "0.0.0.0"` line; or the firewall blocks 5004–5012; or SEND TO names another computer (STREAM shows where it sends). |
| Clicks, dropouts | Raise `sess.latency.msec` (40–60); use a cable instead of Wi-Fi; MAIN instead of MAIN + TRACKS. |
| Silence after lowering `sess.latency.msec` | It is below PipeWire's (forced) buffer: see *Lower latency*. |
| `DROPPED` on the SP-16 | The unit's sender fell behind (very busy unit): audio was lost on all streams for a moment. Tell us (see [Limitations](limitations.md)). |
| `FAILED: SEND TO …` | SEND TO is empty or not an address. |
| Only one computer gets it | Yes: the SP-16 sends to one address. See *Several computers* below. |
| Distorted | The SP-16's mix is too hot (the stream is 24-bit, but cannot go above full scale): lower the master or the tracks. |

## Good to know

- **The SP-16 is the clock.** The streams run on the SP-16's own clock; there is no PTP network clock (the unit's
  hardware cannot follow one — its audio runs from a fixed 44.1 kHz crystal). PipeWire follows the SP-16 by
  adjusting its rate very slightly: you will not hear it, but the computer is not sample-locked to it. So this is
  AES67's transport, not strict AES67: Dante equipment (48 kHz, PTP) will not take the streams.
- **Several computers**: SEND TO can also be a multicast group (an address from 239.0.0.0 to 239.255.255.255):
  every computer on the network that wants the streams gets them (set them all up as above). Only do this on a
  wired network: multicast reaches every device, and at ≈ 36 Mbit/s it can swamp Wi-Fi access points.
- **Security**: the audio is not encrypted; anyone on the way can listen. Use it on a network you trust.
- **The unit's load**: MAIN + TRACKS takes about a fifth of one of the SP-16's four processor cores (measured with
  a pattern playing; the audio has a core of its own).
- **Without the announcements** (other receivers, or no SAP): each stream is RTP payload type 96, `L24` big-endian
  at 44.1 kHz, 2 or 8 channels, 48 frames (≈ 1.09 ms) per packet. In PipeWire, a fixed source for MAIN (tried):

  ```
  context.modules = [
    { name = libpipewire-module-rtp-source
      args = {
        source.ip = "0.0.0.0"
        source.port = 5004
        sess.latency.msec = 30
        audio.format = "S24BE"
        audio.rate = 44100
        audio.channels = 2
        audio.position = [ FL FR ]
        stream.props = { node.name = "sp16-main" node.description = "SP-16 MAIN" media.class = "Audio/Source" }
      }
    }
  ]
  ```

  (a TRACKS stream: its port, `audio.channels = 8`, `audio.position = [ AUX0 AUX1 AUX2 AUX3 AUX4 AUX5 AUX6 AUX7 ]`).
- **Start-up options** (the unit's `sp16-tracker.conf`, or the desktop app's command line, as `name=value`):
  `stream_to=<address>` turns it on whatever the rows say (`stream_tracks=1`: MAIN + TRACKS), `stream_port=<port>`
  moves the ports (MAIN's; the tracks follow at +2, +4, +6, +8), `stream_frames=<n>` frames per packet (8–60),
  `stream_sap=0` no announcements, `stream_ttl=<n>` multicast hops (32).
- **The desktop app** has the same rows and sends the same streams — handy for setting up the receiving side
  before trying the SP-16.
- **Mac and Windows**: no ready receiver is described here yet. Programs that receive plain RTP / AES67 streams at
  44.1 kHz without PTP may work; tell us if you try one.
