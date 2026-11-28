// The unit's internal audio device (plan §13.1 "CodecGroup", replaces v1's juce-alsa AudioOut and the codec half of
// AlsaOutput): the AK4458 TDM16 PCM is the master and paces the period thread with blocking writes; the AK4452,0
// PHONES playback (S24_LE, best-effort snd_pcm_link to the master) and LINE IN capture (S24_LE, never linked: a
// linked capture's overrun stops the whole group, seen on a unit) run beside it non-blocking, one 44.1 kHz domain.
// The capture is kept one period behind, never more than two (snd_pcm_forward).
//
// Logical channels (CodecMap.h): outputs MAIN L/R, OUT 3…8, PHONES L/R; inputs LINE IN L/R (when asked for). Fixed
// −6 dB on the DAC pairs and PHONES by default (F111), main_gain / phones_gain override. The analog filter loop's
// controls are analogLoop() (AnalogLoop.h); its send/return stream (hw:ak4452audio,1) is not opened yet.
#pragma once

#include "base/os/Thread.h"
#include "base/threads/ThreadMap.h"
#include "hal/Audio.h"
#include "platform/imx6/boards/Sp16Board.h"
#include "platform/shared/audio/PlanarBuffers.h"

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace platform::imx6
{
class Imx6AnalogLoop;

struct CodecOptions
{
    std::string mainPcm = boards::kMainPcm;
    std::string phonesPcm = boards::kPhonesPcm; // "" = no PHONES stream
    std::string lineInPcm = boards::kPhonesPcm; // "" = no LINE IN capture
    boards::TdmMap map = boards::kTdmMap;
    float mainGain = 0.5f, phonesGain = 0.5f;
    Imx6AnalogLoop* loop = nullptr; // the filter board's controls (may be null)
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
    bool lost() const noexcept override { return lost_.load(std::memory_order_relaxed); }
    hal::AnalogLoop* analogLoop() noexcept override;
    std::string describe() const;

    struct Pcm; // opaque: snd_pcm_t

private:
    CodecGroup(hal::AudioDeviceInfo info, const CodecOptions& options, const base::threads::ThreadMap& map);
    void run() noexcept;
    bool writeMain() noexcept;
    void writePhones() noexcept;
    void readLineIn() noexcept;
    void prefill() noexcept;

    hal::AudioDeviceInfo info_;
    CodecOptions options_;
    const base::threads::ThreadMap& map_;
    hal::AudioFormat format_;
    std::vector<hal::ChannelInfo> inputNames_, outputNames_;
    std::unique_ptr<Pcm> main_, phones_, lineIn_;
    bool linked_ = false;
    std::vector<std::int16_t> tdm_;
    std::vector<std::int32_t> phonesBytes_, lineBytes_;
    shared::PlanarBuffers buffers_;
    hal::AudioCallback* callback_ = nullptr;
    base::os::Thread thread_;
    std::atomic<bool> quit_ {false}, lost_ {false};
    std::atomic<std::uint64_t> periods_ {0}, xruns_ {0}, auxDrops_ {0}, captureGaps_ {0};
    std::atomic<std::uint32_t> loadPermille_ {0};
    std::string note_;
};
} // namespace platform::imx6
