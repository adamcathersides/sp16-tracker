// WEB DISPLAY's wire format (docs/tracker/WEB-DISPLAY.md): the pieces of HTTP / WebSocket (RFC 6455) the server needs
// and the binary encoding of a frame's DrawList. Pure functions (no sockets), message thread or the server's thread.
//
// Frame message (one WebSocket binary message, little-endian):
//   u8 'F', u8 version (2), u16 canvas width, u16 canvas height, u32 command count, i64 the engine frame the picture
//   shows (its heard playhead; −1 = unknown: 0.7.0, for the browser audio's sync), then per command:
//   u8 op (0 Fill, 1 Stroke, 2 Text, 3 Image), u8 align (0 Left, 1 Centre, 2 Right), u8 style (TextStyleId), u8 0,
//   f32 x, y, w, h, radius, strokeWidth, u32 argb (0xAARRGGBB), u16 text length, the UTF-8 text bytes.
//   An Image command goes as a Fill of its rect in a neutral grey for now (its pixels: a later version).
#pragma once

#include "deck/hal/Controls.h"
#include "deck/render/DrawList.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace app::web
{
// SHA-1 of `data` (RFC 3174; only for the WebSocket handshake).
std::array<std::uint8_t, 20> sha1(std::string_view data);
std::string base64(const std::uint8_t* data, std::size_t size);
// Sec-WebSocket-Accept for a client's Sec-WebSocket-Key.
std::string acceptKey(std::string_view clientKey);

// An HTTP request's head (up to the blank line).
struct Request
{
    std::string method, path;
    std::string upgrade;      // Upgrade: header (lower case)
    std::string websocketKey; // Sec-WebSocket-Key: header
};
// The request in `head` (the bytes up to and including "\r\n\r\n"); nullopt when it is not one.
std::optional<Request> parseRequest(std::string_view head);

// HTTP responses.
std::string httpResponse(int status, std::string_view reason, std::string_view contentType, std::string_view body);
std::string upgradeResponse(std::string_view clientKey);

// A WebSocket message's header from the server (FIN, not masked). opcode 1 text, 2 binary, 8 close, 10 pong.
std::vector<std::uint8_t> frameHeader(std::uint8_t opcode, std::size_t payloadSize);

// A client's message, unmasked (clients always mask). Returns the bytes it used from `in` (0: incomplete); `opcode`
// and `payload` are set when a whole message was there. -1: a protocol error (close the connection).
long readClientFrame(const std::uint8_t* in, std::size_t size, std::uint8_t& opcode, std::vector<std::uint8_t>& payload);

// The frame message of `list` (appended to `out`, which is cleared first). heardFrame: the engine frame being heard
// when the GUI built it (−1 = unknown).
void encodeFrame(const deck::render::DrawList& list, int canvasW, int canvasH, std::vector<std::uint8_t>& out,
                 std::int64_t heardFrame = -1);
inline constexpr std::size_t kFrameHeaderBytes = 18;

// Browser audio (0.7.0, WebRtcAudio.h): one data-channel message, little-endian:
//   u8 'A', u8 version (1), u16 frame count n, u32 sequence number, i64 the engine frame of the first sample,
//   then n frames of s16 left, s16 right (MAIN at 44.1 kHz).
inline constexpr std::size_t kAudioHeaderBytes = 16;
void encodeAudio(std::uint32_t sequence, std::int64_t engineFrame, const float* left, const float* right, int frames,
                 std::vector<std::uint8_t>& out);
struct AudioMessage
{
    std::uint32_t sequence = 0;
    std::int64_t engineFrame = 0;
    int frames = 0;
    const std::uint8_t* pcm = nullptr; // frames × 2 s16 (little-endian, interleaved)
};
// false: not an audio message (too short, wrong tag / version, the size does not match the frame count).
bool decodeAudio(const std::uint8_t* data, std::size_t size, AudioMessage& out) noexcept;

// Browser audio's signalling over the web display's WebSocket (text messages starting "rtc "; they are not input
// lines): page → unit "rtc listen", "rtc answer\n<SDP>", "rtc stop", "rtc stats <text>"; unit → page
// "rtc offer\n<SDP>", "rtc off <reason>" (WEB AUDIO is off, too many listeners, it failed).
inline bool isSignal(std::string_view message) noexcept { return message.rfind("rtc ", 0) == 0; }

// Input (0.2.0, Developer 2026-12-12: "full editing on the web gui"): the browser sends text messages, one event per
// line —
//   p <control> <value>    press (a pad's velocity 1–127; keys 0)       r <control>      release
//   t <control> <detents>  turn an encoder (knobs, SELECT)              v <control> <n>  an absolute value
//   d|m|u <x> <y>          touch down / move / up at canvas lpx (0–1280 × 0–768)
//   k <code> <mods> <down> <repeat>  a computer key (deck keyboard/KeyMap.h codes and modifier bits; code 0 = only the
//                          modifiers changed): the app's key map turns it into controls (0.2.2: KEYBOARD MAP applies)
//   x                      let go of every key (the page lost the focus)
// <control> = the SP-16 control's name (deck/boards/sp16/Controls.h: pad.1, step.3, enc.1, sel, sel.push, shift …).
struct WebInput
{
    enum class Kind : std::uint8_t { Control, Touch, Key, ReleaseKeys } kind = Kind::Control;
    hal::ControlEvent control {};
    char touch = 'd'; // d, m, u
    int x = 0, y = 0; // canvas lpx
    int code = 0;     // Key: the key map's code (0 = modifiers only)
    unsigned mods = 0;
    bool down = false, repeat = false;
};
// One line; false = not an input line (unknown control, bad numbers): ignored.
bool parseInput(std::string_view line, WebInput& out);
} // namespace app::web
