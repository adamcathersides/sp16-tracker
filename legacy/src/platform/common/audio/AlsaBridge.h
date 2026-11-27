// HYBRID mode's USB side (external USB audio interface plan §3.3, technical review §2): a USB interface opened beside
// the codec, its capture and playback bridged to the codec's clock (ClockBridge.h). The codec's audio thread calls
// read() before the engine and write() after it, every period; both are non-blocking and never wait for the USB side.
//
//   read()   whatever capture frames arrived → the capture FIFO → one codec period of every USB input (planes())
//   write()  the engine's ports of this period → the playback FIFO → as many USB frames as keep its buffer at two
//            periods, each USB pair from the logical port `pairs[k]` (HYBRID default: USB 1/2 = MAIN, 3/4 = OUT3-4,
//            5/6 = OUT5-6, 7/8 = OUT7-8: the codec's outputs, mirrored)
//
// The rate is the codec's when the interface has it, else 48 kHz (the bridge converts: plan D1). An error that means
// the interface is gone (-ENODEV …) marks it lost(): read() and write() stop touching it, its inputs go absent (null
// planes), and the codec keeps playing; the PCMs are closed by close() (message thread).
#pragma once

#include "core/audio/InputChannels.h"
#include "platform/Platform.h"
#include "platform/common/audio/ClockBridge.h"
#include "platform/common/audio/PcmFormat.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace platform::common
{
class AlsaBridge
{
public:
    // Message thread (device stopped). `pairs`: the logical port of each USB output pair (AudioPort::Count = silent).
    bool open(const std::string& pcm, unsigned rate, unsigned period, unsigned periods,
              const std::vector<AudioPort>& pairs, std::string& info);
    void close() noexcept;
    bool isOpen() const noexcept { return out_ != nullptr || in_ != nullptr; }

    // Audio thread.
    void read() noexcept;                       // fills planes() with one codec period
    void write(const float* const* ports) noexcept; // ports = AudioIO::out (2 per AudioPort, null = absent)

    unsigned inputs() const noexcept { return inUsed_; }
    float* const* planes() const noexcept { return planePtrs_.data(); } // one codec period per USB input
    bool lost() const noexcept { return lost_.load(std::memory_order_acquire); }
    std::uint64_t drops() const noexcept { return drops_.load(std::memory_order_relaxed); }
    float ppm() const noexcept { return ppm_.load(std::memory_order_relaxed); }

private:
    bool fatal(long err) noexcept;

    void* out_ = nullptr; // snd_pcm_t*
    void* in_ = nullptr;
    PcmFormat outFormat_ = PcmFormat::S32, inFormat_ = PcmFormat::S32;
    unsigned outCh_ = 0, inCh_ = 0, inUsed_ = 0, period_ = 0, usbPeriod_ = 0, outBuffer_ = 0;
    std::vector<AudioPort> pairs_;
    DriftFifo capFifo_, playFifo_;
    DriftControl control_;
    bool capPrimed_ = false;
    std::vector<std::int32_t> raw_;          // one USB read / write chunk, interleaved
    std::vector<float> scratch_;             // planar staging (max(inCh, outCh) × chunk)
    std::vector<float*> scratchPtrs_;
    std::vector<float> planes_;              // inUsed_ × period
    std::vector<float*> planePtrs_;
    std::vector<float> silence_;             // one period of zeros (an absent port)
    std::vector<const float*> pushPtrs_;
    unsigned chunk_ = 0;                     // frames per raw read / write
    std::atomic<bool> lost_ {false};
    std::atomic<std::uint64_t> drops_ {0};
    std::atomic<float> ppm_ {0.0f};
};
} // namespace platform::common
