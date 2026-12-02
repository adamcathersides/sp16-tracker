// The platform: everything the program needs from the machine it runs on (plan §13). Exactly one implementation is
// compiled into a build (DECK_PLATFORM: sp16 | linux | headless); app/ creates it with hal::createPlatform().
// Optional devices return null (a desktop has no Strip; headless has no Display unless asked for one).
#pragma once

#include "deck/hal/App.h"
#include "deck/hal/Audio.h"
#include "deck/hal/Board.h"
#include "deck/hal/Clock.h"
#include "deck/hal/Display.h"
#include "deck/hal/Input.h"
#include "deck/hal/Midi.h"
#include "deck/hal/System.h"

#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace deck::hal
{
// key=value settings the platform reads (the app's .conf on the unit, the command line / config file on the desktop).
using PlatformSettings = std::map<std::string, std::string>;

class Platform
{
public:
    virtual ~Platform() = default;

    virtual std::string_view id() const noexcept = 0; // "sp16", "linux", "headless"
    virtual std::string describe() const = 0;         // one line for the log
    virtual Capabilities caps() const noexcept = 0;
    virtual const BoardProfile& board() const noexcept = 0;

    virtual Clock& clock() noexcept = 0;
    virtual AudioSystem& audio() noexcept = 0;
    virtual MidiSystem& midi() noexcept = 0;
    virtual Storage& storage() noexcept = 0;
    virtual Power& power() noexcept = 0;
    virtual Sensors& sensors() noexcept = 0;
    virtual SystemTuning& tuning() noexcept = 0;
    // The thread map every thread of the program is spawned with, the platform's own device threads included. Starts
    // as tuning().threadMap(); app/ passes it to tuning().apply() once before any thread starts.
    virtual base::threads::ThreadMap& threadMap() noexcept = 0;
    virtual Display* display() noexcept { return nullptr; }
    virtual TouchInput* touch() noexcept { return nullptr; }
    virtual Panel* panel() noexcept { return nullptr; }
    virtual Strip* strip() noexcept { return nullptr; }
    virtual Network* network() noexcept { return nullptr; }
    virtual KeyBindings* keyBindings() noexcept { return nullptr; } // KEYBOARD MAP (a desktop's keyboard)

    // UI thread, once per frame: window-system events (desktop), touch debounce … False when the user asked to quit
    // (window closed).
    virtual bool pumpEvents() { return true; }
};

// Sets the app identity (setAppIdentity), then builds the platform this build was compiled for.
base::Result<std::unique_ptr<Platform>> createPlatform(const AppIdentity& app, const PlatformSettings& settings);
} // namespace deck::hal
