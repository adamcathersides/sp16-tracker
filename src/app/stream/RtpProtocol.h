// NETWORK AUDIO's wire format (fork, 0.6.0; app/stream/AudioStreamer): plain RTP (RFC 3550) carrying uncompressed
// 24-bit big-endian PCM (L24, RFC 3190) at the engine's 44.1 kHz, announced with SAP (RFC 2974) + SDP (RFC 4566)
// in the form AES67 / PipeWire's module-rtp-sap read. No PTP: the media clock is the unit's own (receivers follow it
// by adapting their rate, as PipeWire's rtp-source does).
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace app::stream
{
inline constexpr int kRtpHeaderBytes = 12;
inline constexpr int kPayloadType = 96;         // dynamic (the SDP's rtpmap names it)
inline constexpr int kMaxPayloadBytes = 1440;   // stays inside a 1500-byte Ethernet MTU (IPv4 20 + UDP 8 + RTP 12)

struct RtpHeader
{
    bool marker = false;
    std::uint16_t sequence = 0;
    std::uint32_t timestamp = 0; // in frames of the stream's rate
    std::uint32_t ssrc = 0;
};
// The 12-byte header (version 2, no padding / extension / CSRC, payload type kPayloadType).
void writeRtpHeader(std::uint8_t* out, const RtpHeader& h) noexcept;

// One sample as L24: big-endian, two's complement, clipped to ±1.0 (no dither: 24 bits).
inline void writeL24(std::uint8_t* out, float x) noexcept
{
    x = x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x;
    const float scaled = x * 8388607.0f;
    const auto v = static_cast<std::int32_t>(scaled < 0.0f ? scaled - 0.5f : scaled + 0.5f);
    out[0] = static_cast<std::uint8_t>((v >> 16) & 0xff);
    out[1] = static_cast<std::uint8_t>((v >> 8) & 0xff);
    out[2] = static_cast<std::uint8_t>(v & 0xff);
}
// Back (tests, a receiver): the sample a L24 triplet holds, ±1.0.
float readL24(const std::uint8_t* in) noexcept;

// The most frames a packet of `channels` L24 channels carries inside kMaxPayloadBytes.
inline int maxFramesPerPacket(int channels) noexcept { return channels > 0 ? kMaxPayloadBytes / (3 * channels) : 0; }

// One stream's session description.
struct SessionInfo
{
    std::string name;        // s=  ("SP-16 MASTER"); PipeWire names its node after it
    std::string origin;      // o=  the sender's IPv4 address
    std::string destination; // c=  where the packets go (unicast: the receiving computer; multicast: the group)
    bool multicast = false;
    int ttl = 32;            // multicast only
    std::uint16_t port = 5004;
    int channels = 2;
    int rate = 44100;
    int framesPerPacket = 48;
    std::uint64_t sessionId = 0;
    std::uint32_t version = 1;
    std::vector<std::string> channelNames; // i= "8 channels: T1 L, T1 R, …" (empty = none)
};
std::string sessionDescription(const SessionInfo& s);

// A SAP packet (version 1, IPv4 origin, no authentication / encryption / compression) carrying `sdp` as
// application/sdp. deletion = the "session ends" message.
std::vector<std::uint8_t> sapPacket(const std::array<std::uint8_t, 4>& origin, std::uint16_t messageHash,
                                    const std::string& sdp, bool deletion);

// Parsing back (tests): the header of an RTP packet; false when it is not one of ours (too short, version ≠ 2).
bool readRtpHeader(std::span<const std::uint8_t> packet, RtpHeader& h, int& payloadType) noexcept;

// "a.b.c.d" → its octets; false when it is not a dotted IPv4 address.
bool parseIpv4(const std::string& text, std::array<std::uint8_t, 4>& out) noexcept;
inline bool isMulticast(const std::array<std::uint8_t, 4>& a) noexcept { return a[0] >= 224 && a[0] <= 239; }
} // namespace app::stream
