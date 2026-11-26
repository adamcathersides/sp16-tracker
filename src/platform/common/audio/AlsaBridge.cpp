#include "platform/common/audio/AlsaBridge.h"

#include <alsa/asoundlib.h>

#include <algorithm>
#include <cerrno>

namespace platform::common
{
namespace
{
constexpr snd_pcm_format_t kAlsa[] = {SND_PCM_FORMAT_S16_LE, SND_PCM_FORMAT_S24_LE, SND_PCM_FORMAT_S32_LE};

// One direction of the interface, non-blocking: its own channel count (the device's minimum), S32_LE first, the codec's
// rate or 48 kHz. Null and `why` on failure.
snd_pcm_t* openSide(const std::string& name, snd_pcm_stream_t stream, unsigned& rate, unsigned period, unsigned periods,
                    unsigned& channels, PcmFormat& format, unsigned& buffer, std::string& why)
{
    for (const unsigned want : {rate, 48000u})
    {
        snd_pcm_t* pcm = nullptr;
        int err = snd_pcm_open(&pcm, name.c_str(), stream, SND_PCM_NONBLOCK);
        if (err < 0)
        {
            why = "open " + name + ": " + snd_strerror(err);
            return nullptr;
        }
        snd_pcm_hw_params_t* hw = nullptr;
        snd_pcm_hw_params_alloca(&hw);
        snd_pcm_hw_params_any(pcm, hw);
        unsigned ch = 0;
        snd_pcm_hw_params_get_channels_min(hw, &ch);
        ch = std::max(ch, 2u);
        format = snd_pcm_hw_params_test_format(pcm, hw, SND_PCM_FORMAT_S32_LE) == 0   ? PcmFormat::S32
                 : snd_pcm_hw_params_test_format(pcm, hw, SND_PCM_FORMAT_S24_LE) == 0 ? PcmFormat::S24
                                                                                      : PcmFormat::S16;
        snd_pcm_uframes_t p = period, b = static_cast<snd_pcm_uframes_t>(period) * std::max(periods, 3u);
        int dir = 0;
        if ((err = snd_pcm_hw_params_set_access(pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0
            || (err = snd_pcm_hw_params_set_format(pcm, hw, kAlsa[static_cast<int>(format)])) < 0
            || (err = snd_pcm_hw_params_set_channels(pcm, hw, ch)) < 0
            || (err = snd_pcm_hw_params_set_rate(pcm, hw, want, 0)) < 0
            || (err = snd_pcm_hw_params_set_period_size_near(pcm, hw, &p, &dir)) < 0
            || (err = snd_pcm_hw_params_set_buffer_size_near(pcm, hw, &b)) < 0
            || (err = snd_pcm_hw_params(pcm, hw)) < 0)
        {
            why = "hw params on " + name + ": " + snd_strerror(err);
            snd_pcm_close(pcm);
            continue; // the other rate
        }
        snd_pcm_sw_params_t* sw = nullptr;
        snd_pcm_sw_params_alloca(&sw);
        snd_pcm_sw_params_current(pcm, sw);
        snd_pcm_sw_params_set_start_threshold(pcm, sw, stream == SND_PCM_STREAM_PLAYBACK ? p : 1);
        snd_pcm_sw_params(pcm, sw);
        rate = want;
        channels = ch;
        buffer = static_cast<unsigned>(b);
        return pcm;
    }
    return nullptr;
}
} // namespace

bool AlsaBridge::open(const std::string& pcm, unsigned rate, unsigned period, unsigned periods,
                      const std::vector<AudioPort>& pairs, std::string& info)
{
    close();
    period_ = std::max(32u, period);
    unsigned usbRate = rate;
    std::string why;
    unsigned inBuffer = 0;
    auto* out = openSide(pcm, SND_PCM_STREAM_PLAYBACK, usbRate, period_, periods, outCh_, outFormat_, outBuffer_, why);
    if (out == nullptr)
    {
        info = why;
        return false;
    }
    unsigned inRate = usbRate; // capture at the playback's rate (one clock)
    auto* in = openSide(pcm, SND_PCM_STREAM_CAPTURE, inRate, period_, periods, inCh_, inFormat_, inBuffer, why);
    if (in != nullptr && inRate != usbRate)
    {
        snd_pcm_close(in);
        in = nullptr;
        why = "capture rate differs";
    }
    out_ = out;
    in_ = in;
    if (in != nullptr)
    {
        snd_pcm_prepare(in);
        snd_pcm_start(in);
    }
    inUsed_ = in != nullptr ? std::min(inCh_, static_cast<unsigned>(core::audio::kMaxUsbInputs)) : 0;
    pairs_.assign(pairs.begin(), pairs.begin() + std::min<std::size_t>(pairs.size(), outCh_ / 2));
    const double nominal = static_cast<double>(usbRate) / static_cast<double>(rate);
    usbPeriod_ = static_cast<unsigned>(period_ * nominal + 0.5);
    chunk_ = 2 * usbPeriod_ + 8;
    const unsigned widest = std::max({inCh_, outCh_, 2u});
    raw_.assign(static_cast<std::size_t>(chunk_) * widest, 0);
    scratch_.assign(static_cast<std::size_t>(chunk_) * widest, 0.0f);
    scratchPtrs_.resize(widest);
    for (unsigned c = 0; c < widest; ++c)
        scratchPtrs_[c] = scratch_.data() + static_cast<std::size_t>(c) * chunk_;
    planes_.assign(static_cast<std::size_t>(period_) * std::max(1u, inUsed_), 0.0f);
    planePtrs_.assign(core::audio::kMaxUsbInputs, nullptr);
    for (unsigned c = 0; c < inUsed_; ++c)
        planePtrs_[c] = planes_.data() + static_cast<std::size_t>(c) * period_;
    silence_.assign(period_, 0.0f);
    pushPtrs_.assign(2 * std::max<std::size_t>(1, pairs_.size()), nullptr);
    capFifo_.prepare(static_cast<int>(inUsed_), static_cast<int>(8 * usbPeriod_ + 16));
    playFifo_.prepare(static_cast<int>(2 * pairs_.size()), static_cast<int>(8 * period_ + 16));
    control_.reset(nominal);
    capPrimed_ = false;
    lost_ = false;
    drops_ = 0;
    info = pcm + " " + std::to_string(usbRate) + " Hz" + (usbRate != rate ? " (converted)" : "") + ", out "
         + pcmName(outFormat_) + " x" + std::to_string(outCh_) + " (" + std::to_string(pairs_.size()) + " pairs), in "
         + (in != nullptr ? std::string(pcmName(inFormat_)) + " x" + std::to_string(inCh_) : "none (" + why + ")")
         + ", bridged to the codec clock";
    return true;
}

void AlsaBridge::close() noexcept
{
    for (void** h : {&out_, &in_})
        if (*h != nullptr)
        {
            auto* pcm = static_cast<snd_pcm_t*>(*h);
            if (! lost_.load(std::memory_order_relaxed))
                snd_pcm_drop(pcm);
            snd_pcm_close(pcm);
            *h = nullptr;
        }
    inUsed_ = 0;
}

bool AlsaBridge::fatal(long err) noexcept
{
    if (err == -ENODEV || err == -EIO || err == -EBADFD || err == -ESHUTDOWN || err == -ENXIO)
    {
        lost_.store(true, std::memory_order_release);
        for (auto& p : planePtrs_)
            p = nullptr; // its inputs are absent from now on
        return true;
    }
    return false;
}

void AlsaBridge::read() noexcept
{
    auto* pcm = static_cast<snd_pcm_t*>(in_);
    if (pcm == nullptr || lost())
        return;
    // Everything that arrived (USB packets come in bursts), chunk by chunk, into the capture FIFO.
    for (int guard = 0; guard < 8; ++guard)
    {
        auto avail = snd_pcm_avail_update(pcm);
        if (avail < 0)
        {
            if (fatal(avail))
                return;
            snd_pcm_recover(pcm, static_cast<int>(avail), 1);
            snd_pcm_start(pcm);
            capFifo_.reset();
            capPrimed_ = false;
            drops_.fetch_add(1, std::memory_order_relaxed);
            break;
        }
        if (avail == 0)
            break;
        const auto n = snd_pcm_readi(pcm, raw_.data(), std::min<snd_pcm_uframes_t>(static_cast<snd_pcm_uframes_t>(avail), chunk_));
        if (n <= 0)
        {
            if (n < 0 && n != -EAGAIN && ! fatal(n))
            {
                snd_pcm_recover(pcm, static_cast<int>(n), 1);
                snd_pcm_start(pcm);
            }
            if (lost())
                return;
            break;
        }
        deinterleave(raw_.data(), inFormat_, inCh_, 0, inUsed_, scratchPtrs_.data(), static_cast<unsigned>(n));
        capFifo_.push(scratchPtrs_.data(), static_cast<int>(n));
    }
    // One codec period out, at the tracked ratio; silence until the FIFO holds its target (and after a dry spell).
    const double target = 1.5 * usbPeriod_ + 4;
    if (! capPrimed_)
    {
        capPrimed_ = capFifo_.fill() >= target;
        for (unsigned c = 0; c < inUsed_; ++c)
            std::fill(planePtrs_[c], planePtrs_[c] + period_, 0.0f);
        if (! capPrimed_)
            return;
    }
    const double step = control_.update(capFifo_.fill(), target, static_cast<int>(usbPeriod_));
    ppm_.store(static_cast<float>(control_.ppm()), std::memory_order_relaxed);
    if (! capFifo_.pull(planePtrs_.data(), static_cast<int>(period_), step))
    {
        drops_.fetch_add(1, std::memory_order_relaxed);
        capFifo_.reset();
        capPrimed_ = false;
    }
}

void AlsaBridge::write(const float* const* ports) noexcept
{
    auto* pcm = static_cast<snd_pcm_t*>(out_);
    if (pcm == nullptr || lost() || pairs_.empty())
        return;
    // This period of each USB pair's port into the playback FIFO (an absent port: silence).
    for (std::size_t k = 0; k < pairs_.size(); ++k)
    {
        const auto port = static_cast<std::size_t>(pairs_[k]);
        const bool present = pairs_[k] != AudioPort::Count && ports != nullptr && ports[2 * port] != nullptr;
        pushPtrs_[2 * k] = present ? ports[2 * port] : silence_.data();
        pushPtrs_[2 * k + 1] = present ? ports[2 * port + 1] : silence_.data();
    }
    playFifo_.push(pushPtrs_.data(), static_cast<int>(period_));
    // Without inputs the playback FIFO steers the ratio (a FIFO that fills up = the USB side runs slower).
    if (in_ == nullptr)
    {
        const double target = 2.0 * period_;
        control_.update(2.0 * target - playFifo_.fill(), target, static_cast<int>(period_));
        ppm_.store(static_cast<float>(control_.ppm()), std::memory_order_relaxed);
    }
    // Keep about two USB periods queued in the device.
    auto space = snd_pcm_avail_update(pcm);
    if (space < 0)
    {
        if (fatal(space))
            return;
        snd_pcm_recover(pcm, static_cast<int>(space), 1);
        drops_.fetch_add(1, std::memory_order_relaxed);
        space = snd_pcm_avail_update(pcm);
        if (space < 0)
            return;
    }
    const long queued = static_cast<long>(outBuffer_) - static_cast<long>(space);
    const long want = 2L * usbPeriod_ - queued;
    const double step = 1.0 / control_.step(); // codec frames per USB frame
    const int n = static_cast<int>(std::min<long>({want, space, static_cast<long>(chunk_),
                                                    static_cast<long>(playFifo_.pullable(step))}));
    if (n <= 0)
        return;
    playFifo_.pull(scratchPtrs_.data(), n, step);
    const unsigned used = static_cast<unsigned>(2 * pairs_.size());
    if (used < outCh_) // channels past the mapped pairs stay silent
        std::fill(raw_.begin(), raw_.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(n) * outCh_), 0);
    interleave(scratchPtrs_.data(), used, raw_.data(), outFormat_, outCh_, 0, static_cast<unsigned>(n));
    const auto w = snd_pcm_writei(pcm, raw_.data(), static_cast<snd_pcm_uframes_t>(n));
    if (w < 0 && w != -EAGAIN && ! fatal(w))
    {
        snd_pcm_recover(pcm, static_cast<int>(w), 1);
        drops_.fetch_add(1, std::memory_order_relaxed);
    }
}
} // namespace platform::common
