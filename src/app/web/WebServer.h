// WEB DISPLAY's server (docs/tracker/WEB-DISPLAY.md, first step: a read-only mirror). A small HTTP + WebSocket server
// on its own thread (normal priority, never the audio thread): GET / serves the page (WebPage.h), GET /ws upgrades to
// a WebSocket that receives the GUI's frames (WebProtocol.h). The GUI publishes each frame it draws; the server sends
// each client the newest one, at most maxFps per second, and a slow client skips frames (never queues them).
//
// Plain HTTP on the LAN: anyone who reaches the port sees the screen and can play it (0.2.0: touch, keys and the
// page's panel come back as input, WebProtocol.h's input lines; the panel's lamps go out as a text message). Off
// unless UTILITY › SYSTEM › NETWORK › WEB DISPLAY is ON (or web_port=<port>, Bootstrap).
//
// The sockets are POSIX calls in WebServer.cpp (deck's os layer has UDP only; TCP belongs there in the end).
#pragma once

#include "deck/base/Result.h"
#include "app/web/WebProtocol.h"
#include "deck/render/DrawList.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <thread>
#include <vector>

namespace app::web
{
class WebServer
{
public:
    struct Options
    {
        std::uint16_t port = 8080; // 0: any free port (tests; port() says which)
        int maxFps = 15;
        int canvasW = 1280, canvasH = 768; // lint-ok: the canvas (deck::render::canvasSize)
        int maxClients = 8;
    };

    WebServer();
    ~WebServer();
    WebServer(const WebServer&) = delete;
    WebServer& operator= (const WebServer&) = delete;

    base::Result<void> start(const Options& o);
    void stop() noexcept;
    bool running() const noexcept { return thread_.joinable(); }
    std::uint16_t port() const noexcept { return port_; }
    int clients() const noexcept { return clients_.load(std::memory_order_relaxed); }
    // The most frames a second each browser gets (UTILITY's FRAME RATE; clamped to 1–60), from the next frame on.
    void setMaxFps(int fps) noexcept { maxFps_.store(std::clamp(fps, 1, 60), std::memory_order_relaxed); }
    int maxFps() const noexcept { return maxFps_.load(std::memory_order_relaxed); }

    // Message thread, after the GUI built a frame: encoded here (only while someone watches), sent by the thread.
    // heardFrame: the engine frame being heard when it was built (−1 = unknown; the browser audio's sync).
    void publish(const deck::render::DrawList& list, std::int64_t heardFrame = -1);

    // Browser audio (0.7.0): the "rtc …" text messages (WebProtocol.h) go to a signal sink instead of the input, on
    // the server's thread, with the browser's connection id; a connection that ends is reported too. Set it before
    // start() (null: those messages get "rtc off unavailable").
    struct SignalSink
    {
        virtual ~SignalSink() = default;
        virtual void onSignal(std::uint64_t client, std::string_view message) = 0;
        virtual void onClientGone(std::uint64_t client) = 0;
    };
    void setSignalSink(SignalSink* sink) noexcept { sink_ = sink; }
    // Any thread: a text message to one browser (dropped when it is gone).
    void sendText(std::uint64_t client, std::string text);
    // True once after a browser connected: the GUI draws a frame even when nothing changed (it would wait otherwise).
    bool takeFrameRequest() noexcept { return frameRequest_.exchange(false, std::memory_order_relaxed); }
    // Message thread: the browsers' input since the last call (in arrival order; at most kMaxInput are kept).
    std::vector<WebInput> takeInput();
    // Message thread: the panel's lamps as the page's text message ("L name:rrggbb …"); sent when it changes.
    void publishLamps(std::string text);
    static constexpr std::size_t kMaxInput = 512;

private:
    void loop();

    Options options_;
    std::uint16_t port_ = 0;
    int listenFd_ = -1;
    int wake_[2] = {-1, -1};
    std::thread thread_;
    std::atomic<bool> stopping_ {false};
    std::atomic<int> clients_ {0};
    std::atomic<bool> frameRequest_ {false};
    std::atomic<int> maxFps_ {15};
    std::vector<std::uint8_t> scratch_; // message thread: the encoding buffer
    std::mutex mutex_;                  // guards frame_ / frameSeq_
    std::shared_ptr<const std::vector<std::uint8_t>> frame_;
    std::uint64_t frameSeq_ = 0;
    std::shared_ptr<const std::string> lamps_; // guarded by mutex_ too
    std::uint64_t lampSeq_ = 0;
    std::mutex inputMutex_;
    std::vector<WebInput> input_;
    SignalSink* sink_ = nullptr;
    std::mutex outboxMutex_;
    std::vector<std::pair<std::uint64_t, std::string>> outbox_;
};
} // namespace app::web
