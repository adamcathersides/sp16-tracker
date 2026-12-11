// The Raspberry Pi 5 board profile (BCM2712, four Cortex-A76): its audio comes from whatever device the app opens (USB
// interface, I2S DAC/codec HAT, HDMI), so the profile names MAIN and LINE IN; there is no analog filter loop.
//
// The core map: core 3 runs the audio period loop and core 1 its DSP helper (boot with isolcpus=1,3 nohz_full=1,3
// rcu_nocbs=1,3 to keep the kernel off them), core 2 takes MIDI, the clock and the input readers, core 0 the UI,
// rendering, the workers and the disk.
#pragma once

#include "deck/base/threads/ThreadMap.h"
#include "deck/boards/sp16/Board.h"
#include "deck/hal/Board.h"

#include <cstdint>

namespace deck::platform::pi5
{
inline constexpr hal::BoardProfile kPi5Board {
    "pi5",
    "Raspberry Pi 5",
    sp16::bit(sp16::OutputPort::Main),
    sp16::bit(sp16::InputPort::LineIn),
    false,
    sp16::kScreenWidth, // the SP-16 surface it runs, scaled to the attached screen
    sp16::kScreenHeight,
};

inline base::threads::ThreadMap pi5ThreadMap()
{
    using base::threads::Role;
    constexpr std::uint64_t c0 = 1u << 0, c1 = 1u << 1, c2 = 1u << 2, c3 = 1u << 3;
    auto m = base::threads::desktopThreadMap();
    const auto pin = [&m](Role r, std::uint64_t cores) { m[r].cores = cores; };
    pin(Role::Ui, c0);
    pin(Role::Render, c0);
    pin(Role::Worker, c0);
    pin(Role::Audio, c3);
    pin(Role::Dsp, c1);
    pin(Role::Stream, c0);
    pin(Role::Recorder, c0);
    pin(Role::Clock, c2);
    pin(Role::MidiIn, c2);
    pin(Role::Panel, c2);
    pin(Role::MidiOut, c2);
    pin(Role::UsbAudio, c2);
    pin(Role::Strip, c2);
    pin(Role::DevMgr, c0);
    pin(Role::Hotplug, c0);
    pin(Role::Watchdog, c0 | c2);
    m.inheritAppRoles();
    return m;
}
} // namespace deck::platform::pi5
