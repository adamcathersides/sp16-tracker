// The unit's internal audio device (see CodecGroup.h).
#include "deck/platforms/sp16/audio/CodecGroup.h"

#include "deck/base/rt/RealtimeContract.h"
#include "deck/base/threads/Spawn.h"
#include "deck/os/Time.h"
#include "deck/platforms/sp16/audio/AnalogLoop.h"
#include "deck/platforms/sp16/io/CodecMap.h"

#include <alsa/asoundlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace deck::platform::imx6
{
struct CodecGroup::Pcm
{
    snd_pcm_t* pcm = nullptr;
    // Captures: the last samples read (a gap fades out from them) and whether the next good period fades in.
    float lastL = 0.0f, lastR = 0.0f;
    bool fadeIn = true;
    ~Pcm()
    {
        if (pcm != nullptr)
        {
            snd_pcm_drop(pcm);
            snd_pcm_close(pcm);
        }
    }
};

namespace
{
std::string alsaError(const std::string& pcm, const char* what, int err)
{
    return pcm + ": " + what + ": " + snd_strerror(err);
}

// One stream at 44.1 kHz, `channels` × `format`, the request's period, non-blocking (MAIN waits for room with
// snd_pcm_wait in 50 ms steps, which a stop interrupts).
base::Result<std::unique_ptr<CodecGroup::Pcm>> openPcm(const std::string& name, snd_pcm_stream_t stream,
                                                       snd_pcm_format_t format, unsigned channels, unsigned rate,
                                                       snd_pcm_uframes_t period, unsigned periods)
{
    using R = base::Result<std::unique_ptr<CodecGroup::Pcm>>;
    auto p = std::make_unique<CodecGroup::Pcm>();
    if (int e = snd_pcm_open(&p->pcm, name.c_str(), stream, SND_PCM_NONBLOCK); e < 0)
    {
        p->pcm = nullptr;
        return R::failure("The internal audio device is not available", alsaError(name, "open", e));
    }
    snd_pcm_hw_params_t* hw = nullptr;
    snd_pcm_hw_params_alloca(&hw);
    snd_pcm_uframes_t buffer = period * periods;
    int e = snd_pcm_hw_params_any(p->pcm, hw);
    if (e >= 0)
        e = snd_pcm_hw_params_set_access(p->pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED);
    if (e >= 0)
        e = snd_pcm_hw_params_set_format(p->pcm, hw, format);
    if (e >= 0)
        e = snd_pcm_hw_params_set_channels(p->pcm, hw, channels);
    if (e >= 0)
        e = snd_pcm_hw_params_set_rate(p->pcm, hw, rate, 0);
    if (e >= 0)
        e = snd_pcm_hw_params_set_period_size(p->pcm, hw, period, 0);
    if (e >= 0)
        e = snd_pcm_hw_params_set_buffer_size_near(p->pcm, hw, &buffer);
    if (e >= 0)
        e = snd_pcm_hw_params(p->pcm, hw);
    if (e < 0)
        return R::failure("The internal audio device refuses the format", alsaError(name, "hw_params", e));
    snd_pcm_sw_params_t* sw = nullptr;
    snd_pcm_sw_params_alloca(&sw);
    snd_pcm_sw_params_current(p->pcm, sw);
    // Never started by a write: MAIN and PHONES are linked, and a threshold start of either one would start both with
    // the other still empty (an instant xrun of the pair). startAll() fills every stream, then starts them together.
    snd_pcm_uframes_t boundary = 0;
    snd_pcm_sw_params_get_boundary(sw, &boundary);
    snd_pcm_sw_params_set_start_threshold(p->pcm, sw, boundary);
    snd_pcm_sw_params_set_avail_min(p->pcm, sw, period);
    if (int s = snd_pcm_sw_params(p->pcm, sw); s < 0)
        return R::failure("The internal audio device refuses the start settings", alsaError(name, "sw_params", s));
    return p;
}

const char* const kOutputNames[] = {"MAIN L", "MAIN R",   "OUT 3",         "OUT 4",        "OUT 5", "OUT 6",
                                    "OUT 7",  "OUT 8",    "PHONES L",      "PHONES R",     "FILTER SEND L",
                                    "FILTER SEND R"};
const char* const kInputNames[] = {"LINE IN L", "LINE IN R", "FILTER RETURN L", "FILTER RETURN R"};

// Whether a request for `asked` channels (−1 = all) reaches past the first `upTo`.
bool wants(int asked, int upTo) noexcept { return asked < 0 || asked > upTo; }
} // namespace

CodecGroup::CodecGroup(hal::AudioDeviceInfo info, const CodecOptions& options, const base::threads::ThreadMap& map)
    : info_(std::move(info)), options_(options), map_(map)
{
}

CodecGroup::~CodecGroup() { stop(); }

base::Result<std::unique_ptr<CodecGroup>> CodecGroup::open(hal::AudioDeviceInfo info, const hal::AudioRequest& request,
                                                           const CodecOptions& options,
                                                           const base::threads::ThreadMap& map)
{
    using R = base::Result<std::unique_ptr<CodecGroup>>;
    if (std::abs(request.rate - 44100.0) > 0.5)
        return R::failure("The internal audio device runs at 44.1 kHz only", std::to_string(request.rate));
    std::unique_ptr<CodecGroup> d(new CodecGroup(std::move(info), options, map));
    const auto period = static_cast<snd_pcm_uframes_t>(std::clamp(request.periodFrames, 64, 2048));
    const auto periods = static_cast<unsigned>(std::clamp(request.periods, 2, 8));
    const bool djs = options.djs1000;
    auto main = openPcm(options.mainPcm, SND_PCM_STREAM_PLAYBACK, djs ? SND_PCM_FORMAT_S24_LE : SND_PCM_FORMAT_S16_LE,
                        djs ? 2 : boards::kMainPcmChannels, 44100, period, periods);
    if (! main)
        return main.error();
    d->main_ = std::move(main.value());
    d->format_ = {44100.0, static_cast<int>(period), static_cast<int>(periods), 0, options.phonesFirst(),
                  djs ? hal::SampleFormat::S24 : hal::SampleFormat::S16};
    if (! options.phonesPcm.empty() && wants(request.outputChannels, options.phonesFirst()))
    {
        if (auto p = openPcm(options.phonesPcm, SND_PCM_STREAM_PLAYBACK, SND_PCM_FORMAT_S24_LE, 2, 44100, period,
                             periods))
        {
            d->phones_ = std::move(p.value());
            d->linked_ = snd_pcm_link(d->main_->pcm, d->phones_->pcm) == 0; // one start for both, best effort
            d->format_.outputChannels += 2;
        }
        else
            d->note_ += "PHONES unavailable (" + p.error().detail + "); ";
    }
    if (! options.lineInPcm.empty() && wants(request.inputChannels, 0))
    {
        if (auto c = openPcm(options.lineInPcm, SND_PCM_STREAM_CAPTURE, SND_PCM_FORMAT_S24_LE, 2, 44100, period,
                             periods))
        {
            d->lineIn_ = std::move(c.value());
            d->format_.inputChannels = 2;
        }
        else
            d->note_ += "LINE IN unavailable (" + c.error().detail + "); ";
    }
    // The filter loop follows PHONES and LINE IN (its channels come after theirs).
    if (! options.loopPcm.empty() && d->phones_ && wants(request.outputChannels, io::kSendFirst))
    {
        if (auto p = openPcm(options.loopPcm, SND_PCM_STREAM_PLAYBACK, SND_PCM_FORMAT_S24_LE, 2, 44100, period,
                             periods))
        {
            d->send_ = std::move(p.value());
            d->format_.outputChannels += 2;
        }
        else
            d->note_ += "FILTER SEND unavailable (" + p.error().detail + "); ";
    }
    if (! options.loopPcm.empty() && d->lineIn_ && wants(request.inputChannels, 2))
    {
        if (auto c = openPcm(options.loopPcm, SND_PCM_STREAM_CAPTURE, SND_PCM_FORMAT_S24_LE, 2, 44100, period,
                             periods))
        {
            d->return_ = std::move(c.value());
            d->format_.inputChannels += 2;
        }
        else
            d->note_ += "FILTER RETURN unavailable (" + c.error().detail + "); ";
    }
    d->wantPhones_ = d->phones_ != nullptr;
    d->wantLineIn_ = d->lineIn_ != nullptr;
    d->wantSend_ = d->send_ != nullptr;
    d->wantReturn_ = d->return_ != nullptr;
    for (int c = 0; c < d->format_.outputChannels; ++c) // the DJS-1000's outputs 2-3 are PHONES
        d->outputNames_.push_back({kOutputNames[djs && c >= 2 ? io::kPhonesFirst + c - 2 : c]});
    for (int c = 0; c < d->format_.inputChannels; ++c)
        d->inputNames_.push_back({kInputNames[c]});
    if (djs)
        d->mainBytes_.assign(period * 2, 0);
    else
        d->tdm_.assign(period * boards::kMainPcmChannels, 0);
    d->silence_.assign(period * boards::kMainPcmChannels / 2, 0); // int32 words: 32 bytes a frame, the widest stream
    d->phonesBytes_.assign(period * 2, 0);
    d->lineBytes_.assign(period * 2, 0);
    d->sendBytes_.assign(period * 2, 0);
    d->returnBytes_.assign(period * 2, 0);
    d->buffers_.allocate(d->format_.inputChannels, d->format_.outputChannels, static_cast<int>(period));
    return d;
}

hal::AnalogLoop* CodecGroup::analogLoop() noexcept { return options_.loop; }

std::string CodecGroup::describe() const
{
    const std::string layout = options_.djs1000 ? " stereo S24 (MAIN)"
                                                : " TDM16 S16 (MAIN " + std::to_string(options_.map[0].left) + "/" +
                                                      std::to_string(options_.map[0].right) + ")";
    return options_.mainPcm + layout + (phones_ ? ", PHONES " + options_.phonesPcm : "") +
           (linked_ ? " (linked)" : "") + (lineIn_ ? ", LINE IN " + options_.lineInPcm : "") +
           (send_ ? ", FILTER SEND" : "") + (return_ ? ", FILTER RETURN " + options_.loopPcm : "") +
           (note_.empty() ? "" : "; " + note_);
}

base::Result<void> CodecGroup::start(hal::AudioCallback& callback)
{
    if (thread_.joinable())
        return {};
    callback_ = &callback;
    callback.prepare(format_);
    quit_.store(false, std::memory_order_release);
    lost_.store(false, std::memory_order_release);
    // Prepared and prefilled here, started by the audio thread once its first period is in (run()): started here, the
    // streams ran while the thread was still being created and making its first period, and MAIN, with 2 periods of
    // prefill, sometimes ran dry before the thread's first write (measured 2026-12-03, about 1 start in 3).
    if (! prepareAll())
        return base::Result<void>::failure("The internal audio device cannot start",
                                           options_.mainPcm + ": " + snd_strerror(lastError_.load()));
    pendingStart_ = true;
    auto t =base::threads::spawn(map_, base::threads::Role::Audio, [this] { run(); }, "audio");
    if (! t)
        return base::Result<void>::failure("The audio thread cannot start", t.error().detail);
    thread_ = std::move(t.value());
    if (options_.audioLive != nullptr)
        options_.audioLive->store(true, std::memory_order_release);
    return {};
}

void CodecGroup::stop()
{
    if (options_.audioLive != nullptr) // the panel mutes the outputs before the streams stop
        options_.audioLive->store(false, std::memory_order_release);
    quit_.store(true, std::memory_order_release);
    if (thread_.joinable())
        thread_.join();
    // Slaves first, MAIN (the clock master's stream) last; PHONES leaves MAIN's link before either stops.
    if (linked_ && phones_)
        snd_pcm_unlink(phones_->pcm);
    linked_ = false;
    for (auto* p : {return_.get(), send_.get(), lineIn_.get(), phones_.get(), main_.get()})
        if (p != nullptr)
            snd_pcm_drop(p->pcm);
}

int CodecGroup::prefillPeriods() const noexcept { return std::max(1, format_.periods - 1); }

void CodecGroup::fillSilence(Pcm& p) noexcept
{
    const auto period = static_cast<snd_pcm_uframes_t>(format_.periodFrames);
    for (int k = 0; k < prefillPeriods(); ++k)
        (void) snd_pcm_writei(p.pcm, silence_.data(), period); // zeros: as long as a TDM16 S16 or a stereo S24 period
}

bool CodecGroup::reopen() noexcept
{
    // The same streams, closed and opened again. After a MAIN xrun, drop + prepare is not enough on the unit's kernel:
    // the restarted DMA reports the position where the stream stopped (2 periods in), so MAIN is at once past its
    // prefill and xruns again, restart after restart (measured 2026-12-03: PREPARED 0/0 → XRUN 512/512 within 3 ms).
    // A freshly opened stream starts from 0. Every secondary stream open() opened is tried again (want*_), a few
    // times right away (the codec may still be busy closing); one still missing is left out of this restart and
    // tried again by a later one (run(): auxMissing()), and counted (AudioStats::auxLost).
    const auto period = static_cast<snd_pcm_uframes_t>(format_.periodFrames);
    const auto periods = static_cast<unsigned>(format_.periods);
    const bool djs = options_.djs1000;
    const bool phones = wantPhones_, lineIn = wantLineIn_, send = wantSend_, ret = wantReturn_;
    const auto openAux = [&](const std::string& name, snd_pcm_stream_t dir) -> std::unique_ptr<Pcm>
    {
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            if (attempt > 0)
                base::os::sleepForNs(5'000'000);
            if (auto p = openPcm(name, dir, SND_PCM_FORMAT_S24_LE, 2, 44100, period, periods))
                return std::move(p.value());
        }
        auxLost_.fetch_add(1, std::memory_order_relaxed);
        return nullptr;
    };
    return_.reset();
    send_.reset();
    lineIn_.reset();
    phones_.reset();
    main_.reset();
    linked_ = false;
    auto m = openPcm(options_.mainPcm, SND_PCM_STREAM_PLAYBACK, djs ? SND_PCM_FORMAT_S24_LE : SND_PCM_FORMAT_S16_LE,
                     djs ? 2 : boards::kMainPcmChannels, 44100, period, periods);
    if (! m)
        return false;
    main_ = std::move(m.value());
    if (phones && (phones_ = openAux(options_.phonesPcm, SND_PCM_STREAM_PLAYBACK)))
        linked_ = snd_pcm_link(main_->pcm, phones_->pcm) == 0;
    if (lineIn)
        lineIn_ = openAux(options_.lineInPcm, SND_PCM_STREAM_CAPTURE);
    if (send && phones_) // the loop follows PHONES (as in open())
        send_ = openAux(options_.loopPcm, SND_PCM_STREAM_PLAYBACK);
    if (ret && lineIn_)
        return_ = openAux(options_.loopPcm, SND_PCM_STREAM_CAPTURE);
    return true;
}

bool CodecGroup::auxMissing() const noexcept
{
    return (wantPhones_ && ! phones_) || (wantLineIn_ && ! lineIn_) || (wantSend_ && ! send_) ||
           (wantReturn_ && ! return_);
}

bool CodecGroup::prepareAll() noexcept
{
    // Every stream from a standstill: stopped, prepared, prefillPeriods() of silence in each playback buffer (room for
    // the audio thread's first periods). Nothing starts by itself (see openPcm): startStreams() starts them.
    for (auto* p : {main_.get(), phones_.get(), send_.get(), lineIn_.get(), return_.get()})
        if (p != nullptr)
            snd_pcm_drop(p->pcm);
    for (auto* p : {main_.get(), phones_.get(), send_.get(), lineIn_.get(), return_.get()})
        if (p != nullptr)
            if (const int r = snd_pcm_prepare(p->pcm); r < 0 && p == main_.get())
            {
                lastError_.store(r, std::memory_order_relaxed);
                return false;
            }
    for (auto* p : {main_.get(), phones_.get(), send_.get()})
        if (p != nullptr)
            fillSilence(*p);
    return true;
}

bool CodecGroup::startAll() noexcept { return prepareAll() && startStreams(); }

bool CodecGroup::startStreams() noexcept
{
    // One start each, back to back: MAIN (PHONES with it when linked), the filter send, the captures, so no stream
    // runs while another is empty.
    if (const int r = snd_pcm_start(main_->pcm); r < 0)
    {
        lastError_.store(r, std::memory_order_relaxed);
        return false;
    }
    if (phones_ && ! linked_)
        snd_pcm_start(phones_->pcm);
    for (auto* p : {send_.get(), lineIn_.get(), return_.get()})
        if (p != nullptr)
            snd_pcm_start(p->pcm);
    return true;
}

bool CodecGroup::writeMain() noexcept
{
    const auto period = static_cast<snd_pcm_uframes_t>(format_.periodFrames);
    snd_pcm_uframes_t done = 0;
    int stalls = 0;
    while (done < period)
    {
        const auto n = snd_pcm_writei(main_->pcm, mainFrames(done), period - done);
        if (n >= 0)
        {
            done += static_cast<snd_pcm_uframes_t>(n);
            continue;
        }
        if (n == -EINTR)
            continue;
        if (n == -EAGAIN)
        {
            if (quit_.load(std::memory_order_acquire))
                return true; // stopping: the period is not needed any more
            // A full MAIN buffer: wait for room (poll, woken by the period interrupt) instead of retrying, which spun
            // the audio core at 100 % with the stream lock taking interrupts off. A wait that times out three times in a row is a stalled DMA.
            if (snd_pcm_wait(main_->pcm, 50) == 0 && ++stalls >= 3)
            {
                stalls = 0;
                lastError_.store(-EIO, std::memory_order_relaxed);
                errors_.fetch_add(1, std::memory_order_relaxed);
                if (! restartMain())
                    return false;
            }
            continue;
        }
        lastError_.store(static_cast<int>(n), std::memory_order_relaxed);
        if (n == -EPIPE || n == -ESTRPIPE)
            xruns_.fetch_add(1, std::memory_order_relaxed);
        else
            errors_.fetch_add(1, std::memory_order_relaxed);
        if (! restartMain())
            return false; // the codec is gone
    }
    return true;
}

bool CodecGroup::restartMain() noexcept
{
    // Any MAIN error (an xrun, a DMA timeout, -EIO, a stream left in a bad state) opens every stream again (reopen())
    // and starts them together (startAll), a few times, before the device counts as lost. Restarts that follow each
    // other within 100 ms leave the streams stopped (silent) a little longer each time instead of spinning. (The
    // retries are from app-template 2.0.2, where a stream error otherwise ended the audio thread.)
    const std::int64_t now = base::os::monotonicNs();
    quickRestarts_ = now - lastRestartNs_ < 100'000'000 ? quickRestarts_ + 1 : 0;
    if (quickRestarts_ >= 3 && ! quit_.load(std::memory_order_acquire))
        base::os::sleepForNs(std::min<std::int64_t>(quickRestarts_, 10) * 10'000'000);
    for (int attempt = 0; attempt < 50 && ! quit_.load(std::memory_order_acquire); ++attempt)
    {
        if (reopen() && startAll())
        {
            lastRestartNs_ = base::os::monotonicNs();
            if (! auxMissing())
                auxRetries_ = 0, nextAuxRetryNs_ = 0;
            else if (auxRetries_ < kAuxRetries)
                nextAuxRetryNs_ = lastRestartNs_ + kAuxRetryNs; // run() restarts again then (a short gap on MAIN)
            else
                nextAuxRetryNs_ = 0; // given up: the next xrun's restart still tries
            return true;
        }
        errors_.fetch_add(1, std::memory_order_relaxed);
        base::os::sleepForNs(20'000'000);
    }
    return false;
}

void CodecGroup::writeAux(Pcm& p, const std::int32_t* bytes) noexcept
{
    const auto period = static_cast<snd_pcm_uframes_t>(format_.periodFrames);
    const auto n = snd_pcm_writei(p.pcm, bytes, period);
    if (n == static_cast<snd_pcm_sframes_t>(period))
        return;
    auxDrops_.fetch_add(1, std::memory_order_relaxed); // full, short or an xrun: never wait for it
    if (n != -EPIPE || (&p == phones_.get() && linked_))
        return; // linked PHONES: the pair stopped together, and MAIN's next write restarts every stream
    snd_pcm_prepare(p.pcm); // a stream of its own: refilled and started again on its own
    fillSilence(p);
    snd_pcm_start(p.pcm);
}

void CodecGroup::readCapture(Pcm& p, std::int32_t* bytes, int firstInput, float gain) noexcept
{
    const auto period = static_cast<snd_pcm_sframes_t>(format_.periodFrames);
    snd_pcm_t* pcm = p.pcm;
    auto avail = snd_pcm_avail_update(pcm);
    if (avail < 0) // an overrun (or the device is gone): restart the capture
    {
        captureGaps_.fetch_add(1, std::memory_order_relaxed);
        snd_pcm_prepare(pcm);
        snd_pcm_start(pcm);
        avail = 0;
    }
    if (avail > 2 * period) // one period behind, never more than two
        snd_pcm_forward(pcm, static_cast<snd_pcm_uframes_t>(avail - 2 * period));
    float* l = buffers_.input(firstInput);
    float* r = buffers_.input(firstInput + 1);
    const int fade = std::min(kCaptureFade, static_cast<int>(period));
    if (avail >= period && snd_pcm_readi(pcm, bytes, static_cast<snd_pcm_uframes_t>(period)) == period)
    {
        io::unpackS24(bytes, static_cast<int>(period), l, r, gain);
        if (p.fadeIn) // the first period after a gap or a start: no step up from silence
            for (int k = 0; k < fade; ++k)
            {
                const float g = static_cast<float>(k + 1) / static_cast<float>(fade + 1);
                l[k] *= g;
                r[k] *= g;
            }
        p.fadeIn = false;
        p.lastL = l[period - 1];
        p.lastR = r[period - 1];
        return;
    }
    captureGaps_.fetch_add(1, std::memory_order_relaxed);
    std::fill(l, l + period, 0.0f);
    std::fill(r, r + period, 0.0f);
    for (int k = 0; k < fade; ++k) // no step down to silence either
    {
        const float g = 1.0f - static_cast<float>(k + 1) / static_cast<float>(fade + 1);
        l[k] = p.lastL * g;
        r[k] = p.lastR * g;
    }
    p.lastL = p.lastR = 0.0f;
    p.fadeIn = true;
}

void CodecGroup::run() noexcept
{
    base::rt::ScopedRealtimeThread realtime; // as every audio device's thread: the RT checks, the plug-ins' audio thread
    const int frames = format_.periodFrames;
    std::array<const float*, 2 * io::kTdmPairs> logical {};
    std::uint64_t index = 0;
    std::int64_t wake = base::os::monotonicNs();
    while (! quit_.load(std::memory_order_acquire))
    {
        if (pendingStart_) // the captures have not started: silence in
            for (int c = 0; c < format_.inputChannels; ++c)
            {
                float* in = buffers_.input(c);
                std::fill(in, in + frames, 0.0f);
            }
        if (lineIn_ && ! pendingStart_)
            readCapture(*lineIn_, lineBytes_.data(), 0, 1.0f);
        if (return_ && ! pendingStart_)
            readCapture(*return_, returnBytes_.data(), 2, options_.returnGain);
        for (int c = 0; c < format_.outputChannels; ++c)
        {
            float* out = const_cast<float*>(buffers_.output(c));
            std::fill(out, out + frames, 0.0f);
        }
        const std::int64_t begin = base::os::monotonicNs();
        callback_->process(buffers_.io(index, wake));
        const std::int64_t spent = base::os::monotonicNs() - begin;
        if (options_.djs1000)
            io::packS24(buffers_.output(0), buffers_.output(1), frames, options_.mainGain, mainBytes_.data());
        else
        {
            for (int c = 0; c < 2 * io::kTdmPairs; ++c)
                logical[static_cast<std::size_t>(c)] = buffers_.output(c);
            io::packTdm(logical, frames, options_.map, options_.mainGain, tdm_.data(),
                        options_.dither ? &dither_ : nullptr);
        }
        if (phones_)
        {
            const float knob =
                options_.phonesLevel != nullptr ? options_.phonesLevel->load(std::memory_order_relaxed) : 1.0f;
            io::packS24(buffers_.output(options_.phonesFirst()), buffers_.output(options_.phonesFirst() + 1), frames,
                        options_.phonesGain * knob, phonesBytes_.data());
            writeAux(*phones_, phonesBytes_.data());
        }
        if (send_)
        {
            io::packS24(buffers_.output(io::kSendFirst), buffers_.output(io::kSendFirst + 1), frames, options_.sendGain,
                        sendBytes_.data());
            writeAux(*send_, sendBytes_.data());
        }
        if (! writeMain())
        {
            if (options_.audioLive != nullptr)
                options_.audioLive->store(false, std::memory_order_release);
            lost_.store(true, std::memory_order_release);
            callback_->stopped();
            return;
        }
        if (pendingStart_)
        {
            // The first period is in behind the prefill (MAIN full, the others a period short of it): start now.
            pendingStart_ = false;
            if (! startStreams() && ! restartMain())
            {
                if (options_.audioLive != nullptr)
                    options_.audioLive->store(false, std::memory_order_release);
                lost_.store(true, std::memory_order_release);
                callback_->stopped();
                return;
            }
        }
        const std::int64_t now = base::os::monotonicNs();
        const std::int64_t periodNs = static_cast<std::int64_t>(frames) * 1'000'000'000 / 44100;
        load_.record(spent, periodNs);
        if (nextAuxRetryNs_ != 0 && now >= nextAuxRetryNs_)
        {
            ++auxRetries_; // a secondary stream did not come back after a restart: once more, from the start
            nextAuxRetryNs_ = 0;
            if (! restartMain())
            {
                if (options_.audioLive != nullptr)
                    options_.audioLive->store(false, std::memory_order_release);
                lost_.store(true, std::memory_order_release);
                callback_->stopped();
                return;
            }
        }
        wake = now;
        ++index;
        periods_.fetch_add(1, std::memory_order_relaxed);
    }
}

hal::AudioStats CodecGroup::stats() const noexcept
{
    hal::AudioStats s;
    s.periods = periods_.load(std::memory_order_relaxed);
    s.xruns = xruns_.load(std::memory_order_relaxed);
    s.outputLatencyFrames = static_cast<std::int64_t>(format_.periodFrames) * format_.periods;
    s.inputLatencyFrames = lineIn_ ? format_.periodFrames : 0;
    s.load = load_.last();
    s.auxDrops = auxDrops_.load(std::memory_order_relaxed);
    s.captureGaps = captureGaps_.load(std::memory_order_relaxed);
    s.errors = errors_.load(std::memory_order_relaxed);
    s.auxLost = auxLost_.load(std::memory_order_relaxed);
    s.lastError = lastError_.load(std::memory_order_relaxed);
    return s;
}
} // namespace deck::platform::imx6
