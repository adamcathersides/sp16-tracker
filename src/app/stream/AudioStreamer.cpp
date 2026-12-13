#include "app/stream/AudioStreamer.h"

#include "app/stream/RtpProtocol.h"
#include "deck/base/Log.h"
#include "deck/os/Socket.h"
#include "deck/os/Time.h"
#include "engine/taps/StreamTap.h"

#include <chrono>
#include <cstring>
#include <netinet/in.h> // lint-ok: IP_TOS / IP_MULTICAST_TTL on deck's UDP socket (its os layer has no such call)
#include <sys/socket.h> // lint-ok: setsockopt
#include <vector>

namespace app::stream
{
namespace
{
namespace os = deck::base::os;

// One RTP stream: `channels` engine channels from `first` (StreamBlock::ch), its packet being filled.
struct Stream
{
    int first = 0, channels = 2;
    std::uint16_t port = 0;
    std::uint16_t sequence = 0;
    std::uint32_t ssrc = 0;
    std::vector<std::uint8_t> packet;
    SessionInfo info;
    std::string sdp;
    std::uint16_t hash = 0;
};

std::uint32_t mix32(std::uint64_t x) noexcept // splitmix64's finaliser, folded
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return static_cast<std::uint32_t>(x ^ (x >> 32));
}

// The address the receiving end reaches this sender at: the interface on the destination's subnet, else the first
// one that is up — a link-local 169.254.x.x one (the boot menu's eth0:16 alias) only when there is nothing else, as
// the DHCP address may not be there yet when the streams start (loopback for a loopback destination).
std::array<std::uint8_t, 4> pickOrigin(const std::array<std::uint8_t, 4>& dest)
{
    if (dest[0] == 127)
        return {127, 0, 0, 1};
    std::array<std::uint8_t, 4> first {}, linkLocal {};
    bool haveFirst = false, haveLinkLocal = false;
    for (const auto& i : os::networkInterfaces())
    {
        if (! i.up || i.loopback || i.address == os::Ipv4::any())
            continue;
        bool same = true;
        for (std::size_t k = 0; k < 4; ++k)
            same = same && (i.address.octets[k] & i.netmask.octets[k]) == (dest[k] & i.netmask.octets[k]);
        if (same && ! isMulticast(dest))
            return i.address.octets;
        if (i.address.octets[0] == 169 && i.address.octets[1] == 254)
        {
            if (! haveLinkLocal)
                linkLocal = i.address.octets;
            haveLinkLocal = true;
        }
        else if (! haveFirst)
        {
            first = i.address.octets;
            haveFirst = true;
        }
    }
    return haveFirst ? first : haveLinkLocal ? linkLocal : std::array<std::uint8_t, 4> {127, 0, 0, 1};
}

std::string dotted(const std::array<std::uint8_t, 4>& a)
{
    return std::to_string(a[0]) + "." + std::to_string(a[1]) + "." + std::to_string(a[2]) + "." + std::to_string(a[3]);
}

struct Runtime
{
    os::Ipv4 destination;
    std::vector<Stream> streams;
};
} // namespace

AudioStreamer::~AudioStreamer() { stop(); }

base::Result<void> AudioStreamer::start(const Options& o)
{
    using R = base::Result<void>;
    stop();
    std::array<std::uint8_t, 4> dest {};
    if (! parseIpv4(o.destination, dest) || dest[0] == 0)
        return R::failure("NETWORK AUDIO: SEND TO is not an address", o.destination);
    if (o.framesPerPacket < 8 || o.framesPerPacket > maxFramesPerPacket(2 * kTracksPerStream))
        return R::failure("NETWORK AUDIO: frames per packet out of range", std::to_string(o.framesPerPacket));
    auto bound = os::UdpSocket::bind(os::Ipv4::any(), 0, false);
    if (! bound)
        return R::failure("NETWORK AUDIO: no socket", bound.error().message);
    socket_ = std::move(bound.value());
    {
        const int fd = socket_.nativeHandle();
        const int tos = 0xb8; // DSCP EF (46), as AES67 marks its media
        ::setsockopt(fd, IPPROTO_IP, IP_TOS, &tos, sizeof tos);                     // lint-ok: see the include
        const auto ttl = static_cast<unsigned char>(o.ttl);
        ::setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);           // lint-ok: see the include
        const unsigned char loopback = 1;                                           // a receiver on this machine
        ::setsockopt(fd, IPPROTO_IP, IP_MULTICAST_LOOP, &loopback, sizeof loopback); // lint-ok: see the include
    }
    options_ = o;
    stopping_.store(false);
    packets_ = bytes_ = sendErrors_ = 0;
    droppedAtStart_ = tap_.dropped();
    tap_.setOn(false, false);
    tap_.clear();
    streams_ = 1 + (o.tracks ? kTrackStreams : 0);
    thread_ = std::thread([this] { loop(); });
    return {};
}

void AudioStreamer::stop() noexcept
{
    if (! thread_.joinable())
        return;
    stopping_.store(true);
    thread_.join();
    tap_.setOn(false, false);
    socket_ = {};
    streams_ = 0;
}

AudioStreamer::Status AudioStreamer::status() const
{
    Status s;
    s.on = running();
    s.streams = streams_;
    s.packets = packets_.load(std::memory_order_relaxed);
    s.bytes = bytes_.load(std::memory_order_relaxed);
    s.sendErrors = sendErrors_.load(std::memory_order_relaxed);
    s.dropped = tap_.dropped() - droppedAtStart_;
    return s;
}

void AudioStreamer::loop()
{
    const Options o = options_;
    Runtime rt;
    std::array<std::uint8_t, 4> dest {};
    parseIpv4(o.destination, dest);
    rt.destination.octets = dest;
    std::array<std::uint8_t, 4> origin {};
    if (o.origin.empty() || ! parseIpv4(o.origin, origin))
        origin = pickOrigin(dest);
    auto& socket = socket_;

    // The streams and their session descriptions.
    const auto seed = static_cast<std::uint64_t>(os::monotonicNs());
    const std::uint64_t sessionBase = 0x5016000000000000ULL ^ (static_cast<std::uint64_t>(mix32(seed)) << 8);
    const auto addStream = [&](int first, int channels, int index, std::string name,
                               std::vector<std::string> channelNames) {
        Stream s;
        s.first = first;
        s.channels = channels;
        s.port = static_cast<std::uint16_t>(o.port + 2 * index);
        s.sequence = static_cast<std::uint16_t>(mix32(seed + 7u * static_cast<unsigned>(index)));
        s.ssrc = mix32(seed ^ (0x1000u + static_cast<unsigned>(index)));
        s.packet.assign(static_cast<std::size_t>(kRtpHeaderBytes + 3 * channels * o.framesPerPacket), 0);
        SessionInfo info;
        info.name = std::move(name);
        info.origin = dotted(origin);
        info.destination = o.destination;
        info.multicast = isMulticast(dest);
        info.ttl = o.ttl;
        info.port = s.port;
        info.channels = channels;
        info.rate = 44100;
        info.framesPerPacket = o.framesPerPacket;
        info.sessionId = sessionBase + static_cast<std::uint64_t>(index);
        info.channelNames = std::move(channelNames);
        s.sdp = sessionDescription(info);
        s.hash = static_cast<std::uint16_t>(mix32(info.sessionId));
        s.info = std::move(info);
        rt.streams.push_back(std::move(s));
    };
    addStream(0, 2, 0, o.name + " MAIN", {"FL", "FR"});
    if (o.tracks)
        for (int k = 0; k < kTrackStreams; ++k)
        {
            const int t0 = k * kTracksPerStream + 1;
            std::vector<std::string> names;
            for (int c = 0; c < 2 * kTracksPerStream; ++c)
                names.push_back("AUX" + std::to_string(c));
            addStream(2 + 2 * kTracksPerStream * k, 2 * kTracksPerStream, k + 1,
                      o.name + " TRACKS " + std::to_string(t0) + "-" + std::to_string(t0 + kTracksPerStream - 1),
                      std::move(names));
        }

    const auto sendSap = [&](bool deletion) {
        // The sender's address may have changed (a DHCP lease after the start): announce the new one (a new version).
        if (! deletion && o.origin.empty())
            if (const auto now = pickOrigin(dest); now != origin)
            {
                DECK_LOG_INFO("stream", "NETWORK AUDIO: announced from %s now", dotted(now).c_str());
                origin = now;
                for (auto& s : rt.streams)
                {
                    s.info.origin = dotted(origin);
                    ++s.info.version;
                    s.sdp = sessionDescription(s.info);
                }
            }
        for (const auto& s : rt.streams)
        {
            const auto p = sapPacket(origin, s.hash, s.sdp, deletion);
            for (const char* group : kSapGroups)
            {
                os::Ipv4 g;
                std::array<std::uint8_t, 4> a {};
                parseIpv4(group, a);
                g.octets = a;
                socket.sendTo(g, static_cast<std::uint16_t>(kSapPort),
                                 std::span(reinterpret_cast<const std::byte*>(p.data()), p.size()));
            }
        }
    };

    DECK_LOG_INFO("stream", "NETWORK AUDIO: %d stream(s) to %s:%u from %s, %d frames per packet",
                  static_cast<int>(rt.streams.size()), o.destination.c_str(), static_cast<unsigned>(o.port),
                  dotted(origin).c_str(), o.framesPerPacket);
    tap_.setOn(true, o.tracks);

    const std::uint32_t tsBase = mix32(seed ^ 0x7473u);
    const int perPacket = o.framesPerPacket;
    std::int64_t expected = -1; // the engine frame the next block should start at
    std::int64_t packetFrame = 0;
    int fill = 0;
    bool marker = true;
    std::int64_t nextSapNs = 0;
    while (! stopping_.load(std::memory_order_relaxed))
    {
        while (const engine::StreamBlock* b = tap_.front())
        {
            if (expected >= 0 && b->frame != expected) // a gap (blocks dropped): start the packets again from here
            {
                fill = 0;
                marker = true;
            }
            for (int i = 0; i < engine::kBlockFrames; ++i)
            {
                if (fill == 0)
                    packetFrame = b->frame + i;
                for (auto& s : rt.streams)
                {
                    std::uint8_t* out = s.packet.data() + kRtpHeaderBytes + 3 * s.channels * fill;
                    const bool silent = s.first >= 2 && ! b->tracks;
                    for (int c = 0; c < s.channels; ++c)
                        writeL24(out + 3 * c, silent ? 0.0f : b->ch[static_cast<std::size_t>(s.first + c)][i]);
                }
                if (++fill < perPacket)
                    continue;
                fill = 0;
                for (auto& s : rt.streams)
                {
                    RtpHeader h;
                    h.marker = marker;
                    h.sequence = s.sequence++;
                    h.timestamp = tsBase + static_cast<std::uint32_t>(packetFrame);
                    h.ssrc = s.ssrc;
                    writeRtpHeader(s.packet.data(), h);
                    if (socket.sendTo(rt.destination, s.port,
                                         std::span(reinterpret_cast<const std::byte*>(s.packet.data()),
                                                   s.packet.size())))
                    {
                        packets_.fetch_add(1, std::memory_order_relaxed);
                        bytes_.fetch_add(s.packet.size(), std::memory_order_relaxed);
                    }
                    else
                        sendErrors_.fetch_add(1, std::memory_order_relaxed);
                }
                marker = false;
            }
            expected = b->frame + engine::kBlockFrames;
            tap_.pop();
        }
        const auto now = os::monotonicNs();
        if (o.sap && now >= nextSapNs)
        {
            sendSap(false);
            nextSapNs = now + 5'000'000'000LL;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    tap_.setOn(false, false);
    if (o.sap)
        sendSap(true);
    DECK_LOG_INFO("stream", "NETWORK AUDIO off");
}
} // namespace app::stream
