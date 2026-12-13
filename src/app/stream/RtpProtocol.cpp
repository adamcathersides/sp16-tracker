#include "app/stream/RtpProtocol.h"

#include <cstdio>
#include <cstdlib>

namespace app::stream
{
void writeRtpHeader(std::uint8_t* out, const RtpHeader& h) noexcept
{
    out[0] = 0x80; // V = 2
    out[1] = static_cast<std::uint8_t>((h.marker ? 0x80 : 0) | (kPayloadType & 0x7f));
    out[2] = static_cast<std::uint8_t>(h.sequence >> 8);
    out[3] = static_cast<std::uint8_t>(h.sequence & 0xff);
    for (int i = 0; i < 4; ++i)
    {
        out[4 + i] = static_cast<std::uint8_t>((h.timestamp >> (24 - 8 * i)) & 0xff);
        out[8 + i] = static_cast<std::uint8_t>((h.ssrc >> (24 - 8 * i)) & 0xff);
    }
}

float readL24(const std::uint8_t* in) noexcept
{
    std::int32_t v = (static_cast<std::int32_t>(in[0]) << 16) | (static_cast<std::int32_t>(in[1]) << 8) | in[2];
    if ((v & 0x800000) != 0)
        v -= 0x1000000;
    return static_cast<float>(v) / 8388607.0f;
}

bool readRtpHeader(std::span<const std::uint8_t> p, RtpHeader& h, int& payloadType) noexcept
{
    if (p.size() < static_cast<std::size_t>(kRtpHeaderBytes) || (p[0] >> 6) != 2)
        return false;
    h.marker = (p[1] & 0x80) != 0;
    payloadType = p[1] & 0x7f;
    h.sequence = static_cast<std::uint16_t>((p[2] << 8) | p[3]);
    h.timestamp = 0;
    h.ssrc = 0;
    for (int i = 0; i < 4; ++i)
    {
        h.timestamp = (h.timestamp << 8) | p[4 + static_cast<std::size_t>(i)];
        h.ssrc = (h.ssrc << 8) | p[8 + static_cast<std::size_t>(i)];
    }
    return true;
}

std::string sessionDescription(const SessionInfo& s)
{
    char ptime[32];
    std::snprintf(ptime, sizeof ptime, "%.3f", 1000.0 * s.framesPerPacket / s.rate);
    std::string d;
    d += "v=0\r\n";
    d += "o=- " + std::to_string(s.sessionId) + " " + std::to_string(s.version) + " IN IP4 " + s.origin + "\r\n";
    d += "s=" + s.name + "\r\n";
    d += "c=IN IP4 " + s.destination + (s.multicast ? "/" + std::to_string(s.ttl) : std::string()) + "\r\n";
    d += "t=0 0\r\n";
    d += "a=recvonly\r\n";
    d += "m=audio " + std::to_string(s.port) + " RTP/AVP " + std::to_string(kPayloadType) + "\r\n";
    if (! s.channelNames.empty())
    {
        d += "i=" + std::to_string(s.channels) + " channels: ";
        for (std::size_t i = 0; i < s.channelNames.size(); ++i)
            d += (i > 0 ? ", " : "") + s.channelNames[i];
        d += "\r\n";
    }
    d += "a=rtpmap:" + std::to_string(kPayloadType) + " L24/" + std::to_string(s.rate) + "/" +
         std::to_string(s.channels) + "\r\n";
    d += std::string("a=ptime:") + ptime + "\r\n";
    d += "a=framecount:" + std::to_string(s.framesPerPacket) + "\r\n";
    // The media clock is the sender's own (no PTP). Not "direct=0": newer PipeWire (1.6) then places packets by the
    // reference clock's absolute time, and with our free-running timestamps every packet missed its buffer (silence).
    d += "a=mediaclk:sender\r\n";
    return d;
}

std::vector<std::uint8_t> sapPacket(const std::array<std::uint8_t, 4>& origin, std::uint16_t messageHash,
                                    const std::string& sdp, bool deletion)
{
    static constexpr char kType[] = "application/sdp"; // with its terminating zero
    std::vector<std::uint8_t> p;
    p.reserve(8 + sizeof kType + sdp.size());
    p.push_back(static_cast<std::uint8_t>(0x20 | (deletion ? 0x04 : 0))); // V = 1, IPv4, announce / delete
    p.push_back(0);                                                       // no authentication data
    p.push_back(static_cast<std::uint8_t>(messageHash >> 8));
    p.push_back(static_cast<std::uint8_t>(messageHash & 0xff));
    p.insert(p.end(), origin.begin(), origin.end());
    p.insert(p.end(), kType, kType + sizeof kType);
    p.insert(p.end(), sdp.begin(), sdp.end());
    return p;
}

bool parseIpv4(const std::string& text, std::array<std::uint8_t, 4>& out) noexcept
{
    const char* c = text.c_str();
    for (int i = 0; i < 4; ++i)
    {
        if (*c < '0' || *c > '9')
            return false;
        char* end = nullptr;
        const long v = std::strtol(c, &end, 10);
        if (v < 0 || v > 255 || end - c > 3)
            return false;
        out[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v);
        c = end;
        if (i < 3)
        {
            if (*c != '.')
                return false;
            ++c;
        }
    }
    return *c == '\0';
}
} // namespace app::stream
