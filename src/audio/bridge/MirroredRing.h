// A planar single-producer / single-consumer audio ring between two clock domains (plan §8.2): one writer thread
// (a secondary device's T_usb for capture, the master's audio thread for playback) and one reader thread.
//
//  - Capacity a power of two (2048 frames by default) per channel; every frame is stored twice (at i and i + capacity),
//    so any window of up to `capacity` frames starting anywhere is contiguous: a converter's filter reads straight from
//    the ring, no wrap test in the inner loop.
//  - Positions are 64-bit frame counters. The writer publishes `written` (release) after its samples; the reader
//    publishes `released` = the oldest frame it may still read (its base minus the converter's history), which is what
//    bounds the writer's room.
//  - Each commit records the writer's monotonic stamp and the largest commit seen (the URB burst the drift controller's
//    target is built from).
//
// Storage is allocated on the message thread before either side runs; read/write calls never allocate or block.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

namespace audio::bridge
{
class MirroredRing
{
public:
    static constexpr int kDefaultFrames = 2048;

    // Message thread (neither side running). `frames` is rounded up to a power of two.
    void allocate(int channels, int frames = kDefaultFrames)
    {
        int cap = 1;
        while (cap < frames)
            cap <<= 1;
        channels_ = channels < 0 ? 0 : channels;
        capacity_ = cap;
        mask_ = static_cast<std::uint64_t>(cap - 1);
        data_.assign(static_cast<std::size_t>(channels_) * static_cast<std::size_t>(2 * cap), 0.0f);
        reset();
    }
    // Message thread, or the reader while the writer is known to be idle.
    void reset() noexcept
    {
        std::fill(data_.begin(), data_.end(), 0.0f);
        written_.store(0, std::memory_order_relaxed);
        released_.store(0, std::memory_order_relaxed);
        stampNs_.store(0, std::memory_order_relaxed);
        maxCommit_.store(0, std::memory_order_relaxed);
        commits_.store(0, std::memory_order_relaxed);
    }

    int channels() const noexcept { return channels_; }
    int capacity() const noexcept { return capacity_; }

    // ---- writer ----
    // Frames the writer may add now.
    int writable() const noexcept
    {
        const auto used = written_.load(std::memory_order_relaxed) - released_.load(std::memory_order_acquire);
        return capacity_ - static_cast<int>(used);
    }
    // Writes n frames of channel c at the write position (not visible until commit). n ≤ writable().
    void write(int c, const float* src, int n) noexcept
    {
        float* plane = planeOf(c);
        const auto at = static_cast<int>(written_.load(std::memory_order_relaxed) & mask_);
        const int first = std::min(n, capacity_ - at);
        std::memcpy(plane + at, src, sizeof(float) * static_cast<std::size_t>(first));
        std::memcpy(plane + at + capacity_, src, sizeof(float) * static_cast<std::size_t>(first));
        if (n > first)
        {
            std::memcpy(plane, src + first, sizeof(float) * static_cast<std::size_t>(n - first));
            std::memcpy(plane + capacity_, src + first, sizeof(float) * static_cast<std::size_t>(n - first));
        }
    }
    // Writes n frames of channel c scaled by a gain ramp from g0 to g1 (routing fades); g0 = g1 = 0 writes silence.
    void writeRamp(int c, const float* src, int n, float g0, float g1) noexcept
    {
        float* plane = planeOf(c);
        auto at = static_cast<int>(written_.load(std::memory_order_relaxed) & mask_);
        const float d = n > 0 ? (g1 - g0) / static_cast<float>(n) : 0.0f;
        float g = g0;
        for (int i = 0; i < n; ++i)
        {
            g += d;
            const float v = src != nullptr ? src[i] * g : 0.0f;
            plane[at] = v;
            plane[at + capacity_] = v;
            at = (at + 1) & static_cast<int>(mask_);
        }
    }
    // Publishes the n frames written to every channel.
    void commit(int n, std::int64_t stampNs) noexcept
    {
        written_.store(written_.load(std::memory_order_relaxed) + static_cast<std::uint64_t>(n),
                       std::memory_order_release);
        stampNs_.store(stampNs, std::memory_order_relaxed);
        if (n > maxCommit_.load(std::memory_order_relaxed))
            maxCommit_.store(n, std::memory_order_relaxed);
        commits_.fetch_add(1, std::memory_order_relaxed);
    }

    // ---- reader ----
    std::uint64_t written() const noexcept { return written_.load(std::memory_order_acquire); }
    // Pointer to frame `pos` of channel c; contiguous for `capacity` frames.
    const float* at(int c, std::uint64_t pos) const noexcept
    {
        return planeOf(c) + static_cast<std::ptrdiff_t>(pos & mask_);
    }
    // Frames before `oldest` may be overwritten from now on.
    void release(std::uint64_t oldest) noexcept { released_.store(oldest, std::memory_order_release); }
    std::uint64_t released() const noexcept { return released_.load(std::memory_order_relaxed); }

    // ---- diagnostics (any thread) ----
    std::int64_t lastCommitNs() const noexcept { return stampNs_.load(std::memory_order_relaxed); }
    int maxCommit() const noexcept { return maxCommit_.load(std::memory_order_relaxed); }
    void clearMaxCommit() noexcept { maxCommit_.store(0, std::memory_order_relaxed); }
    std::uint64_t commits() const noexcept { return commits_.load(std::memory_order_relaxed); }

private:
    float* planeOf(int c) noexcept { return data_.data() + static_cast<std::size_t>(c) * 2u * static_cast<std::size_t>(capacity_); }
    const float* planeOf(int c) const noexcept
    {
        return data_.data() + static_cast<std::size_t>(c) * 2u * static_cast<std::size_t>(capacity_);
    }

    int channels_ = 0, capacity_ = 0;
    std::uint64_t mask_ = 0;
    std::vector<float> data_;
    alignas(64) std::atomic<std::uint64_t> written_ {0};
    alignas(64) std::atomic<std::uint64_t> released_ {0};
    std::atomic<std::int64_t> stampNs_ {0};
    std::atomic<int> maxCommit_ {0};
    std::atomic<std::uint64_t> commits_ {0};
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
};
} // namespace audio::bridge
