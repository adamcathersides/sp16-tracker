#include "platform/linux/midi/LinuxMidiSystem.h"

#include "platform/shared/linux/midi/RawMidi.h"

#include <sys/epoll.h>
#include <unistd.h>

namespace platform::linux_desktop
{
namespace alsa = platform::shared::linux_alsa;

LinuxMidiSystem::LinuxMidiSystem() : watch_({"sound"})
{
    const int a = watch_.handle(), b = announce_.handle();
    if (a < 0 || b < 0)
    {
        handle_ = a >= 0 ? a : b;
        return;
    }
    handle_ = ::epoll_create1(EPOLL_CLOEXEC);
    for (const int fd : {a, b})
    {
        epoll_event ev {};
        ev.events = EPOLLIN;
        ev.data.fd = fd;
        if (handle_ >= 0)
            ::epoll_ctl(handle_, EPOLL_CTL_ADD, fd, &ev);
    }
}

LinuxMidiSystem::~LinuxMidiSystem()
{
    if (handle_ >= 0 && handle_ != watch_.handle() && handle_ != announce_.handle())
        ::close(handle_);
}

std::vector<hal::MidiPortInfo> LinuxMidiSystem::list()
{
    std::vector<hal::MidiPortInfo> out {alsa::seqVirtualInfo()};
    for (auto& e : alsa::listSequencer())
        out.push_back(std::move(e.info));
    for (auto& e : alsa::listRawMidi())
        out.push_back(std::move(e.info));
    return out;
}

base::Result<std::unique_ptr<hal::MidiPort>> LinuxMidiSystem::open(const std::string& id)
{
    if (id == alsa::kSeqVirtualId || id == "raw:virtual")
        return alsa::openSeqVirtual();
    if (id.starts_with("seq:"))
    {
        for (const auto& e : alsa::listSequencer())
            if (e.info.id == id)
                return alsa::openSeqPort(e);
    }
    else
        for (const auto& e : alsa::listRawMidi())
            if (e.info.id == id)
                return alsa::openRawMidi(e.info, e.device);
    return base::Result<std::unique_ptr<hal::MidiPort>>::failure("MIDI port not found", id);
}
} // namespace platform::linux_desktop
