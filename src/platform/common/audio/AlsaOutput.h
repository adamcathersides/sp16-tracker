// Direct ALSA playback on a PCM opened by name (shared by imx6 and linux): "alsa-direct".
// The PCM name, its channel count and the logical port map are parameters (AlsaOutputConfig):
//  - imx6: the device's master codec, hw:ak4458audio,0, 16 interleaved S16 channels at 44.1 kHz only, MAIN L/R on
//    channels 12/14 (sp16-emulator docs/audio-jack-map.md), OUT3-4 = 8/10, OUT5-6 = 4/6, OUT7-8 = 0/2 (inferred,
//    not observed; the map is the setting audio_map) and PHONES on the second PCM hw:ak4452audio,0 channels 0/1
//    (AlsaOutputConfig::auxDevice).
//  - linux: `default` (or the setting audio_device), 2 channels, MAIN = 0/1, the other ports absent; snd_pcm_writei
//    (RW interleaved access, no mmap), so it works through the PipeWire/PulseAudio ALSA plugins.
// JUCE's ALSA backend only opens devices it enumerated, and the codec is not enumerable in the emulator; this thin
// device opens it by name, runs its own SCHED_FIFO thread and writes only the live channels into a pre-zeroed
// interleaved buffer (no per-period conversion of silent channels).
//
// Period / latency: AudioConfig (periodFrames × periods, default 256 × 3 = 17.4 ms), overridden by AlsaOutputConfig
// and then by the environment `<PREFIX>_AUDIO_PERIOD` / `<PREFIX>_AUDIO_PERIODS` (e.g. 128 × 3 once measured on
// hardware). Period 32…2048 frames, 2…8 periods. The engine runs fixed 64-frame blocks behind any period.
//
// Xrun recovery (NFR-012/013 detection side): an underrun (-EPIPE) or suspend (-ESTRPIPE) is counted in
// stats().xruns and recovered with snd_pcm_recover; the rest of that period is dropped and the stream restarts
// at the start threshold (one period). When recovery fails (device gone, -ENODEV/-EIO) the PCM is closed and reopened
// with the same format and period every 100 ms until it works or stop() is called — the engine keeps its buffers
// (same period size), so nothing is reallocated. stats().realtime says whether SCHED_FIFO was granted.
#pragma once

#include "core/audio/InputChannels.h"
#include "platform/Platform.h"
#include "platform/common/audio/AlsaBridge.h"
#include "platform/common/audio/PcmFormat.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace platform::common
{
// One entry per logical port, in AudioPort order.
using AlsaPortMap = std::array<PortInfo, static_cast<int>(AudioPort::Count)>;

// MAIN on interleaved channels left/right, every other port absent.
constexpr AlsaPortMap mainOnly(std::int8_t left, std::int8_t right) noexcept
{
    return {{{AudioPort::Main, left, right},
             {AudioPort::Out34, -1, -1},
             {AudioPort::Out56, -1, -1},
             {AudioPort::Out78, -1, -1},
             {AudioPort::Phones, -1, -1},
             {AudioPort::FilterSend, -1, -1}}};
}

// "main:12/14,out34:8/10,…" (names main, out34, out56, out78, phones, filtersend; L/R = interleaved channels, -1 =
// absent) applied over `base`; false (and `base` unchanged) when a field does not parse (MIX-032).
bool parsePortMap(const std::string& text, AlsaPortMap& base);

struct AlsaOutputConfig
{
    std::string device = "default";
    unsigned channels = 2;
    unsigned periodFrames = 0; // 0 = AudioConfig::periodFrames
    unsigned periods = 0;      // 0 = AudioConfig::periods
    AlsaPortMap ports = mainOnly(0, 1);
    // An optional second PCM that plays one logical port on its channels 0/1 (imx6: PHONES on
    // hw:ak4452audio,0). Opened non-blocking with the main PCM's rate and period and written once per period after
    // it, so it can never stall the main stream (a full buffer drops that period, counted in auxDrops()); the two
    // PCMs are linked (snd_pcm_link, best effort) to start together — both run off the codec's one clock.
    // Empty = none. When it does not open, the port is absent (logged in start()'s info).
    std::string auxDevice {};
    unsigned auxChannels = 2;
    AudioPort auxPort = AudioPort::Phones;
    // A fixed gain on the aux PCM's samples (imx6 PHONES: 0.5, the reference's FixedAttenuator −6 dB of every DAC pair,
    // research signal-flow.md F111, which the AK4452 headphone stage needs as headroom; setting phones_gain).
    float auxGain = 1.0f;
    bool auxS16 = false; // force S16_LE on the aux PCM (setting phones_format=s16; default: S24_LE when offered)
    // An optional send/return loop (imx6: the analog filter on hw:ak4452audio,1, "Send & Return"): its playback plays
    // the FilterSend port on channels 0/1 and its capture becomes the engine's input channels 2/3, the AFS return
    // (AnalogFilterSlot: the EXTERNAL processor). Both non-blocking and NOT linked to the main PCM. The capture runs
    // from the open and is read one period behind (a period it cannot fill is silence, counted in loopDrops()); a return
    // that brings no frame for 0.5 s is reported absent (input 2/3 null: the AFS falls back to its MODEL) until frames
    // come back. Empty = none; when either direction does not open, FilterSend and the return are absent.
    std::string loopDevice {};
    // A fixed gain on the loop's send (imx6: 0.5, the reference's FixedAttenuator −6 dB, which is also on its filter
    // send pair, F111): the drive's +5.1 dBFS OVER threshold then sits just under the send DAC's full scale.
    float loopGain = 1.0f;
    // A fixed gain on every port of the main PCM (imx6: 0.5, the reference's FixedAttenuator −6 dB on its main and
    // assignable DAC pairs, F111; setting main_gain). The engine's float full scale is then +6 dBFS: a track at
    // VELOCITY 127 (×2) with a full-scale sample reaches the DAC's full scale instead of clipping it.
    float mainGain = 1.0f;
    // `channels` = 0 takes the device's own minimum (a USB interface: a Scarlett 8i6 only opens with its 6 playback /
    // 10 capture channels, a 2-channel interface with 2). `s32` plays S32_LE when the device offers it (USB interfaces
    // are 32-bit containers), else S16_LE.
    bool s32 = false;
    // A capture PCM whose channels become engine inputs (core/audio/InputChannels.h): imx6 LINE IN =
    // hw:ak4452audio,0 (the AK5386 input ADC shares the PHONES port, AUD5) at in[0]/[1]; a USB interface = its own PCM
    // at in[4 …] (USB input 1 …). Opened non-blocking, NOT linked to the main PCM (an overrun of a linked capture
    // stops the playback), started at once and read one period behind like the filter's return (a short period is
    // silence, counted in captureDrops()). Format: S32_LE when `s32` and offered, else S24_LE, else S16_LE — each read
    // with its own conversion (PcmFormat.h). `captureChannels` = 0: the device's own minimum. Empty = none; one that
    // does not open leaves those inputs absent (null), never a failed start.
    std::string captureDevice {};
    int captureFirst = 0;         // AudioIO::in index of the capture's channel 0
    unsigned captureChannels = 2; // channels to open (0 = the device's minimum); at most kMaxInputs − captureFirst used
    // A device that can vanish (a USB interface; plan D1, D9): the rate must be AudioConfig::sampleRate exactly (no
    // _near: the engine stays at 44.1 kHz), the main PCM runs non-blocking with snd_pcm_wait (200 ms), and an
    // unrecoverable error (-ENODEV, -EIO, -EBADFD, -ESHUTDOWN, a failed recover, three silent waits in a row) ends
    // the audio thread with lost() = true instead of reopening: the app switches to another device.
    bool removable = false;
    // HYBRID (plan §3.3): a USB interface beside this device, on its own clock, bridged to this one's (AlsaBridge.h):
    // its inputs become engine inputs 4 …, its output pair k plays the logical port bridgePairs[k] (the codec's ports,
    // mirrored). Losing it (unplugged) leaves this device playing: bridgeLost() turns true, inputs 4 … go absent.
    // Empty = none.
    std::string bridgeDevice {};
    std::vector<AudioPort> bridgePairs {AudioPort::Main, AudioPort::Out34, AudioPort::Out56, AudioPort::Out78};
};

// A class-compliant USB audio interface on `pcm` ("hw:USB,0"): every playback channel it has (MAIN = 1/2, OUT3-4 =
// 3/4, OUT5-6 = 5/6, OUT7-8 = 7/8 when it has them; the rest fold into MAIN), every capture channel as engine inputs
// 4 … (USB input 1 …), S32_LE where offered, exactly 44.1 kHz, removable (plan D1, D9).
AlsaOutputConfig usbInterfaceConfig(const std::string& pcm, unsigned periodFrames = 0, unsigned periods = 0);

class AlsaOutput final : public AudioDevice
{
public:
    explicit AlsaOutput(AlsaOutputConfig config = {}) : device_(std::move(config)), ports_(device_.ports) {}
    ~AlsaOutput() override { stop(); }

    std::string_view id() const noexcept override { return "alsa-direct"; }
    std::span<const PortInfo> ports() const noexcept override { return ports_; }
    bool start(const AudioConfig&, engine::AudioProcessor&, std::string& info) override; // message thread
    void stop() override;
    AudioStats stats() const noexcept override;
    std::uint64_t xruns() const noexcept override { return xruns_.load(std::memory_order_relaxed); }
    std::uint64_t reopens() const noexcept { return reopens_.load(std::memory_order_relaxed); }
    std::uint64_t auxDrops() const noexcept { return auxDrops_.load(std::memory_order_relaxed); }
    std::uint64_t loopDrops() const noexcept { return loopDrops_.load(std::memory_order_relaxed); }
    std::uint64_t captureDrops() const noexcept { return capDrops_.load(std::memory_order_relaxed); }
    bool captureOpen() const noexcept { return cap_ != nullptr; }
    bool lost() const noexcept override { return lost_.load(std::memory_order_acquire); }
    // A bridge asked for that would not open counts as lost too (the app falls back to INTERNAL the same way).
    bool bridgeLost() const noexcept override
    {
        return ! device_.bridgeDevice.empty() && pcm_ != nullptr && (! bridgeOpen_ || bridge_.lost());
    }
    std::uint64_t inputMask() const noexcept override { return inputMask_.load(std::memory_order_acquire); }
    std::uint64_t bridgeDrops() const noexcept { return bridge_.drops(); }
    bool analogLoop() const noexcept override { return loopIn_ != nullptr; }
    bool auxOpen() const noexcept { return aux_ != nullptr; }

private:
    // Opens and configures the PCM; `exactPeriod` (on reopen) refuses any period other than period_.
    bool open(unsigned wantPeriod, unsigned wantPeriods, bool exactPeriod, std::string& info);
    void close() noexcept;
    bool reopen() noexcept; // audio thread, failure path only
    void run();
    void convert() noexcept;
    bool openAux(std::string& info);
    void writeAux() noexcept; // audio thread: one period, non-blocking
    bool openLoop(std::string& info);
    void closeLoop() noexcept;
    void readLoop() noexcept;  // audio thread: the return's period (silence where it fell short), non-blocking
    void writeLoop() noexcept; // audio thread: the FilterSend port, non-blocking
    bool secondary(const PortInfo& p) const noexcept; // a port on aux_ / the loop, not in interleaved_
    bool openCapture(std::string& info);
    void closeCapture() noexcept;
    void readCapture() noexcept; // audio thread: the capture's last period (silence where it fell short)
    bool fatal(long err) noexcept; // audio thread (removable devices): err means the device is gone → lost_

    AlsaOutputConfig device_;
    AudioConfig config_ {};
    AlsaPortMap ports_;
    engine::AudioProcessor* processor_ = nullptr;
    void* pcm_ = nullptr; // snd_pcm_t*
    unsigned period_ = 0, periods_ = 0, rate_ = 0, buffer_ = 0;
    unsigned channels_ = 0;    // the main PCM's channel count as opened (AlsaOutputConfig::channels, or the device's)
    bool s32_ = false;         // the main PCM runs S32_LE (interleaved32_), else S16_LE (interleaved_)
    std::vector<std::int16_t> interleaved_;
    std::vector<std::int32_t> interleaved32_;
    void* cap_ = nullptr;      // snd_pcm_t* of AlsaOutputConfig::captureDevice, null = none
    PcmFormat capFormat_ = PcmFormat::S16;
    unsigned capChannels_ = 0, capUsed_ = 0;           // opened / handed to the engine
    std::vector<std::int32_t> capRaw_;                 // one interleaved period (S16 uses half of it)
    std::vector<float> capPlanar_;                     // capUsed_ channels, one period each
    std::array<float*, core::audio::kMaxInputs> capPlanes_ {};
    std::atomic<std::uint64_t> capDrops_ {0};
    std::atomic<std::uint64_t> inputMask_ {0};         // bit c = in_[c] delivered (start(); a lost bridge clears)
    AlsaBridge bridge_;                                // HYBRID's USB interface (AlsaOutputConfig::bridgeDevice)
    bool bridgeOpen_ = false;
    int numIn_ = 0;                                    // AudioIO::numIn
    unsigned silentWaits_ = 0;                         // audio thread (removable): snd_pcm_wait timeouts in a row
    std::atomic<bool> lost_ {false};
    void* aux_ = nullptr;                    // snd_pcm_t* of AlsaOutputConfig::auxDevice (null = none)
    std::vector<std::int16_t> auxInterleaved_;
    std::vector<std::int32_t> auxInterleaved32_; // S24_LE (auxS24_)
    bool auxS24_ = false;                        // the aux PCM runs S24_LE (else S16_LE)
    void* loopOut_ = nullptr;                    // snd_pcm_t* playback of loopDevice (null = no loop)
    void* loopIn_ = nullptr;                     // snd_pcm_t* capture of loopDevice
    bool loopOutS24_ = false, loopInS24_ = false;
    std::vector<std::int32_t> loopOut32_, loopIn32_;
    std::vector<std::int16_t> loopOut16_, loopIn16_;
    std::vector<float> loopReturn_;                     // L then R, one period each
    std::array<const float*, core::audio::kMaxInputs> in_ {}; // AudioIO::in (core/audio/InputChannels.h)
    unsigned loopStarved_ = 0, loopDeadPeriods_ = 1;   // audio thread: periods without return frames, the limit
    bool returnLive_ = false;                          // audio thread: in_[2]/[3] point at loopReturn_
    std::atomic<std::uint64_t> loopFrames_ {0};
    std::atomic<bool> loopLive_ {false};
    mutable std::atomic<float> loopSendPeak_ {0.0f}, loopReturnPeak_ {0.0f};
    std::vector<float> planar_;                                         // one period per live port channel
    std::array<float*, 2 * static_cast<int>(AudioPort::Count)> out_ {}; // AudioIO::out (null = absent port)
    std::thread thread_;
    std::atomic<bool> quit_ {false}, realtime_ {false};
    std::atomic<std::uint64_t> periodsDone_ {0}, xruns_ {0}, reopens_ {0}, auxDrops_ {0}, loopDrops_ {0};
};
} // namespace platform::common
