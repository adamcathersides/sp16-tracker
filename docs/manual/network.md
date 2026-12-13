---
title: Network, SSH, web display and network audio
nav_order: 12
---

# Network, SSH, web display and network audio (the LINK port)

The **LINK** port on the back of the SP-16 is an Ethernet port. The tracker sets it up by itself (DHCP, the
default) or with an address you give it (STATIC), and it can run an **SSH server** for debug access (a shell on the
unit from a computer on the same network), a **web display** (the screen in a browser) and **network audio**
(MAIN and the tracks as uncompressed audio streams to a computer).

The settings are in **UTILITY › SYSTEM › NETWORK** (SHIFT + HOME, then SYSTEM). They are on the SP-16 only: the
desktop app leaves the computer's network alone.

| Row | |
|---|---|
| **NETWORK** | **DHCP** (default): the address comes from your router, and is renewed while the app runs. **STATIC**: the addresses below. **OFF**: the app leaves the port as it is. |
| **STATUS** | `DHCP 192.168.1.20` once the router answered; `DHCP: WAITING FOR A SERVER` without a cable or router. |
| **ADDRESS / NETMASK / GATEWAY / DNS** | STATIC only: push to type the address with the keyboard. GATEWAY and DNS may stay empty. |
| **SSH SERVER** | **OFF** (default) / **ON**. |
| **SSH** | `ON  ssh root@192.168.1.20`, `NO KEY` (see below), `FAILED`. |

Plug the cable in before or after starting the app; DHCP keeps asking until a router answers. The boot menu also
gives the port the fixed address **169.254.16.16** (a direct cable to a computer works with that).

## SSH: debug access

SSH logs in as **root** with a **key only** (no password logins). Anyone holding the private key can do anything on
the unit while SSH SERVER is ON, so keep it OFF when you are not using it, and only on a network you trust.

1. On your computer, make an **RSA** key for the unit (the unit's SSH server is old: it does not know newer key
   types):

   ```bash
   ssh-keygen -t rsa -b 4096 -f ~/.ssh/sp16 -C sp16
   ```

2. Copy the **public** key `~/.ssh/sp16.pub` to the stick as
   `sp16-tracker-data/sp16-tracker/ssh/authorized_keys` (one key per line; more keys may follow). The folder is
   made the first time SSH SERVER is turned ON.
3. On the unit: UTILITY › SYSTEM › **SSH SERVER ON**. The first start makes the unit's host key (a few seconds) and
   keeps it in the same folder, so the unit's fingerprint stays the same.
4. Connect, with the address from the SSH row. The unit's SSH server is **dropbear 0.52**: it only speaks an old key
   exchange (`diffie-hellman-group1-sha1`) and the old `ssh-rsa` signature, which current OpenSSH turns off, so
   allow them for this host:

   ```bash
   ssh -i ~/.ssh/sp16 -o IdentitiesOnly=yes -o KexAlgorithms=+diffie-hellman-group1-sha1 \
       -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=ssh-rsa root@192.168.1.20
   ```

   Or once in `~/.ssh/config`, then `ssh sp16` (and `scp file sp16:/tmp/`):

   ```
   Host sp16
       HostName 192.168.1.20
       User root
       IdentityFile ~/.ssh/sp16
       IdentitiesOnly yes
       KexAlgorithms +diffie-hellman-group1-sha1
       HostKeyAlgorithms +ssh-rsa
       PubkeyAcceptedAlgorithms ssh-rsa
   ```

   These old algorithms are weak by today's standards: another reason to keep SSH SERVER OFF when not in use.

An SSH session starts with a short `PATH`: `export PATH=/sbin:/usr/sbin:/bin:/usr/bin` gives you `ifconfig`, `ip`
and the rest.

What is where on the unit: the root file system, `/etc` and `/tmp` are in RAM (gone at power-off); the stick is
`/media/usb1/sda1` and the app's data folder `/root/data`; the tools are BusyBox's.

If the SSH row says FAILED (it shows the last line of the reason), or a login is refused, the server's own messages are
on the stick in `sp16-tracker-data/sp16-tracker/ssh/ssh.log`.

## Web display: the screen in a browser

The tracker can show its screen live in a web browser on any computer, tablet or phone on the same network, and
you can **play and edit from the browser**: touch the screen, use the computer keyboard, or the panel under the
screen.

![The TRACKER screen in a browser, with the panel under it](img/web-display.png)

1. Turn it on in **UTILITY › SYSTEM › NETWORK**: **WEB DISPLAY ON**.
2. The **WEB** row then shows the address to open, e.g. `http://192.168.1.20:8080/` (and how many browsers are
   watching). Open it in a browser on the same network. The page fits the screen to the window and reconnects by
   itself when the tracker restarts.
3. **FRAME RATE** sets how often the page follows the screen: **5–30 fps** (default 15). Higher is smoother but
   costs the unit more work and network traffic; the unit only sends a frame when the screen changed.

| Row | |
|---|---|
| **WEB DISPLAY** | **OFF** (default) / **ON** |
| **FRAME RATE** | 5–30 fps, the most frames a second each browser gets |
| **WEB** | `http://<address>:8080/`, `OFF`, or `FAILED: …` (e.g. the port is taken) |

The app's settings file on the stick, `sp16-tracker.conf` (next to `sp16-tracker`), can also turn it on and choose
the port: a line `web_port=8080` (`web_fps=20` overrides FRAME RATE).

### Playing from the browser

- **The screen**: click or touch it as you would the unit's touch screen (one finger at a time; dragging works).
- **The panel** under the screen (the **PANEL** button, top right, hides / shows it; the page remembers):
  - the 16 **pads** (pad 1 bottom left, as on the unit). The higher on a pad you hit, the harder the hit (velocity);
  - **STEP 1–16** and **BAR 1–4**;
  - **knobs 1–6** and **SELECT**: drag a knob up / down, use the mouse wheel over it, or its **‹ ›** buttons;
  - **SHIFT** (a tap holds it until the next tap, so it works with a mouse), **HOME**, **BACK**, **SEL PUSH**,
    **PLAY**, **STOP**, **REC**, **SCENE**, **PATTERN**, the pad modes **TRACK / MUTE / SLICE / SCALE**, and the
    keys the unit only has on a keyboard: **MIXER**, **BROWSE**, **UTILITY**, **PROJECT**, **UNDO**, **REDO**,
    **COPY**, **PASTE**, **CLEAR**.
  - The buttons light like the unit's lamps (pads, STEP, BAR, transport, pad modes).
- **The keyboard**: the [tracker keyboard](desktop.md#keys) — notes on Z…/ and Q…], ↑ ↓ rows, ← → fields, Esc
  EDIT, Space PLAY / STOP, Ctrl + Z undo … — with your **KEYBOARD MAP** changes. Click the page first so it has the
  keyboard.

The browser and the unit's own panel work at the same time; several browsers can play at once.

- **What it shows**: everything on the screen. The text uses the browser's own font, so it looks close to the
  unit's but not identical; a plug-in's own graphics show as a grey box.
- **Several browsers** may watch at once (up to 8).
- **Security**: there is no password. Anyone on the same network who knows the address can watch **and play** the
  unit while it is on (load, change and delete things too), so only turn it on on a network you trust.
- **Performance**: the unit sends a frame only when the screen changes, at most FRAME RATE a second. If you hear
  clicks or dropouts with a browser open, lower FRAME RATE or close the page, and tell us (an issue on GitHub, see
  [Limitations](limitations.md)).

The desktop app has the same rows (UTILITY › SYSTEM), then `http://localhost:8080/`: handy for trying it.

## Network audio

The SP-16 can send its audio over the LINK port as uncompressed **24-bit, 44.1 kHz** streams (plain RTP, the
transport AES67 and RAVENNA use): **MAIN** as one stereo stream (the master as MAIN plays it, before the MAIN
OUT volume knob: a line feed), and optionally **every track's output** (after its
FX and fader, as the MIXER hears it) so you can record the tracks separately on a computer. The streams announce
themselves (SAP), so a Linux computer with **PipeWire** gets them as audio sources without setting each one up.

| Row (UTILITY › SYSTEM › NETWORK) | |
|---|---|
| **NETWORK AUDIO** | **OFF** (default) / **ON**. |
| **SEND TO** | The receiving computer's IPv4 address (push to type it). |
| **CHANNELS** | **MAIN** (1 stream, ≈ 2.3 Mbit/s) or **MAIN + TRACKS** (5 streams, ≈ 36 Mbit/s). |
| **STREAM** | `5 STREAMS TO 192.168.1.20:5004  36.1 Mbit/s`; `DROPPED n` if the unit fell behind; `FAILED: …`. |

| Stream (PipeWire source) | Channels | UDP port |
|---|---|---|
| **SP-16 MAIN** | MAIN L, R | 5004 |
| **SP-16 TRACKS 1-4** | 1 L, 1 R, 2 L, 2 R, 3 L, 3 R, 4 L, 4 R | 5006 |
| **SP-16 TRACKS 5-8** | tracks 5–8, the same way | 5008 |
| **SP-16 TRACKS 9-12** | tracks 9–12 | 5010 |
| **SP-16 TRACKS 13-16** | tracks 13–16 | 5012 |

### Receiving with PipeWire (Linux)

1. Find the computer's address: `ip -4 addr` (e.g. `192.168.1.20`). Use a **wired** connection on the computer if
   you can (MAIN + TRACKS is ≈ 36 Mbit/s; Wi-Fi adds dropouts and delay).
2. On the SP-16: UTILITY › SYSTEM › NETWORK › **SEND TO** = that address, **CHANNELS** as you like,
   **NETWORK AUDIO** = ON.
3. On the computer, create `~/.config/pipewire/pipewire.conf.d/sp16-rtp.conf`:

   ```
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

   and restart PipeWire: `systemctl --user restart pipewire`.
4. Within about 5 seconds (the SP-16 announces its streams every 5 s) the sources **SP-16 MAIN**,
   **SP-16 TRACKS 1-4** … appear. Pick them as inputs in your recording software (through PipeWire, or its JACK
   layer: `pw-jack <program>`), connect them with a patchbay (qpwgraph, Helvum), or record from a terminal:
   `pw-record --target "SP-16 MAIN" take.wav` (an 8-channel TRACKS source: add `--channels 8`; some
   `pw-record` versions cannot write 8-channel WAV, use `take.w64` or `--raw`).
5. To **listen** on the computer, connect a source to its speakers, e.g. with a patchbay (qpwgraph, Helvum) or
   `pw-link "SP-16 MAIN:receive_FL" <speaker>:playback_FL` (and FR; `pw-link -i` lists the speakers' ports). In the
   TRACKS sources, `receive_AUX0` / `AUX1` are the first track's L / R, `AUX2` / `AUX3` the second's, and so on.

Notes:
- **`media.class = "Audio/Source"`** makes them inputs (like a microphone) for recording. Without it PipeWire
  treats them as playback streams and plays them on the computer's speakers.
- **`rtp.destination.ip = "0.0.0.0"`** lets each source take the packets from any sender. It is needed with
  PipeWire 1.6 and later: there a source set up from an announcement only accepts packets sent *from* the announced
  address — the computer's own, so everything the SP-16 sends is dropped and the sources record silence. Harmless
  with older versions (checked with 1.0.5 and 1.6.2).
- **`sess.latency.msec`** is the receiving buffer. It should be larger than PipeWire's own buffer (often 1024 samples
  ≈ 21 ms; the log then says "Delay to device … is higher than the target buffer size"): 30 ms is safe. With
  recording software running PipeWire at a small buffer, 10 ms works on a quiet wired network. PipeWire's own
  default is 100 ms.
- **Firewall**: allow UDP **5004–5012** (audio) and **9875** (the announcements) in, e.g.
  `sudo ufw allow 5004:5012/udp` and `sudo ufw allow 9875/udp`.
- **Without the announcements** (or for other receivers): each stream is RTP payload type 96, `L24/44100`,
  2 or 8 channels, 48 frames (≈ 1.09 ms) per packet. PipeWire's `libpipewire-module-rtp-source` with
  `source.ip = "0.0.0.0"`, `source.port = 5004`, `audio.format = "S24BE"`, `audio.rate = 44100`,
  `audio.channels = 2` receives MAIN.

What to expect:
- **Latency**: an estimated 8–15 ms from the SP-16 to the computer's output with the settings above (not yet
  measured on the unit). That is about the same
  as the unit's own analog outputs recorded through an audio interface, as the stream leaves as soon as the engine
  makes the sound.
- **Clock**: the streams run on the SP-16's own clock (no PTP: it is not AES67 in the strict sense). PipeWire
  follows it, adjusting its rate very slightly; you will not hear it, but several devices are not sample-locked.
- **Not on Wi-Fi with multicast**: SEND TO is the computer's own address (only it receives the audio). A multicast
  group address (239.x.x.x) also works, but on a network with Wi-Fi access points multicast at ≈ 36 Mbit/s can
  swamp them — use it on a wired network only.
- **Security**: the audio is not encrypted; anyone on the network path can listen.
- **Start-up options** (the unit's `sp16-tracker.conf`, or the desktop app's command line): `stream_to=<address>`
  turns it on without the rows (`stream_tracks=1` for MAIN + TRACKS), `stream_port=<port>` moves the ports,
  `stream_frames=<n>` sets frames per packet, `stream_sap=0` stops the announcements.

The desktop app has the same rows and sends the same streams (handy for trying the receiving side).
