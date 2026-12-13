// Fork (NETWORK AUDIO, 0.6.0): the engine's output for the network stream (app/stream/AudioStreamer) — the master
// bus (MAIN before the MAIN OUT volume pot) and each track's output as heard in the mix (post-fader, after its FX, as
// the TRACKER waveforms), one engine block at a time, handed to the streamer's thread through a fixed ring (no
// allocation, no locks, no syscalls on the audio thread).
//
// Single producer (the audio thread, Engine::stepTaps) / single consumer (the streamer's thread). Written only while
// the consumer has turned it on; a full ring drops the block (counted) — the consumer sees the gap in `frame`.
#pragma once

#include "engine/Block.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace engine
{
struct StreamBlock
{
    static constexpr int kChannels = 2 + 2 * kTracks; // MAIN L R, then track t's L R at 2 + 2t
    std::int64_t frame = 0;                           // the engine frame of the block's frame 0
    bool tracks = false;                              // the track channels were written (else unspecified)
    std::array<std::array<float, kBlockFrames>, kChannels> ch {};
};

class StreamTap
{
public:
    static constexpr std::uint32_t kCapacity = 64; // blocks: 4096 frames ≈ 93 ms at 44.1 kHz (a power of two)

    StreamTap() : ring_(std::make_unique<std::array<StreamBlock, kCapacity>>()) {} // rt-ok: constructed off the RT path

    // ---- the consumer (any one thread) ----
    // on: the audio thread writes from its next block (tracks: the 32 track channels too). Off: it stops writing.
    void setOn(bool on, bool tracks) noexcept
    {
        tracks_.store(tracks, std::memory_order_relaxed);
        on_.store(on, std::memory_order_release);
    }
    bool on() const noexcept { return on_.load(std::memory_order_acquire); }
    // The oldest block not taken yet (null: none).
    const StreamBlock* front() const noexcept
    {
        const auto tail = tail_.load(std::memory_order_relaxed);
        return tail == head_.load(std::memory_order_acquire) ? nullptr : &(*ring_)[tail & (kCapacity - 1)];
    }
    void pop() noexcept { tail_.store(tail_.load(std::memory_order_relaxed) + 1, std::memory_order_release); }
    // Forget everything written so far (a new start begins with fresh audio).
    void clear() noexcept { tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release); }
    std::uint64_t dropped() const noexcept { return dropped_.load(std::memory_order_relaxed); }

    // ---- the producer (the audio thread) ----
    bool wantsTracks() const noexcept { return tracks_.load(std::memory_order_relaxed); }
    // The slot to fill (null: off or full — then counted as dropped). commit() publishes it.
    StreamBlock* beginWrite() noexcept
    {
        if (! on_.load(std::memory_order_acquire))
            return nullptr;
        const auto head = head_.load(std::memory_order_relaxed);
        if (head - tail_.load(std::memory_order_acquire) >= kCapacity)
        {
            dropped_.fetch_add(1, std::memory_order_relaxed);
            return nullptr;
        }
        return &(*ring_)[head & (kCapacity - 1)];
    }
    void commit() noexcept { head_.store(head_.load(std::memory_order_relaxed) + 1, std::memory_order_release); }

private:
    std::unique_ptr<std::array<StreamBlock, kCapacity>> ring_;
    std::atomic<bool> on_ {false};
    std::atomic<bool> tracks_ {false};
    std::atomic<std::uint32_t> head_ {0}; // written by the producer
    std::atomic<std::uint32_t> tail_ {0}; // written by the consumer
    std::atomic<std::uint64_t> dropped_ {0};
};
} // namespace engine
