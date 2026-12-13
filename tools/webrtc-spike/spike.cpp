// WebRTC spike: a WebSocket (setup) + an unreliable, unordered data channel carrying a 1 kHz tone as PCM16 stereo at
// 44.1 kHz, 128 frames per message (≈ 2.9 ms), paced in real time. The page reports its statistics back over the
// WebSocket; they are printed here. Usage: spike [ws-port=9000] [seconds=30]
#include <rtc/rtc.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono;

static constexpr int kRate = 44100, kFrames = 128;

int main(int argc, char** argv)
{
    const int port = argc > 1 ? std::atoi(argv[1]) : 9000;
    const int seconds = argc > 2 ? std::atoi(argv[2]) : 30;
    rtc::InitLogger(argc > 3 ? rtc::LogLevel::Verbose : rtc::LogLevel::Warning);

    rtc::WebSocketServerConfiguration wsc;
    wsc.port = static_cast<uint16_t>(port);
    wsc.enableTls = false;
    wsc.bindAddress = "0.0.0.0"; // the unit has no IPv6
    rtc::WebSocketServer server(wsc);
    std::printf("spike: ws://<this host>:%d/\n", port);
    std::fflush(stdout);

    std::mutex m;
    std::vector<std::shared_ptr<rtc::PeerConnection>> peers;
    std::vector<std::shared_ptr<rtc::WebSocket>> sockets;
    std::vector<std::shared_ptr<rtc::DataChannel>> channels; // libdatachannel keeps only weak references
    std::atomic<bool> stop {false};
    std::vector<std::thread> senders;

    server.onClient([&](std::shared_ptr<rtc::WebSocket> ws) {
        std::lock_guard<std::mutex> lock(m);
        sockets.push_back(ws);
        std::weak_ptr<rtc::WebSocket> wws = ws;
        ws->onOpen([&, wws]() {
            auto ws2 = wws.lock();
            if (! ws2)
                return;
            rtc::Configuration cfg; // LAN only: no STUN / TURN
            auto pc = std::make_shared<rtc::PeerConnection>(cfg);
            {
                std::lock_guard<std::mutex> lock2(m);
                peers.push_back(pc);
            }
            pc->onStateChange([](rtc::PeerConnection::State s) {
                std::printf("spike: peer state %d\n", static_cast<int>(s));
                std::fflush(stdout);
            });
            pc->onGatheringStateChange([wws, pcw = std::weak_ptr<rtc::PeerConnection>(pc)](rtc::PeerConnection::GatheringState g) {
                if (g != rtc::PeerConnection::GatheringState::Complete)
                    return;
                auto p = pcw.lock();
                auto w = wws.lock();
                if (! p || ! w)
                    return;
                auto d = p->localDescription();
                if (d)
                    w->send(std::string("offer\n") + std::string(*d));
            });
            rtc::DataChannelInit init;
            init.reliability.unordered = true;
            init.reliability.maxRetransmits = 0;
            auto dc = pc->createDataChannel("audio", init);
            {
                std::lock_guard<std::mutex> lock3(m);
                channels.push_back(dc);
            }
            dc->onOpen([&, dcw = std::weak_ptr<rtc::DataChannel>(dc)]() {
                std::printf("spike: data channel open\n");
                std::fflush(stdout);
                senders.emplace_back([&, dcw]() {
                    std::vector<std::byte> msg(8 + kFrames * 4);
                    uint32_t seq = 0;
                    int64_t frame = 0;
                    const auto t0 = steady_clock::now();
                    while (! stop.load())
                    {
                        auto d = dcw.lock();
                        if (! d || ! d->isOpen())
                            break;
                        std::memcpy(msg.data(), &seq, 4);
                        const auto f32 = static_cast<uint32_t>(frame);
                        std::memcpy(msg.data() + 4, &f32, 4);
                        auto* s = reinterpret_cast<int16_t*>(msg.data() + 8);
                        for (int i = 0; i < kFrames; ++i)
                        {
                            const auto v = static_cast<int16_t>(
                                8191.0 * std::sin(2.0 * M_PI * 1000.0 * static_cast<double>(frame + i) / kRate));
                            s[2 * i] = v;
                            s[2 * i + 1] = v;
                        }
                        d->send(msg.data(), msg.size());
                        ++seq;
                        frame += kFrames;
                        std::this_thread::sleep_until(t0 + nanoseconds(frame * 1'000'000'000LL / kRate));
                    }
                });
            });
            pc->setLocalDescription(); // the offer (sent once the candidates are gathered)
            ws2->onMessage([pcw = std::weak_ptr<rtc::PeerConnection>(pc)](rtc::message_variant msg) {
                if (! std::holds_alternative<std::string>(msg))
                    return;
                const auto& text = std::get<std::string>(msg);
                if (text.rfind("answer\n", 0) == 0)
                {
                    if (auto p = pcw.lock())
                        p->setRemoteDescription(rtc::Description(text.substr(7), "answer"));
                }
                else if (text.rfind("stats ", 0) == 0)
                {
                    std::printf("page: %s\n", text.c_str() + 6);
                    std::fflush(stdout);
                }
            });
        });
    });

    std::this_thread::sleep_for(std::chrono::seconds(seconds));
    stop.store(true);
    for (auto& t : senders)
        t.join();
    std::printf("spike: done\n");
    return 0;
}
