// The TORAIZ SP-16 board profile (plan §13.1, decision D6): constexpr data — the logical ports the unit has, its
// codec topology (which PCM and which TDM slots carry each port), the analog filter loop and the screen.
//
// Audio (one 44.1 kHz domain, 22.5792 MHz; sp16-emulator docs/audio-jack-map.md, v1 MIX-032):
//   hw:ak4458audio,0  AUD4 TDM, 16 channels S16_LE in 8 two-channel DAC slots where only the even channel carries
//                     audio: MAIN = 12/14 (grade O, observed), OUT 3-4 = 8/10, OUT 5-6 = 4/6 (grade I, inferred),
//                     OUT 7-8 = 0/2; the odd channels are padding written as 0. The setting audio_map corrects the
//                     slots without a rebuild ("out34:8/10,out56:4/6").
//   hw:ak4452audio,0  AUD5 PHONES playback S24_LE (−6 dB fixed gain, F111) + LINE IN capture (AK5386) S24_LE; the
//                     clock master for AUD6.
//   hw:ak4452audio,1  AUD6 the analog filter's send (playback) and return (capture): never snd_pcm_link'ed.
#pragma once

#include "deck/base/threads/ThreadMap.h"
#include "deck/boards/sp16/Board.h"
#include "deck/hal/Board.h"

#include <array>

namespace deck::platform::imx6::boards
{
inline constexpr hal::BoardProfile kSp16 {
    "sp16",
    "TORAIZ SP-16",
    sp16::bit(sp16::OutputPort::Main) | sp16::bit(sp16::OutputPort::Out34) | sp16::bit(sp16::OutputPort::Out56) |
        sp16::bit(sp16::OutputPort::Out78) | sp16::bit(sp16::OutputPort::Phones) |
        sp16::bit(sp16::OutputPort::FilterSend),
    sp16::bit(sp16::InputPort::LineIn) | sp16::bit(sp16::InputPort::FilterReturn),
    true,
    sp16::kScreenWidth,
    sp16::kScreenHeight,
};

inline constexpr const char* kMainPcm = "hw:ak4458audio,0";
inline constexpr const char* kPhonesPcm = "hw:ak4452audio,0"; // PHONES out + LINE IN
inline constexpr const char* kLoopPcm = "hw:ak4452audio,1";   // the analog filter's send / return
inline constexpr int kMainPcmChannels = 16;

// A logical stereo port on the main TDM PCM.
struct TdmSlot
{
    sp16::OutputPort port;
    int left, right; // channels of the 16; −1 = not on this PCM
};
using TdmMap = std::array<TdmSlot, 4>;
inline constexpr TdmMap kTdmMap {{{sp16::OutputPort::Main, 12, 14},
                                  {sp16::OutputPort::Out34, 8, 10},
                                  {sp16::OutputPort::Out56, 4, 6},
                                  {sp16::OutputPort::Out78, 0, 2}}};
// The core map of plan §7.1 for the SP-16 (i.MX6Q, 4 cores): the desktop priorities, pinned, with the UI a little
// ahead of the workers on core 0. Core 3 is the engine's helper's alone: disk streaming and recording (which block on
// the stick) run with the control threads on core 2, the watchdog with the UI on core 0.
inline base::threads::ThreadMap unitThreadMap()
{
    using base::threads::Role;
    constexpr std::uint64_t c0 = 1u << 0, c1 = 1u << 1, c2 = 1u << 2, c3 = 1u << 3;
    auto m = base::threads::desktopThreadMap();
    const auto pin = [&m](Role r, std::uint64_t cores) { m[r].cores = cores; };
    m[Role::Ui].priority = -2;
    m[Role::Render].priority = -2;
    pin(Role::Ui, c0);
    pin(Role::Render, c0);
    pin(Role::Worker, c0 | c2);
    pin(Role::Audio, c1);
    pin(Role::Dsp, c3);
    pin(Role::Stream, c2);
    pin(Role::Recorder, c2);
    pin(Role::Clock, c2);
    pin(Role::MidiIn, c2);
    pin(Role::Panel, c2);
    pin(Role::MidiOut, c2);
    pin(Role::UsbAudio, c2);
    pin(Role::Strip, c2);
    pin(Role::DevMgr, c2);
    pin(Role::Hotplug, c2);
    pin(Role::Watchdog, c0);
    m.inheritAppRoles();
    return m;
}
} // namespace deck::platform::imx6::boards
