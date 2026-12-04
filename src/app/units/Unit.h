// The units freesp16 runs on, and what differs between them. deck's sp16 platform drives two of Pioneer DJ's units
// (deck's boards/sp16 and boards/djs1000, Platform::board() says which): the SP-16, and the DJS-1000 of the same family,
// which shares its screen, pads and most of its keys. The rest of the app is written for that shared family and is the
// same on both; what one unit does that the other does not is here, one folder each:
//
//   units/sp16      the SP-16 (also a computer: deck's desktop and headless boards are the SP-16's layout)
//                   LINE IN and the filter's return opened at start-up; MAIN … OUT 7/8, PHONES, FILTER SEND
//   units/djs1000   the DJS-1000: LINE IN; MAIN then PHONES; its DJ section (TEMPO, SYNC, MASTER, FX, LIVE SAMPLING …)
//
// unitOf() picks one from the board the platform runs on. Bootstrap asks it how to open and map the audio device,
// SurfaceHost for the controls only that unit has (a UnitSection). UI thread only.
#pragma once

#include "app/EngineHost.h"

#include <memory>
#include <string_view>

namespace deck::hal
{
class AudioDevice;
struct BoardProfile;
struct ControlEvent;
} // namespace deck::hal
namespace engine
{
struct UiFeed;
}
namespace gui
{
class Shell;
}
namespace surface
{
class ShellPort;
struct LampFrame;
} // namespace surface

namespace app
{
class SettingsValues;

// A unit's own controls, asked before the shared surface (surface/InputRouter) for every control event.
class UnitSection
{
public:
    virtual ~UnitSection() = default;
    // True: the event was the section's (taken, even when it does nothing); false: the shared surface's.
    virtual bool control(const hal::ControlEvent& e) = 0;
    // Once per UI frame with the engine's feed; `nudging`: the surface's NUDGE is held.
    virtual void frame(const engine::UiFeed& feed, bool nudging) = 0;
    // The section's lamps, over the frame the shared surface painted.
    virtual void lamps(surface::LampFrame& f) const = 0;
};

// What a section works through: the GUI, the surface's screens, the engine (null without one), the settings (null in
// tests without them).
struct UnitHosts
{
    gui::Shell& shell;
    surface::ShellPort& port;
    EngineHost* engine = nullptr;
    SettingsValues* settings = nullptr;
};

class Unit
{
public:
    virtual ~Unit() = default;
    virtual std::string_view name() const noexcept = 0;
    // Open every input of the board's own codecs at start-up (a computer's microphone: only when asked for).
    virtual bool boardInputs(const hal::BoardProfile& board) const noexcept = 0;
    // How the opened device's channels map to the engine's ports.
    virtual EngineHost::ChannelMap channelMap(hal::AudioDevice& device) const noexcept = 0;
    // The controls only this unit has (null: none).
    virtual std::unique_ptr<UnitSection> section(const UnitHosts&) const { return nullptr; }
};

// The unit for the board the platform runs on: the DJS-1000's, else the SP-16's.
const Unit& unitOf(const hal::BoardProfile& board) noexcept;
} // namespace app
