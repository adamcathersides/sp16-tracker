// NETWORK AUDIO (fork 0.6.0): the RTP / SDP / SAP encoding, and the streamer end to end on loopback — blocks written
// into the engine's StreamTap arrive as RTP packets (L24, continuous sequence numbers and timestamps, MAIN and the
// four track streams on their ports), a gap in the engine's frames restarts the packets with the marker bit.
#include "app/stream/AudioStreamer.h"
#include "app/stream/RtpProtocol.h"
#include "engine/taps/StreamTap.h"

#include <catch_amalgamated.hpp>

#include <arpa/inet.h>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace s = app::stream;

namespace
{
// A UDP socket on 127.0.0.1, any free port.
struct Receiver
{
    int fd = -1;
    std::uint16_t port = 0;
    Receiver()
    {
        fd = ::socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in a {};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a);
        socklen_t n = sizeof a;
        ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &n);
        port = ntohs(a.sin_port);
    }
    explicit Receiver(std::uint16_t p)
    {
        fd = ::socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in a {};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = htons(p);
        port = ::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 ? p : 0;
    }
    ~Receiver() { ::close(fd); }
    // The next packet (empty after `ms` without one).
    std::vector<std::uint8_t> next(int ms = 1000)
    {
        pollfd p {fd, POLLIN, 0};
        if (::poll(&p, 1, ms) <= 0)
            return {};
        std::vector<std::uint8_t> b(2048);
        const auto n = ::recv(fd, b.data(), b.size(), 0);
        b.resize(n > 0 ? static_cast<std::size_t>(n) : 0);
        return b;
    }
};

// Writes `blocks` engine blocks from engine frame `frame`: MAIN L = a ramp of the frame number, MAIN R = −L; track t's
// L = (t + 1) / 32, R = −(t + 1) / 32.
void writeBlocks(engine::StreamTap& tap, std::int64_t frame, int blocks)
{
    for (int k = 0; k < blocks; ++k)
    {
        engine::StreamBlock* b = tap.beginWrite();
        REQUIRE(b != nullptr);
        b->frame = frame + static_cast<std::int64_t>(k) * engine::kBlockFrames;
        b->tracks = tap.wantsTracks();
        for (int i = 0; i < engine::kBlockFrames; ++i)
        {
            const float x = static_cast<float>((b->frame + i) % 1000) / 1000.0f;
            b->ch[0][static_cast<std::size_t>(i)] = x;
            b->ch[1][static_cast<std::size_t>(i)] = -x;
            for (int t = 0; t < engine::kTracks; ++t)
            {
                b->ch[static_cast<std::size_t>(2 + 2 * t)][static_cast<std::size_t>(i)] = static_cast<float>(t + 1) / 32.0f;
                b->ch[static_cast<std::size_t>(3 + 2 * t)][static_cast<std::size_t>(i)] = -static_cast<float>(t + 1) / 32.0f;
            }
        }
        tap.commit();
    }
}

bool waitOn(const engine::StreamTap& tap)
{
    for (int i = 0; i < 200 && ! tap.on(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    return tap.on();
}
} // namespace

TEST_CASE("audio stream: L24 samples, the RTP header", "[stream]")
{
    std::uint8_t b[3];
    s::writeL24(b, 0.0f);
    CHECK((b[0] == 0 && b[1] == 0 && b[2] == 0));
    s::writeL24(b, 1.0f);
    CHECK((b[0] == 0x7f && b[1] == 0xff && b[2] == 0xff));
    s::writeL24(b, -1.0f);
    CHECK((b[0] == 0x80 && b[1] == 0x00 && b[2] == 0x01));
    s::writeL24(b, 2.0f); // clipped
    CHECK(b[0] == 0x7f);
    s::writeL24(b, -0.25f);
    CHECK(s::readL24(b) == Catch::Approx(-0.25f).margin(1e-6));

    std::uint8_t h[12];
    s::writeRtpHeader(h, {true, 0xabcd, 0x01020304, 0xdeadbeef});
    CHECK(h[0] == 0x80);
    CHECK(h[1] == (0x80 | 96));
    s::RtpHeader back;
    int pt = 0;
    REQUIRE(s::readRtpHeader(std::span<const std::uint8_t>(h, 12), back, pt));
    CHECK(pt == 96);
    CHECK(back.marker);
    CHECK(back.sequence == 0xabcd);
    CHECK(back.timestamp == 0x01020304u);
    CHECK(back.ssrc == 0xdeadbeefu);
    CHECK(s::maxFramesPerPacket(8) == 60);
    CHECK(s::maxFramesPerPacket(2) == 240);
}

TEST_CASE("audio stream: the session description and its SAP packet", "[stream]")
{
    s::SessionInfo i;
    i.name = "SP-16 MAIN";
    i.origin = "192.168.1.50";
    i.destination = "192.168.1.20";
    i.port = 5004;
    i.channels = 2;
    i.framesPerPacket = 48;
    i.sessionId = 42;
    i.channelNames = {"FL", "FR"};
    const auto sdp = s::sessionDescription(i);
    CHECK(sdp.find("v=0\r\n") == 0);
    CHECK(sdp.find("o=- 42 1 IN IP4 192.168.1.50\r\n") != std::string::npos);
    CHECK(sdp.find("s=SP-16 MAIN\r\n") != std::string::npos);
    CHECK(sdp.find("c=IN IP4 192.168.1.20\r\n") != std::string::npos); // unicast: no TTL
    CHECK(sdp.find("m=audio 5004 RTP/AVP 96\r\n") != std::string::npos);
    CHECK(sdp.find("a=rtpmap:96 L24/44100/2\r\n") != std::string::npos);
    CHECK(sdp.find("a=ptime:1.088\r\n") != std::string::npos);
    CHECK(sdp.find("i=2 channels: FL, FR\r\n") != std::string::npos);
    CHECK(sdp.find("a=mediaclk:sender\r\n") != std::string::npos); // no PTP: not "direct" (PipeWire 1.6 went silent)
    CHECK(sdp.find("mediaclk:direct") == std::string::npos);
    i.destination = "239.69.1.1";
    i.multicast = true;
    CHECK(s::sessionDescription(i).find("c=IN IP4 239.69.1.1/32\r\n") != std::string::npos);

    const auto p = s::sapPacket({192, 168, 1, 50}, 0x1234, sdp, false);
    REQUIRE(p.size() == 8 + 16 + sdp.size());
    CHECK(p[0] == 0x20);
    CHECK(p[1] == 0);
    CHECK((p[2] == 0x12 && p[3] == 0x34));
    CHECK((p[4] == 192 && p[5] == 168 && p[6] == 1 && p[7] == 50));
    CHECK(std::string(reinterpret_cast<const char*>(p.data() + 8)) == "application/sdp");
    CHECK(std::string(p.begin() + 24, p.end()) == sdp);
    CHECK(s::sapPacket({1, 2, 3, 4}, 1, sdp, true)[0] == 0x24);

    std::array<std::uint8_t, 4> a {};
    CHECK(s::parseIpv4("10.0.0.255", a));
    CHECK(a[3] == 255);
    CHECK_FALSE(s::parseIpv4("10.0.0", a));
    CHECK_FALSE(s::parseIpv4("10.0.0.256", a));
    CHECK_FALSE(s::parseIpv4("10.0.0.1x", a));
    CHECK_FALSE(s::parseIpv4("", a));
}

TEST_CASE("audio stream: the tap writes only while on, counts a full ring", "[stream]")
{
    engine::StreamTap tap;
    CHECK(tap.beginWrite() == nullptr); // off
    CHECK(tap.dropped() == 0);
    tap.setOn(true, false);
    for (std::uint32_t k = 0; k < engine::StreamTap::kCapacity; ++k)
    {
        auto* b = tap.beginWrite();
        REQUIRE(b != nullptr);
        b->frame = k;
        tap.commit();
    }
    CHECK(tap.beginWrite() == nullptr); // full
    CHECK(tap.dropped() == 1);
    REQUIRE(tap.front() != nullptr);
    CHECK(tap.front()->frame == 0);
    tap.pop();
    CHECK(tap.front()->frame == 1);
    tap.clear();
    CHECK(tap.front() == nullptr);
}

TEST_CASE("audio stream: MAIN as RTP on loopback, continuous, a gap marked", "[stream]")
{
    Receiver rx;
    REQUIRE(rx.port != 0);
    engine::StreamTap tap;
    s::AudioStreamer streamer(tap);
    s::AudioStreamer::Options o;
    o.destination = "127.0.0.1";
    o.port = rx.port;
    o.framesPerPacket = 32;
    o.sap = false;
    REQUIRE(streamer.start(o));
    REQUIRE(waitOn(tap));
    writeBlocks(tap, 6400, 4); // 256 frames = 8 packets of 32

    std::vector<std::vector<std::uint8_t>> got;
    for (int k = 0; k < 8; ++k)
        got.push_back(rx.next());
    REQUIRE(got.back().size() == static_cast<std::size_t>(12 + 32 * 2 * 3));
    s::RtpHeader first, h;
    int pt = 0;
    REQUIRE(s::readRtpHeader(got[0], first, pt));
    CHECK(pt == 96);
    CHECK(first.marker); // the stream's first packet
    for (int k = 1; k < 8; ++k)
    {
        REQUIRE(s::readRtpHeader(got[static_cast<std::size_t>(k)], h, pt));
        CHECK_FALSE(h.marker);
        CHECK(h.sequence == static_cast<std::uint16_t>(first.sequence + k));
        CHECK(h.timestamp == first.timestamp + 32u * static_cast<unsigned>(k));
        CHECK(h.ssrc == first.ssrc);
    }
    // The payload: frame f of packet k is engine frame 6400 + 32k + f, interleaved L R.
    const auto& p3 = got[3];
    for (int f = 0; f < 32; ++f)
    {
        const float x = static_cast<float>((6400 + 3 * 32 + f) % 1000) / 1000.0f;
        CHECK(s::readL24(p3.data() + 12 + 6 * f) == Catch::Approx(x).margin(1e-6));
        CHECK(s::readL24(p3.data() + 12 + 6 * f + 3) == Catch::Approx(-x).margin(1e-6));
    }

    // Blocks lost in the engine (the frame jumps): the packets start again from the new frame, marked.
    writeBlocks(tap, 6400 + 256 + 64 * 10, 1);
    const auto after = rx.next();
    REQUIRE(s::readRtpHeader(after, h, pt));
    CHECK(h.marker);
    CHECK(h.sequence == static_cast<std::uint16_t>(first.sequence + 8)); // the sequence goes on
    CHECK(h.timestamp == first.timestamp + 256u + 640u);                 // the timestamp follows the engine's frames
    streamer.stop();
    CHECK_FALSE(tap.on());
    CHECK(streamer.status().packets >= 9);
    CHECK(streamer.status().sendErrors == 0);
}

TEST_CASE("audio stream: MAIN + TRACKS = five streams on their ports", "[stream]")
{
    // Five consecutive even ports that are free (port, + 2, … + 8).
    std::vector<std::unique_ptr<Receiver>> rx;
    std::uint16_t base = 0;
    for (std::uint16_t p = 47000; p < 48000 && base == 0; p += 10)
    {
        rx.clear();
        bool ok = true;
        for (int k = 0; k < 5 && ok; ++k)
        {
            rx.push_back(std::make_unique<Receiver>(static_cast<std::uint16_t>(p + 2 * k)));
            ok = rx.back()->port != 0;
        }
        if (ok)
            base = p;
    }
    REQUIRE(base != 0);
    engine::StreamTap tap;
    s::AudioStreamer streamer(tap);
    s::AudioStreamer::Options o;
    o.destination = "127.0.0.1";
    o.port = base;
    o.tracks = true;
    o.framesPerPacket = 48;
    o.sap = false;
    REQUIRE(streamer.start(o));
    REQUIRE(waitOn(tap));
    CHECK(tap.wantsTracks());
    writeBlocks(tap, 0, 3); // 192 frames = 4 packets of 48 per stream
    const auto main = rx[0]->next();
    CHECK(main.size() == static_cast<std::size_t>(12 + 48 * 2 * 3));
    for (int k = 1; k <= 4; ++k)
    {
        const auto p = rx[static_cast<std::size_t>(k)]->next();
        REQUIRE(p.size() == static_cast<std::size_t>(12 + 48 * 8 * 3));
        // Channel 2c / 2c + 1 of stream k = track 4(k − 1) + c + 1's L / R.
        for (int c = 0; c < 4; ++c)
        {
            const int t = 4 * (k - 1) + c;
            CHECK(s::readL24(p.data() + 12 + 3 * (2 * c)) == Catch::Approx((t + 1) / 32.0f).margin(1e-6));
            CHECK(s::readL24(p.data() + 12 + 3 * (2 * c + 1)) == Catch::Approx(-(t + 1) / 32.0f).margin(1e-6));
        }
    }
    CHECK(streamer.status().streams == 5);
    streamer.stop();
}

TEST_CASE("audio stream: a bad address does not start", "[stream]")
{
    engine::StreamTap tap;
    s::AudioStreamer streamer(tap);
    s::AudioStreamer::Options o;
    o.destination = "not.an.address";
    CHECK_FALSE(streamer.start(o));
    CHECK_FALSE(streamer.running());
    o.destination = "127.0.0.1";
    o.framesPerPacket = 61; // 8 channels × 61 frames do not fit in one packet
    o.tracks = true;
    CHECK_FALSE(streamer.start(o));
}

// By hand (hidden): a 1 kHz sine on MAIN to stream_to (default 127.0.0.1) for stream_seconds (default 20), announced
// by SAP — for checking a real receiver (PipeWire's module-rtp-sap): tests_app "[.pipewire]".
TEST_CASE("audio stream: a sine for a real receiver", "[.pipewire]")
{
    const char* to = std::getenv("STREAM_TO");
    const char* secs = std::getenv("STREAM_SECONDS");
    const char* port = std::getenv("STREAM_PORT");
    const char* name = std::getenv("STREAM_NAME");
    engine::StreamTap tap;
    s::AudioStreamer streamer(tap);
    s::AudioStreamer::Options o;
    o.destination = to != nullptr ? to : "127.0.0.1";
    o.tracks = true;
    if (port != nullptr)
        o.port = static_cast<std::uint16_t>(std::atoi(port));
    if (name != nullptr)
        o.name = name;
    REQUIRE(streamer.start(o));
    REQUIRE(waitOn(tap));
    const double seconds = secs != nullptr ? std::atof(secs) : 20.0;
    const auto t0 = std::chrono::steady_clock::now();
    std::int64_t frame = 0;
    while (std::chrono::steady_clock::now() - t0 < std::chrono::duration<double>(seconds))
    {
        // Real time: as many blocks as 44.1 kHz has produced since the start.
        const auto due = static_cast<std::int64_t>(
            std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 44100.0);
        while (frame + engine::kBlockFrames <= due)
        {
            auto* b = tap.beginWrite();
            if (b == nullptr)
                break;
            b->frame = frame;
            b->tracks = true;
            for (int i = 0; i < engine::kBlockFrames; ++i)
            {
                const auto ph = 2.0 * 3.14159265358979 * 1000.0 * static_cast<double>(frame + i) / 44100.0;
                const auto x = static_cast<float>(0.25 * std::sin(ph));
                for (auto& c : b->ch)
                    c[static_cast<std::size_t>(i)] = 0.0f;
                b->ch[0][static_cast<std::size_t>(i)] = x;
                b->ch[1][static_cast<std::size_t>(i)] = x;
                b->ch[2 + 2 * 5][static_cast<std::size_t>(i)] = x; // track 6 L (stream TRACKS 5-8, channel 2)
            }
            tap.commit();
            frame += engine::kBlockFrames;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    streamer.stop();
}
