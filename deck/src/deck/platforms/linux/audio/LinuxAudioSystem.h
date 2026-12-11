// Audio devices of a Linux desktop (plan §13.2): the sound server through ALSA's "default" PCM, every ALSA card's
// PCMs by card id ("alsa:hw:CARD=USB,DEV=0"), the JACK server ("jack", when libjack loads and a server runs; build
// option DECK_WITH_JACK) and the software devices (null, offline, file:<path>). Hot-plug through the kernel's "sound"
// uevents.
//
// Settings: jack=off (never load libjack), jack_library=<path> (e.g. PipeWire's libjack without pw-jack),
// jack_client=<name> (default: the app id), jack_connect=0 (no auto-connection to the system ports), jack_midi=0.
#pragma once

#include "deck/base/threads/ThreadMap.h"
#include "deck/hal/Audio.h"
#include "deck/hal/Platform.h"
#include "deck/os/DynLib.h"
#include "deck/platforms/shared/linux/system/Uevent.h"

#include <memory>
#include <optional>

namespace deck::platform::linux_desktop
{
namespace jack
{
struct JackApi;
}
class JackMidiPorts;

// The rates a master ALSA device is tried at, the request's first: a card that cannot run at 44.1 kHz still opens,
// at the closest engine-friendly rate (88.2 before 48 before 96), and the app converts (plan §8.6). Pure; tested.
std::vector<double> masterRateOrder(double requested);

class LinuxAudioSystem final : public hal::AudioSystem
{
public:
    explicit LinuxAudioSystem(const base::threads::ThreadMap& map, const hal::PlatformSettings& settings = {});
    ~LinuxAudioSystem() override;
    std::vector<hal::AudioDeviceInfo> list() override;
    base::Result<std::unique_ptr<hal::AudioDevice>> open(const hal::AudioRequest& request) override;
    int changeHandle() const noexcept override { return watch_.handle(); }
    std::uint64_t changeCount() noexcept override { return watch_.count(); }

    // The MIDI ports of the JACK device opened last, while it exists (null otherwise; jack_midi=0: never).
    std::shared_ptr<JackMidiPorts> jackMidi() const { return jackMidi_.lock(); }

private:
    const jack::JackApi* jackApi(); // loaded on first use; null without libjack or with jack=off

    const base::threads::ThreadMap& map_;
    hal::PlatformSettings settings_;
    shared::linux_sys::HotplugWatch watch_; // sound cards plugged and unplugged
    base::os::DynLib jackLibrary_;
    std::unique_ptr<jack::JackApi> jack_;
    [[maybe_unused]] bool jackTried_ = false;
    std::weak_ptr<JackMidiPorts> jackMidi_;
};
} // namespace deck::platform::linux_desktop
