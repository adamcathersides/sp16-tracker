// WEB AUDIO (0.7.0): the browser audio message's encoding, and WebRtcAudio end to end without a browser — a
// libdatachannel peer in the test plays the page: "rtc listen" → the unit's offer → its answer → the data channel
// opens → engine blocks written into the browser tap arrive as audio messages (MAIN only, stamped with their engine
// frames, 256 frames each); "rtc stop" / the browser going closes it and turns the tap off.
#include "app/web/WebProtocol.h"
#include "app/web/WebRtcAudio.h"
#include "engine/taps/StreamTap.h"

#include <catch_amalgamated.hpp>

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if APP_WEBRTC
#include <rtc/rtc.hpp> // lint-ok: libdatachannel (WebRTC, third_party/libdatachannel), not an OS header
#endif

namespace w = app::web;

TEST_CASE("web audio: the audio message round trip", "[webaudio]")
{
    std::vector<float> l(256), r(256);
    for (int i = 0; i < 256; ++i)
    {
        l[static_cast<std::size_t>(i)] = static_cast<float>(i) / 256.0f;
        r[static_cast<std::size_t>(i)] = -static_cast<float>(i) / 512.0f;
    }
    l[3] = 4.0f; // clipped
    std::vector<std::uint8_t> m;
    w::encodeAudio(7, 0x100000123LL, l.data(), r.data(), 256, m);
    REQUIRE(m.size() == w::kAudioHeaderBytes + 256 * 4);
    w::AudioMessage a;
    REQUIRE(w::decodeAudio(m.data(), m.size(), a));
    CHECK(a.sequence == 7u);
    CHECK(a.engineFrame == 0x100000123LL);
    CHECK(a.frames == 256);
    std::int16_t s[2];
    std::memcpy(s, a.pcm + 4 * 100, 4);
    CHECK(s[0] == static_cast<std::int16_t>(std::lround(100.0 / 256.0 * 32767.0)));
    CHECK(s[1] == static_cast<std::int16_t>(std::lround(-100.0 / 512.0 * 32767.0)));
    std::memcpy(s, a.pcm + 4 * 3, 4);
    CHECK(s[0] == 32767);
    CHECK_FALSE(w::decodeAudio(m.data(), m.size() - 1, a)); // the size does not match the frame count
    m[0] = 'F';
    CHECK_FALSE(w::decodeAudio(m.data(), m.size(), a));
    CHECK(w::isSignal("rtc listen"));
    CHECK_FALSE(w::isSignal("p step.3"));
}

#if APP_WEBRTC
namespace
{
// The page's side of the signalling, in the test.
struct Browser
{
    std::mutex m;
    std::condition_variable cv;
    std::string offer, off;
    std::vector<std::vector<std::uint8_t>> audio;
    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::DataChannel> dc;
    std::string answer;
    bool open = false;

    template <typename Pred>
    bool waitFor(Pred p, int ms = 5000)
    {
        std::unique_lock<std::mutex> lock(m);
        return cv.wait_for(lock, std::chrono::milliseconds(ms), p);
    }
};

void writeBlocks(engine::StreamTap& tap, std::int64_t frame, int blocks)
{
    for (int k = 0; k < blocks; ++k)
    {
        engine::StreamBlock* b = tap.beginWrite();
        REQUIRE(b != nullptr);
        b->frame = frame + static_cast<std::int64_t>(k) * engine::kBlockFrames;
        b->tracks = false;
        for (int i = 0; i < engine::kBlockFrames; ++i)
        {
            const auto x = static_cast<float>((b->frame + i) % 1000) / 2000.0f;
            b->ch[0][static_cast<std::size_t>(i)] = x;
            b->ch[1][static_cast<std::size_t>(i)] = -x;
        }
        tap.commit();
    }
}
} // namespace

TEST_CASE("web audio: a WebRTC peer gets MAIN as stamped audio messages (no browser)", "[webaudio]")
{
    engine::StreamTap tap;
    Browser br;
    std::uint64_t to = 0;
    auto audio = std::make_unique<w::WebRtcAudio>(tap, [&](std::uint64_t client, std::string text) {
        std::lock_guard<std::mutex> lock(br.m);
        to = client;
        if (text.rfind("rtc offer\n", 0) == 0)
            br.offer = text.substr(10);
        else
            br.off = text;
        br.cv.notify_all();
    });
    constexpr std::uint64_t kClient = 42;
    audio->onSignal(kClient, "rtc listen");
    REQUIRE(br.waitFor([&] { return ! br.offer.empty() || ! br.off.empty(); }));
    REQUIRE(br.off.empty());
    CHECK(to == kClient);
    CHECK(br.offer.find("webrtc-datachannel") != std::string::npos);

    // The page: answer the offer, take the data channel.
    br.pc = std::make_shared<rtc::PeerConnection>(rtc::Configuration {});
    br.pc->onGatheringStateChange([&](rtc::PeerConnection::GatheringState g) {
        if (g != rtc::PeerConnection::GatheringState::Complete)
            return;
        std::lock_guard<std::mutex> lock(br.m);
        br.answer = std::string(*br.pc->localDescription());
        br.cv.notify_all();
    });
    br.pc->onDataChannel([&](std::shared_ptr<rtc::DataChannel> dc) {
        dc->onOpen([&] {
            std::lock_guard<std::mutex> lock(br.m);
            br.open = true;
            br.cv.notify_all();
        });
        dc->onMessage([&](rtc::message_variant msg) {
            if (! std::holds_alternative<rtc::binary>(msg))
                return;
            const auto& b = std::get<rtc::binary>(msg);
            std::lock_guard<std::mutex> lock(br.m);
            br.audio.emplace_back(reinterpret_cast<const std::uint8_t*>(b.data()),
                                  reinterpret_cast<const std::uint8_t*>(b.data()) + b.size());
            br.cv.notify_all();
        });
        std::lock_guard<std::mutex> lock(br.m);
        br.dc = std::move(dc);
    });
    br.pc->setRemoteDescription(rtc::Description(br.offer, "offer"));
    REQUIRE(br.waitFor([&] { return ! br.answer.empty(); }));
    audio->onSignal(kClient, "rtc answer\n" + br.answer);
    REQUIRE(br.waitFor([&] { return br.open; }, 10000));
    for (int i = 0; i < 200 && ! tap.on(); ++i) // the sender turns the tap on once a channel is open
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    REQUIRE(tap.on());
    CHECK_FALSE(tap.wantsTracks()); // MAIN only
    CHECK(audio->status().listening == 1);

    writeBlocks(tap, 64000, 16); // 1024 frames = 4 messages of 256
    REQUIRE(br.waitFor([&] { return br.audio.size() >= 4; }));
    std::lock_guard<std::mutex> lock(br.m);
    std::int64_t frame = 64000;
    for (std::size_t k = 0; k < 4; ++k)
    {
        w::AudioMessage a;
        REQUIRE(w::decodeAudio(br.audio[k].data(), br.audio[k].size(), a));
        CHECK(a.frames == 256);
        CHECK(a.engineFrame == frame);
        std::int16_t s[2];
        std::memcpy(s, a.pcm + 4 * 10, 4); // frame 10 of the message
        const double x = static_cast<double>((frame + 10) % 1000) / 2000.0;
        CHECK(s[0] == static_cast<std::int16_t>(std::lround(x * 32767.0)));
        CHECK(s[1] == static_cast<std::int16_t>(-std::lround(x * 32767.0)));
        frame += 256;
    }
}

TEST_CASE("web audio: LISTEN refused while WEB AUDIO is off; closing turns the tap off", "[webaudio]")
{
    engine::StreamTap tap;
    std::mutex m;
    std::vector<std::string> sent;
    w::WebRtcAudio audio(tap, [&](std::uint64_t, std::string text) {
        std::lock_guard<std::mutex> lock(m);
        sent.push_back(std::move(text));
    });
    audio.setEnabled(false);
    audio.onSignal(1, "rtc listen");
    {
        std::lock_guard<std::mutex> lock(m);
        REQUIRE(sent.size() == 1);
        CHECK(sent[0] == "rtc off disabled");
    }
    audio.setEnabled(true);
    audio.onSignal(1, "rtc listen"); // an offer follows (not answered here)
    audio.onClientGone(1);           // the page went: nothing left open
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK(audio.status().listening == 0);
    CHECK_FALSE(tap.on());
}
#endif

#if APP_WEBRTC
// By hand (hidden): the web display's server + WEB AUDIO with a real-time 1 kHz sine in the browser tap, for checking
// the page's player in a real browser: WEB_PORT (default 8091), WEB_SECONDS (default 30). Open
// http://<this computer>:<port>/ and press LISTEN. tests_app "[.webaudio-live]"
#include "app/web/WebServer.h"
TEST_CASE("web audio: a sine for a real browser", "[.webaudio-live]")
{
    const char* portEnv = std::getenv("WEB_PORT");
    const char* secs = std::getenv("WEB_SECONDS");
    engine::StreamTap tap;
    w::WebServer server;
    w::WebRtcAudio audio(tap, [&server](std::uint64_t c, std::string t) { server.sendText(c, std::move(t)); });
    server.setSignalSink(&audio);
    w::WebServer::Options o;
    o.port = static_cast<std::uint16_t>(portEnv != nullptr ? std::atoi(portEnv) : 8091);
    REQUIRE(server.start(o));
    const double seconds = secs != nullptr ? std::atof(secs) : 30.0;
    const auto t0 = std::chrono::steady_clock::now();
    std::int64_t frame = 0;
    while (std::chrono::steady_clock::now() - t0 < std::chrono::duration<double>(seconds))
    {
        const auto due = static_cast<std::int64_t>(
            std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 44100.0);
        while (frame + engine::kBlockFrames <= due)
        {
            if (engine::StreamBlock* b = tap.beginWrite())
            {
                b->frame = frame;
                b->tracks = false;
                for (int i = 0; i < engine::kBlockFrames; ++i)
                {
                    const auto x = static_cast<float>(0.25 * std::sin(2.0 * 3.14159265358979 * 1000.0 *
                                                                      static_cast<double>(frame + i) / 44100.0));
                    b->ch[0][static_cast<std::size_t>(i)] = x;
                    b->ch[1][static_cast<std::size_t>(i)] = x;
                }
                tap.commit();
            }
            frame += engine::kBlockFrames; // as the engine: time goes on whether anyone listens or not
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    server.stop();
    server.setSignalSink(nullptr);
}
#endif
