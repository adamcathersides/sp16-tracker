// NETWORK AUDIO (fork, 0.6.0): the engine's output as uncompressed RTP streams on the LAN (RtpProtocol.h) — MAIN as
// one stereo stream, and with TRACKS the 16 tracks' post-fader outputs as four 8-channel streams (tracks 1–4, 5–8,
// 9–12, 13–16, each L R). Every stream is announced by SAP, so a computer running PipeWire's module-rtp-sap gets
// one audio source per stream without configuring each (the manual: site/src/content/docs/network/audio/).
//
// Ports: MAIN on `port` (5004), tracks 1–4 on port + 2, 5–8 on + 4, 9–12 on + 6, 13–16 on + 8 (RTP's even ports).
// The packets go to `destination`: the receiving computer's address (unicast: only it gets them; the safe choice on
// a network with Wi-Fi, which multicast at ~36 Mbit/s would flood) or a multicast group (239.x.x.x).
//
// Its own thread (normal priority, never the audio thread): every millisecond it takes the blocks the engine wrote
// into its StreamTap, packs them and sends each packet as soon as it is full. The audio thread only copies floats.
//
// Started / stopped by Bootstrap from UTILITY › AUDIO › NETWORK AUDIO (stream.*). Message thread calls only.
#pragma once

#include "deck/base/Result.h"
#include "deck/os/Socket.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

namespace engine
{
class StreamTap;
}

namespace app::stream
{
class AudioStreamer
{
public:
    struct Options
    {
        std::string destination;          // "192.168.1.20" (unicast) or "239.69.1.1" (multicast)
        std::uint16_t port = 5004;        // MAIN's; the track streams on port + 2, + 4, + 6, + 8
        bool tracks = false;              // the four track streams too
        int framesPerPacket = 48;         // ≈ 1.09 ms at 44.1 kHz (8 channels: 1152 bytes of payload)
        int ttl = 32;                     // multicast hops (SAP and a multicast destination)
        bool sap = true;                  // announce the streams (SAP every 5 s)
        std::string name = "SP-16";       // the streams' names start with it
        std::string origin;               // the sender's own address in the SDP ("" = picked from the interfaces)
        bool operator== (const Options&) const = default;
    };
    struct Status
    {
        bool on = false;
        std::string error;                 // why it did not start ("" = it did, or it is off)
        int streams = 0;
        std::uint64_t packets = 0;         // sent
        std::uint64_t bytes = 0;           // RTP bytes sent (payload + header)
        std::uint64_t dropped = 0;         // engine blocks lost (the thread fell behind ~93 ms)
        std::uint64_t sendErrors = 0;
    };
    static constexpr int kTrackStreams = 4;
    static constexpr int kTracksPerStream = 4;
    static constexpr int kSapPort = 9875;

    explicit AudioStreamer(engine::StreamTap& tap) : tap_(tap) {}
    ~AudioStreamer();
    AudioStreamer(const AudioStreamer&) = delete;
    AudioStreamer& operator= (const AudioStreamer&) = delete;

    base::Result<void> start(const Options& o);
    void stop() noexcept; // sends the SAP deletions, turns the tap off
    bool running() const noexcept { return thread_.joinable(); }
    const Options& options() const noexcept { return options_; }
    Status status() const;

    // The SAP groups the announcements go to: PipeWire's default and the AES67 / SAP administrative-scope one.
    static constexpr std::array<const char*, 2> kSapGroups {"224.0.0.56", "239.255.255.255"};

private:
    void loop();

    engine::StreamTap& tap_;
    Options options_;
    deck::base::os::UdpSocket socket_; // bound by start(), used by the thread only while it runs
    std::thread thread_;
    std::atomic<bool> stopping_ {false};
    std::atomic<std::uint64_t> packets_ {0}, bytes_ {0}, sendErrors_ {0};
    std::uint64_t droppedAtStart_ = 0;
    int streams_ = 0;
};
} // namespace app::stream
