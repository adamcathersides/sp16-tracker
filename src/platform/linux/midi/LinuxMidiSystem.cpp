#include "platform/linux/midi/LinuxMidiSystem.h"

#include "platform/shared/linux/midi/RawMidi.h"

namespace platform::linux_desktop
{
namespace alsa = platform::shared::linux_alsa;

namespace
{
constexpr const char* kVirtualId = "raw:virtual";

hal::MidiPortInfo virtualPort()
{
    hal::MidiPortInfo p;
    p.id = kVirtualId;
    p.name = "freesp16 (ALSA sequencer)";
    p.kind = hal::MidiPortKind::Sequencer;
    p.input = p.output = true;
    return p;
}
} // namespace

std::vector<hal::MidiPortInfo> LinuxMidiSystem::list()
{
    std::vector<hal::MidiPortInfo> out;
    for (auto& e : alsa::listRawMidi())
        out.push_back(std::move(e.info));
    out.push_back(virtualPort());
    return out;
}

base::Result<std::unique_ptr<hal::MidiPort>> LinuxMidiSystem::open(const std::string& id)
{
    if (id == kVirtualId)
        return alsa::openRawMidi(virtualPort(), "virtual");
    for (const auto& e : alsa::listRawMidi())
        if (e.info.id == id)
            return alsa::openRawMidi(e.info, e.device);
    return base::Result<std::unique_ptr<hal::MidiPort>>::failure("MIDI port not found", id);
}
} // namespace platform::linux_desktop
