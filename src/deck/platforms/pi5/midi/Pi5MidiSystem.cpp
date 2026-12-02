#include "deck/platforms/pi5/midi/Pi5MidiSystem.h"

#include "deck/platforms/pi5/io/UartMidi.h"

#include <filesystem>

namespace deck::platform::pi5
{
Pi5MidiSystem::Pi5MidiSystem(linux_desktop::LinuxAudioSystem* audio, std::vector<std::string> uarts)
    : linux_(audio), uarts_(std::move(uarts))
{
}

std::vector<hal::MidiPortInfo> Pi5MidiSystem::list()
{
    auto out = linux_.list();
    std::error_code ec;
    for (const auto& device : uarts_)
        if (std::filesystem::exists(device, ec))
            out.push_back(uartMidiInfo(device));
    return out;
}

base::Result<std::unique_ptr<hal::MidiPort>> Pi5MidiSystem::open(const std::string& id)
{
    if (id.starts_with("uart:"))
        return openUartMidi(id.substr(5));
    return linux_.open(id);
}
} // namespace deck::platform::pi5
