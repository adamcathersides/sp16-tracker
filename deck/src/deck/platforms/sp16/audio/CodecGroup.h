// The unit's internal audio device (plan §13.1 "CodecGroup", replaces v1's juce-alsa AudioOut and the codec half of
// AlsaOutput): the AK4458 TDM16 PCM is the master and paces the period thread (its writes wait for room in 50 ms
// steps, so stop() never waits on a stalled DMA for longer); the AK4452,0
// PHONES playback (S24_LE, best-effort snd_pcm_link to the master) and LINE IN capture (S24_LE, never linked: a
// linked capture's overrun stops the whole group, seen on a unit) run beside it non-blocking, one 44.1 kHz domain.
// The capture is kept one period behind, never more than two (snd_pcm_forward); after a gap it fades out to silence
// and back in over kCaptureFade samples instead of stepping. stop() stops the streams slaves first (return, send,
// line in, PHONES, then MAIN). The S16 TDM outputs get TPDF dither (dither=0 turns it off; silence stays exact).
//
// The analog filter's insert loop is the AK4452,1 pair: FILTER SEND playback and FILTER RETURN capture, both
// non-blocking and unlinked like PHONES and LINE IN (v1: the loop PCM takes its clocks from the AK4452,0 streams).
//
// Logical channels (CodecMap.h): outputs MAIN L/R, OUT 3…8, PHONES L/R, FILTER SEND L/R; inputs LINE IN L/R, FILTER
// RETURN L/R. A request for fewer channels (AudioRequest: −1 = all, 0 = none) leaves the later streams closed. Fixed
// −6 dB on the DAC pairs and PHONES by default (F111), main_gain / phones_gain override; the send is at unity. The
// filter board's controls are analogLoop() (AnalogLoop.h).
#pragma once

#include "deck/base/threads/ThreadMap.h"
#include "deck/hal/Audio.h"
#include "deck/os/Thread.h"
#include "deck/platforms/shared/audio/PlanarBuffers.h"
#include "deck/platforms/sp16/io/CodecMap.h"
#include "deck/platforms/sp16/boards/Sp16Board.h"

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace deck::platform::imx6
{
class Imx6AnalogLoop;

struct CodecOptions
{
    std::string mainPcm = boards::kMainPcm;
    std::string phonesPcm = boards::kPhonesPcm; // "" = no PHONES stream
    std::string lineInPcm = boards::kPhonesPcm; // "" = no LINE IN capture
    std::string loopPcm = boards::kLoopPcm;     // "" = no FILTER SEND / RETURN streams
    boards::TdmMap map = boards::kTdmMap;
    float mainGain = 0.5f, phonesGain = 0.5f, sendGain = 0.5f; // the stock −6 dB on every DAC pair (F111)
    bool dither = true; // TPDF dither on the S16 TDM outputs
    // The FILTER RETURN's makeup: 1 / sendGain keeps the loop at unity, so the return meets the MAIN pad once, as the
    // dry master does (the stock AUDIO TEST pads the send like the outputs and takes the return at 1.0). Negative: the
    // board returns the send phase-inverted (livesp16 RED-01), and the app gets the filter's output in phase.
    float returnGain = -2.0f;
    Imx6AnalogLoop* loop = nullptr; // the filter board's controls (may be null)
    // The DJS-1000 (Djs1000Board.h): MAIN is a plain stereo S24 stream, PHONES follows it as outputs 2-3, no TDM, no
    // OUT 3-8. Its front knob scales PHONES (phonesLevel), and audioLive tells the panel when a stream runs.
    bool djs1000 = false;
    std::atomic<float>* phonesLevel = nullptr;
    std::atomic<bool>* audioLive = nullptr;
    int phonesFirst() const noexcept { return djs1000 ? 2 : io::kPhonesFirst; }
};

class CodecGroup final : public hal::AudioDevice
{
public:
    static base::Result<std::unique_ptr<CodecGroup>> open(hal::AudioDeviceInfo info, const hal::AudioRequest& request,
                                                          const CodecOptions& options,
                                                          const base::threads::ThreadMap& map);
    ~CodecGroup() override;

    const hal::AudioDeviceInfo& info() const noexcept override { return info_; }
    const hal::AudioFormat& format() const noexcept override { return format_; }
    std::span<const hal::ChannelInfo> inputs() const noexcept override { return inputNames_; }
    std::span<const hal::ChannelInfo> outputs() const noexcept override { return outputNames_; }
    base::Result<void> start(hal::AudioCallback& callback) override;
    void stop() override;
    hal::AudioStats stats() const noexcept override;
    float takeLoad() noexcept override { return load_.take(); }
    bool lost() const noexcept override { return lost_.load(std::memory_order_relaxed); }
    hal::AnalogLoop* analogLoop() noexcept override;
    std::string describe() const override;

    struct Pcm; // opaque: snd_pcm_t
    static constexpr int kCaptureFade = 32; // samples of fade out / in around a capture gap

private:
    CodecGroup(hal::AudioDeviceInfo info, const CodecOptions& options, const base::threads::ThreadMap& map);
    void run() noexcept;
    bool writeMain() noexcept;
    // The MAIN stream's interleaved frames from `frame` on: the TDM16 words, or the DJS-1000's stereo S24.
    const void* mainFrames(std::size_t frame) const noexcept
    {
        return options_.djs1000 ? static_cast<const void*>(mainBytes_.data() + frame * 2)
                                : static_cast<const void*>(tdm_.data() + frame * boards::kMainPcmChannels);
    }
    bool restartMain() noexcept;
    void writeAux(Pcm& pcm, const std::int32_t* bytes) noexcept;
    void readCapture(Pcm& pcm, std::int32_t* bytes, int firstInput, float gain) noexcept;
    bool startAll() noexcept;                              // prepareAll() + startStreams()
    bool prepareAll() noexcept;                            // every stream stopped, prepared and prefilled
    bool startStreams() noexcept;                          // every prepared stream started, back to back
    bool reopen() noexcept;                                // every open stream closed and opened again
    void fillSilence(Pcm& pcm) noexcept;                   // prefillPeriods() of silence
    int prefillPeriods() const noexcept;

    hal::AudioDeviceInfo info_;
    CodecOptions options_;
    const base::threads::ThreadMap& map_;
    hal::AudioFormat format_;
    std::vector<hal::ChannelInfo> inputNames_, outputNames_;
    std::unique_ptr<Pcm> main_, phones_, lineIn_, send_, return_;
    bool linked_ = false;
    // The secondary streams open() opened: reopen() always tries these again, even when an earlier reopen() lost one
    // (it used to reopen only those still open, so one failed reopen dropped PHONES / LINE IN / the loop for good).
    bool wantPhones_ = false, wantLineIn_ = false, wantSend_ = false, wantReturn_ = false;
    static constexpr int kAuxRetries = 5;                      // later restarts for a missing secondary stream
    static constexpr std::int64_t kAuxRetryNs = 2'000'000'000; // apart
    int auxRetries_ = 0;                // audio thread: later restarts tried for a missing secondary stream
    std::int64_t nextAuxRetryNs_ = 0;   // audio thread: when the next one is due (0 = none)
    bool auxMissing() const noexcept;   // a wanted secondary stream is not open
    std::vector<std::int16_t> tdm_;
    io::TpdfDither dither_;
    std::vector<std::int32_t> silence_, mainBytes_, phonesBytes_, lineBytes_, sendBytes_, returnBytes_;
    shared::PlanarBuffers buffers_;
    hal::AudioCallback* callback_ = nullptr;
    base::os::Thread thread_;
    std::atomic<bool> quit_ {false}, lost_ {false};
    std::atomic<std::uint64_t> periods_ {0}, xruns_ {0}, auxDrops_ {0}, captureGaps_ {0}, errors_ {0}, auxLost_ {0};
    std::atomic<int> lastError_ {0};
    std::int64_t lastRestartNs_ = 0; // audio thread only
    int quickRestarts_ = 0;
    bool pendingStart_ = false; // prepared by start(), started by the audio thread after its first period
    hal::LoadMeter load_;
    std::string note_;
};
} // namespace deck::platform::imx6
