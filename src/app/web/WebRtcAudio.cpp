#include "app/web/WebRtcAudio.h"

#include "app/web/WebProtocol.h"
#include "deck/base/Log.h"
#include "deck/os/Time.h"
#include "engine/taps/StreamTap.h"

#include <array>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#if APP_WEBRTC
#include <rtc/rtc.hpp> // lint-ok: libdatachannel (WebRTC, third_party/libdatachannel), not an OS header
#endif

namespace app::web
{
#if APP_WEBRTC
namespace
{
constexpr std::size_t kMaxBuffered = 32 * 1024; // a browser's channel this far behind: skip messages, do not queue
constexpr std::int64_t kStatsLogNs = 10'000'000'000LL;

struct Peer
{
    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::DataChannel> dc; // held here: libdatachannel keeps channels weakly
    std::atomic<bool> open {false};
    std::atomic<bool> dead {false};
};

void initLogging()
{
    static std::once_flag once;
    std::call_once(once, [] {
        rtc::InitLogger(rtc::LogLevel::Warning, [](rtc::LogLevel level, std::string message) {
            if (level <= rtc::LogLevel::Error)
                DECK_LOG_WARN("webrtc", "%s", message.c_str());
            else
                DECK_LOG_INFO("webrtc", "%s", message.c_str());
        });
    });
}
} // namespace

struct WebRtcAudio::Impl
{
    engine::StreamTap& tap;
    SendText send;
    std::mutex mutex; // guards peers
    std::map<std::uint64_t, std::shared_ptr<Peer>> peers;
    std::atomic<int> open {0};
    std::atomic<std::uint64_t> messages {0}, skipped {0};
    std::uint64_t droppedAtStart = 0;
    std::atomic<bool> stopping {false};
    std::thread sender;
    std::int64_t statsLoggedNs = 0;

    Impl(engine::StreamTap& t, SendText s) : tap(t), send(std::move(s))
    {
        initLogging();
        droppedAtStart = tap.dropped();
        sender = std::thread([this] { loop(); });
    }

    ~Impl()
    {
        stopping.store(true);
        if (sender.joinable())
            sender.join();
        closeAll();
        tap.setOn(false, false);
    }

    void listen(std::uint64_t client)
    {
        close(client); // a second LISTEN from the same page starts over
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (static_cast<int>(peers.size()) >= kMaxListeners)
            {
                send(client, "rtc off busy");
                return;
            }
        }
        auto peer = std::make_shared<Peer>();
        try
        {
            rtc::Configuration cfg; // the LAN only: no STUN / TURN servers
            peer->pc = std::make_shared<rtc::PeerConnection>(cfg);
            std::weak_ptr<Peer> weak = peer;
            peer->pc->onGatheringStateChange([this, client, weak](rtc::PeerConnection::GatheringState g) {
                auto p = weak.lock();
                if (! p || g != rtc::PeerConnection::GatheringState::Complete)
                    return;
                if (const auto d = p->pc->localDescription())
                    send(client, "rtc offer\n" + std::string(*d)); // every candidate in it (no trickle)
            });
            peer->pc->onStateChange([weak](rtc::PeerConnection::State s) {
                if (auto p = weak.lock(); p && (s == rtc::PeerConnection::State::Failed ||
                                                s == rtc::PeerConnection::State::Closed))
                    p->dead.store(true);
            });
            rtc::DataChannelInit init;
            init.reliability.unordered = true;
            init.reliability.maxRetransmits = 0; // UDP-like: a lost message is skipped, never resent late
            peer->dc = peer->pc->createDataChannel("audio", init); // negotiates by itself: the offer follows
            peer->dc->onOpen([this, weak, client] {
                if (auto p = weak.lock(); p && ! p->open.exchange(true))
                {
                    open.fetch_add(1);
                    DECK_LOG_INFO("web", "WEB AUDIO: a browser listens (%d)", open.load());
                }
                (void) client;
            });
            peer->dc->onClosed([this, weak] {
                if (auto p = weak.lock(); p && p->open.exchange(false))
                    open.fetch_sub(1);
                if (auto p = weak.lock())
                    p->dead.store(true);
            });
        }
        catch (const std::exception& e)
        {
            DECK_LOG_WARN("web", "WEB AUDIO: %s", e.what());
            send(client, std::string("rtc off failed: ") + e.what());
            return;
        }
        std::lock_guard<std::mutex> lock(mutex);
        peers[client] = std::move(peer);
    }

    void answer(std::uint64_t client, std::string_view sdp)
    {
        std::shared_ptr<Peer> p;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (const auto it = peers.find(client); it != peers.end())
                p = it->second;
        }
        if (! p)
            return;
        try
        {
            p->pc->setRemoteDescription(rtc::Description(std::string(sdp), "answer"));
        }
        catch (const std::exception& e)
        {
            DECK_LOG_WARN("web", "WEB AUDIO: the browser's answer: %s", e.what());
            p->dead.store(true);
        }
    }

    static void shut(const std::shared_ptr<Peer>& p)
    {
        if (! p)
            return;
        if (p->dc)
        {
            p->dc->resetCallbacks();
            p->dc->close();
        }
        if (p->pc)
        {
            p->pc->resetCallbacks();
            p->pc->close();
        }
    }

    void close(std::uint64_t client)
    {
        std::shared_ptr<Peer> p;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (const auto it = peers.find(client); it != peers.end())
            {
                p = it->second;
                peers.erase(it);
            }
        }
        if (p && p->open.exchange(false))
            open.fetch_sub(1);
        shut(p);
    }

    void closeAll()
    {
        std::map<std::uint64_t, std::shared_ptr<Peer>> all;
        {
            std::lock_guard<std::mutex> lock(mutex);
            all.swap(peers);
        }
        for (auto& [id, p] : all)
        {
            if (p->open.exchange(false))
                open.fetch_sub(1);
            shut(p);
        }
    }

    void sendAll(const std::vector<std::uint8_t>& message)
    {
        std::vector<std::shared_ptr<Peer>> to;
        {
            std::lock_guard<std::mutex> lock(mutex);
            for (auto& [id, p] : peers)
                if (p->open.load())
                    to.push_back(p);
        }
        for (auto& p : to)
            try
            {
                if (p->dc->bufferedAmount() > kMaxBuffered)
                    skipped.fetch_add(1, std::memory_order_relaxed);
                else if (p->dc->send(reinterpret_cast<const std::byte*>(message.data()), message.size()))
                    messages.fetch_add(1, std::memory_order_relaxed);
            }
            catch (const std::exception&)
            {
                p->dead.store(true);
            }
    }

    // Peers whose connection failed or closed go (outside libdatachannel's callbacks).
    void reap()
    {
        std::vector<std::shared_ptr<Peer>> gone;
        {
            std::lock_guard<std::mutex> lock(mutex);
            for (auto it = peers.begin(); it != peers.end();)
                if (it->second->dead.load())
                {
                    gone.push_back(it->second);
                    it = peers.erase(it);
                }
                else
                    ++it;
        }
        for (auto& p : gone)
        {
            if (p->open.exchange(false))
                open.fetch_sub(1);
            shut(p);
        }
    }

    void loop()
    {
        std::array<float, kFramesPerMessage> left {}, right {};
        std::vector<std::uint8_t> message;
        std::int64_t expected = -1, startFrame = 0;
        std::uint32_t sequence = 0;
        int fill = 0;
        while (! stopping.load(std::memory_order_relaxed))
        {
            const bool want = open.load() > 0;
            if (want && ! tap.on())
            {
                tap.clear();
                tap.setOn(true, false); // MAIN only
                expected = -1;
                fill = 0;
            }
            else if (! want && tap.on())
                tap.setOn(false, false);
            while (const engine::StreamBlock* b = tap.front())
            {
                if (expected >= 0 && b->frame != expected) // blocks lost: start a message at the new frame
                    fill = 0;
                for (int i = 0; i < engine::kBlockFrames; ++i)
                {
                    if (fill == 0)
                        startFrame = b->frame + i;
                    left[static_cast<std::size_t>(fill)] = b->ch[0][static_cast<std::size_t>(i)];
                    right[static_cast<std::size_t>(fill)] = b->ch[1][static_cast<std::size_t>(i)];
                    if (++fill < kFramesPerMessage)
                        continue;
                    fill = 0;
                    encodeAudio(sequence++, startFrame, left.data(), right.data(), kFramesPerMessage, message);
                    sendAll(message);
                }
                expected = b->frame + engine::kBlockFrames;
                tap.pop();
            }
            reap();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }

    void stats(std::uint64_t client, std::string_view text)
    {
        const auto now = base::os::monotonicNs();
        if (now - statsLoggedNs < kStatsLogNs)
            return;
        statsLoggedNs = now;
        DECK_LOG_INFO("web", "WEB AUDIO browser %llu: %.*s", static_cast<unsigned long long>(client),
                      static_cast<int>(text.size()), text.data());
    }
};

WebRtcAudio::WebRtcAudio(engine::StreamTap& tap, SendText send) : impl_(std::make_unique<Impl>(tap, std::move(send))) {}

WebRtcAudio::~WebRtcAudio() = default;

void WebRtcAudio::setEnabled(bool on)
{
    if (enabled_.exchange(on) && ! on)
        impl_->closeAll();
}

void WebRtcAudio::onSignal(std::uint64_t client, std::string_view message)
{
    if (message == "rtc listen")
    {
        if (! enabled())
            impl_->send(client, "rtc off disabled");
        else
            impl_->listen(client);
    }
    else if (message.rfind("rtc answer\n", 0) == 0)
        impl_->answer(client, message.substr(11));
    else if (message == "rtc stop")
        impl_->close(client);
    else if (message.rfind("rtc stats ", 0) == 0)
        impl_->stats(client, message.substr(10));
}

void WebRtcAudio::onClientGone(std::uint64_t client) { impl_->close(client); }

WebRtcAudio::Status WebRtcAudio::status() const
{
    Status s;
    s.listening = impl_->open.load();
    s.messages = impl_->messages.load(std::memory_order_relaxed);
    s.skipped = impl_->skipped.load(std::memory_order_relaxed);
    s.dropped = impl_->tap.dropped() - impl_->droppedAtStart;
    return s;
}

#else // no libdatachannel in this build

struct WebRtcAudio::Impl
{
    SendText send;
};

WebRtcAudio::WebRtcAudio(engine::StreamTap&, SendText send) : impl_(std::make_unique<Impl>(Impl {std::move(send)})) {}
WebRtcAudio::~WebRtcAudio() = default;
void WebRtcAudio::setEnabled(bool on) { enabled_.store(on); }
void WebRtcAudio::onSignal(std::uint64_t client, std::string_view message)
{
    if (message == "rtc listen")
        impl_->send(client, "rtc off unavailable");
}
void WebRtcAudio::onClientGone(std::uint64_t) {}
WebRtcAudio::Status WebRtcAudio::status() const { return {}; }

#endif
} // namespace app::web
