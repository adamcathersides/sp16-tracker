// MIDI ports of a Linux desktop (plan §13.2): every raw MIDI device of the sound cards (USB interfaces, snd-virmidi,
// PCI cards), and "raw:virtual", a port in the ALSA sequencer other programs connect to (aconnect, a DAW's MIDI
// settings). Hot-plug through the kernel's "sound" uevents. The full sequencer client and JACK MIDI arrive with P7L.
#pragma once

#include "hal/Midi.h"
#include "platform/shared/linux/system/Uevent.h"

namespace platform::linux_desktop
{
class LinuxMidiSystem final : public hal::MidiSystem
{
public:
    LinuxMidiSystem() : watch_({"sound"}) {}
    std::vector<hal::MidiPortInfo> list() override;
    base::Result<std::unique_ptr<hal::MidiPort>> open(const std::string& id) override;
    int changeHandle() const noexcept override { return watch_.handle(); }
    std::uint64_t changeCount() noexcept override { return watch_.count(); }

private:
    shared::linux_sys::HotplugWatch watch_;
};
} // namespace platform::linux_desktop
