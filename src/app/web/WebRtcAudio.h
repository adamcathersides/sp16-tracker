// WEB AUDIO (0.7.0, docs/tracker/WEBRTC.md; Developer 2026-12-13: "only the MAIN sent to the browser"): the web
// display's browsers hear MAIN over WebRTC. A browser that presses LISTEN sends "rtc listen" over the web display's
// WebSocket (WebServer::SignalSink); the unit answers with an offer for one data channel, unreliable and unordered
// (UDP-like: a late message is skipped, never waited for), and once the browser's answer is back sends MAIN on it:
// 256 frames per message (≈ 5.8 ms, the unit's period), PCM16 stereo at 44.1 kHz, each stamped with the engine frame
// of its first sample (WebProtocol.h's audio message) — the page schedules each block on its audio clock and holds
// the screen frames back to match (WebPage.h).
//
// MAIN comes from the engine's own browser tap (Engine::browserTap: the master bus before the MAIN OUT pot, as the
// NETWORK AUDIO streams' MAIN); it is on only while a browser listens. The network audio (app/stream) is separate.
//
// Encryption: WebRTC always encrypts (DTLS, a self-signed certificate made at start-up, its fingerprint in the
// offer). The signalling itself is plain HTTP / WebSocket, as the web display.
//
// Threads: onSignal / onClientGone on the web server's thread; libdatachannel's own threads call back; one sender
// thread here (normal priority) reads the tap. Never the audio thread. Without APP_WEBRTC (a build without
// libdatachannel) every browser gets "rtc off unavailable".
#pragma once

#include "app/web/WebServer.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace engine
{
class StreamTap;
}

namespace app::web
{
class WebRtcAudio : public WebServer::SignalSink
{
public:
    using SendText = std::function<void(std::uint64_t client, std::string text)>;
    static constexpr int kFramesPerMessage = 256;
    static constexpr int kMaxListeners = 4;

    WebRtcAudio(engine::StreamTap& tap, SendText send);
    ~WebRtcAudio() override; // closes every connection, stops the sender
    WebRtcAudio(const WebRtcAudio&) = delete;
    WebRtcAudio& operator= (const WebRtcAudio&) = delete;

    // UTILITY's WEB AUDIO (web.audio): off = every connection closes, LISTEN is refused.
    void setEnabled(bool on);
    bool enabled() const noexcept { return enabled_.load(std::memory_order_relaxed); }

    void onSignal(std::uint64_t client, std::string_view message) override;
    void onClientGone(std::uint64_t client) override;

    struct Status
    {
        int listening = 0;          // data channels open
        std::uint64_t messages = 0; // sent
        std::uint64_t skipped = 0;  // not sent: a browser's channel was backed up
        std::uint64_t dropped = 0;  // engine blocks lost (the sender fell behind)
    };
    Status status() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::atomic<bool> enabled_ {true};
};
} // namespace app::web
