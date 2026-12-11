// WEB DISPLAY's wire format (docs/tracker/WEB-DISPLAY.md): the pieces of HTTP / WebSocket (RFC 6455) the server needs
// and the binary encoding of a frame's DrawList. Pure functions (no sockets), message thread or the server's thread.
//
// Frame message (one WebSocket binary message, little-endian):
//   u8 'F', u8 version (1), u16 canvas width, u16 canvas height, u32 command count, then per command:
//   u8 op (0 Fill, 1 Stroke, 2 Text, 3 Image), u8 align (0 Left, 1 Centre, 2 Right), u8 style (TextStyleId), u8 0,
//   f32 x, y, w, h, radius, strokeWidth, u32 argb (0xAARRGGBB), u16 text length, the UTF-8 text bytes.
//   An Image command goes as a Fill of its rect in a neutral grey for now (its pixels: a later version).
#pragma once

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

// The frame message of `list` (appended to `out`, which is cleared first).
void encodeFrame(const deck::render::DrawList& list, int canvasW, int canvasH, std::vector<std::uint8_t>& out);
} // namespace app::web
