// The Pi 5's MIDI: everything the Linux desktop offers (ALSA sequencer and raw MIDI, USB MIDI devices; JACK MIDI with
// DECK_WITH_JACK) plus DIN MIDI on the UARTs named by midi_uart (UartMidi.h).
#pragma once

#include "deck/hal/Midi.h"
#include "deck/platforms/linux/midi/LinuxMidiSystem.h"

#include <string>
#include <vector>

namespace deck::platform::pi5
{
class Pi5MidiSystem final : public hal::MidiSystem
{
public:
    Pi5MidiSystem(linux_desktop::LinuxAudioSystem* audio, std::vector<std::string> uarts);

    std::vector<hal::MidiPortInfo> list() override;
    base::Result<std::unique_ptr<hal::MidiPort>> open(const std::string& id) override;
    int changeHandle() const noexcept override { return linux_.changeHandle(); }
    std::uint64_t changeCount() noexcept override { return linux_.changeCount(); }

private:
    linux_desktop::LinuxMidiSystem linux_;
    std::vector<std::string> uarts_;
};
} // namespace deck::platform::pi5
