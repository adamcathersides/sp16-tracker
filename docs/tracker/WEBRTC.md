# WebRTC audio for the web display — spike results and plan

Status: 2026-12-13 — spike done (tools/webrtc-spike/, removed 0.8.0 — see commit 7261266b), then **integrated (0.7.0, branch `spike/webrtc`)** and tried on
the unit by Developer: "clean", "seems in sync"; Chrome on Wi-Fi: buffer 22 ms, output 30 ms, 3 dropouts.

## Goal

Hear the SP-16's MAIN in the browser that shows the web display, with low latency and in sync with the picture.
Browsers cannot receive plain UDP / RTP, so the choices are a WebSocket (TCP: head-of-line blocking, ≈ 50–100 ms)
or WebRTC (UDP underneath). WebRTC audio *tracks* only carry Opus or telephone codecs, so the plan uses a WebRTC
**data channel, unreliable and unordered** (effectively UDP into the page) carrying our own PCM, played by an
AudioWorklet with our own jitter buffer, stamped with engine frames for picture sync.

## The stack

- **libdatachannel v0.24.9** (MPL-2.0): ICE (libjuice, MPL-2.0), DTLS, SCTP (usrsctp, BSD-3), data channels only
  (`NO_MEDIA=ON`). C++17.
- **mbedTLS 3.6.8 LTS** (Apache-2.0) for DTLS, with two settings:
  - `MBEDTLS_SSL_DTLS_SRTP` on (libdatachannel's mbedTLS backend does not compile without it);
  - `MBEDTLS_PLATFORM_DEV_RANDOM "/dev/urandom"`: the unit's kernel (3.0) has no `getrandom()`, so mbedTLS falls
    back to `/dev/random`, which blocks there (≈ 8 bytes per 0.5 s, entropy_avail ≈ 25): **seeding took 8.9 s and
    a connection ≈ 44 s**. With urandom: seeding 1 ms, the P-256 key 3 ms.
- Encryption is mandatory in browsers (DTLS for data channels); no unencrypted mode exists. The certificate is
  self-signed, made at start; its fingerprint travels in the SDP, so there are no browser warnings.
- Licences combine with the AGPL (MPL-2.0 file-level copyleft, BSD, Apache-2.0).

## Spike results

Spike: a server (libdatachannel's own WebSocket server for the offer / answer) streaming a 1 kHz tone as PCM16
stereo, 44.1 kHz, 128 frames (2.9 ms) per message on an unreliable unordered channel; a page (served over plain
`http://`) answering, measuring arrival jitter and playing through an AudioWorklet with a 15 ms buffer.

| | Desktop ↔ desktop | **Unit (wired) → laptop (Wi-Fi), headless Chrome** |
|---|---|---|
| Connects from a plain `http://` page | yes | yes |
| Messages / lost / reordered | 7218 / 0 / 0 | 16156 / 0 / 0 (≈ 47 s) |
| Arrival jitter p50 / p99 / max | 0.4 / 0.8 / 1.2 ms | 0.7 / 2.5–3.5 / 5–17 ms |
| Audio, 15 ms buffer | 0 underruns | 0 underruns |
| CPU on the unit | — | **≈ 11 % of one core** (344 messages/s, the tone computed with double `sin()`) |
| Memory / threads | — | 1.9 MB RSS, 11 threads |
| Binary | 3.9 MB (x86) | **2.0 MB stripped** (static mbedTLS + libdatachannel + libstdc++); glibc ≤ 2.13, softfp: ok |

Found on the unit:
- **No IPv6** in its kernel (`CONFIG_IPV6` not set): libdatachannel's TCP server picks IPv6 first and failed
  ("TCP server socket creation failed") — bind `0.0.0.0`. (In the app the signalling uses our own WebServer.)
- **Keep the DataChannel's shared_ptr**: libdatachannel holds channels weakly; a dropped one never opens.
- The blocking `/dev/random` above.

Headless Chrome reported an audio output latency of 48–72 ms (its own device path); real browsers on wired speakers
are usually lower — the page should read `AudioContext.outputLatency` and include it in the sync.

## Integration (0.7.0) — as built

- third_party/mbedtls (our CMake: library/*.c, `MBEDTLS_USER_CONFIG_FILE` = sp16/sp16_mbedtls_config.h) and
  third_party/libdatachannel (its CMake; `MbedTLS::MbedTLS` = our target; NO_MEDIA, NO_WEBSOCKET; `-w`; its
  include dirs SYSTEM for our -Werror code). Option APP_WEBRTC (ON). Unit binary +1.36 MB.
- Engine::browserTap (a second StreamTap, MAIN only). app/web/WebRtcAudio (SignalSink of WebServer: "rtc listen /
  answer / stop / stats"; unit offers; one unreliable unordered channel per browser, max 4; 256-frame PCM16
  messages with the engine frame; a sender thread polling the tap every 2 ms). WebServer: client ids, sendText,
  frames v2 with the heard engine frame (GuiHost: blocks × 64 − leadFrames). UTILITY › SYSTEM › NETWORK › WEB AUDIO.
- Page: **no AudioWorklet** — browsers offer it only on secure pages (https / localhost); the unit's page is plain
  http. Instead each block is an AudioBuffer started at an exact audio-clock time (lead 15 ms, +10 ms after a
  dropout, −2 ms per calm 10 s, 8–200 ms; drift by a playbackRate trim ±0.2 %); heardNow() from
  getOutputTimestamp(); screen frames wait until heardNow ≥ their heard frame (≤ 1 s).
- Measured on the unit (pattern playing, web display open): app 133 % → 150 % of a core while one browser listens
  (≈ 17 %). Room to save: wake the sender every 5 ms; bigger messages.
- The desktop app on this laptop is a poor audio source (≈ 1500 xruns in 40 s on PipeWire): use the hidden test
  tests_app "[.webaudio-live]" (a real-time sine through the real server) to check the page.

## Plan (integration, as first written)

1. **Vendor** mbedTLS (pruned: library + include, the two settings in a config header of ours) and libdatachannel
   (+ libjuice, usrsctp, plog) under `third_party/`, built without the app's warning flags; a CMake option
   `APP_WEBRTC` (on for the unit and desktop). Check the unit binary's size and start-up.
2. **Signalling over the web display's WebSocket** (new text lines: `rtc-offer` / `rtc-answer`), the unit offers
   one data channel `audio` (unordered, maxRetransmits 0) per browser that presses LISTEN.
3. **Audio**: MAIN from the engine's StreamTap (a second consumer, or the web server reading its own tap), PCM16
   stereo, **256 frames per message** (the unit's period: half the messages of the spike), each with the engine
   frame of its first sample. Expect ≈ 4–6 % of a core (to measure).
4. **Page**: LISTEN button (autoplay rule), volume, an AudioWorklet player with an adaptive jitter buffer (start
   ≈ 15 ms, grow after an underrun, shrink while calm), drift handling (drop / repeat a frame), a readout (buffer,
   underruns, latency).
5. **Sync**: screen frames carry the engine frame they show (the heard playhead); the page knows which engine frame
   its speaker plays (buffer + `outputLatency`) and holds frames back only by the difference above ≈ 20 ms.
6. **Fallback**: if WebRTC does not connect, audio over the WebSocket (bigger buffer), or no audio.
7. Later / optional: screen frames on an unreliable data channel.
8. Tests: the PCM framing and jitter buffer logic in unit tests; an end-to-end with headless Chrome (desktop app);
   manual; measured latency and CPU on the unit.

The spike's sources (server, page, unit build script) are in commit 7261266b; removed from the tree in 0.8.0.
