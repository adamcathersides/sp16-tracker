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
| **WEB AUDIO** | **ON** (default) / **OFF**: whether browsers may listen to MAIN (below) |
| **WEB** | `http://<address>:8080/`, `OFF`, or `FAILED: …` (e.g. the port is taken); `(1 watching, 1 listening)` |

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

### Listening in the browser

The page can also **play MAIN**, so you hear the SP-16 on the computer, tablet or phone that shows its screen, with
the picture in time with the sound.

1. Click **LISTEN** (top right, beside PANEL). It turns green and reads **STOP**; click it again to stop.
   Browsers only play sound after a click on the page, so it never starts by itself.
2. The slider beside it is the volume (the page remembers it).
3. The status at the top right shows how it is going, e.g. `audio 22+30 ms · 3 drops · picture +55 ms`: the page's
   buffer + the browser's output delay, dropouts so far, and how long the picture waits for its sound (hover over it
   for the long form).

What you hear is **MAIN** as the MAIN outputs play it, before the MAIN OUT knob (as [Network audio](network-audio.md)'s
MAIN), at full quality on the way (16-bit, 44.1 kHz, uncompressed).

- **Delay**: the sound arrives about 50 ms after the SP-16's own outputs on a good connection — the page's buffer
  (it starts at 15 ms, grows after a dropout and shrinks again while the network is calm; the first number) plus
  the browser's own output delay (the second: 10–40 ms on wired speakers, 150 ms and more on Bluetooth headphones). Fine for
  listening and checking a mix; too late to play the pads by ear.
- **In time with the picture**: while listening, the page holds each screen picture back until its sound comes out
  of your speakers (*picture +55 ms*), so the playhead, the waveforms and the meters match what you hear. Touches
  and keys therefore show their result that much later; STOP brings the picture back to immediate.
- **Dropouts**: a short gap of silence where audio arrived too late (*drops*); the buffer then grows a little. Wi-Fi
  causes most of them; a cable on the computer helps.
- **How**: the sound comes over WebRTC (a connection set up through the web display, the audio on its own channel
  that never waits for a late packet). It works on the plain `http://` page; nothing to install. It is encrypted
  (WebRTC always is), the page and the screen are not.
- Up to 4 browsers can listen at once. **WEB AUDIO OFF** in UTILITY stops them and refuses LISTEN.
- The unit only works on it while a browser listens (about a sixth of one of its four processor cores).

## Network audio

The SP-16 can also send MAIN and every track's output to a computer as uncompressed audio over this port: see
[Network audio](network-audio.md).
