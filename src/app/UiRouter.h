// The screens' data and commands in the application (plan §12.2 viewmodel / domain commands): the GUI asks
// ScreenHost::view(name) for a screen's data struct (the <Name>View.h structs next to the screens) and sends
// ScreenHost::command(UiCommand) for every model edit or action that is not a parameter. The router maps both to the
// providers the app's areas register (app/views/*): a view provider fills its struct from the model and the engine and
// returns it; a command handler applies the edit (domain:: operations through the CommandBus, or a subsystem call).
//
// Command ids match exactly, or by prefix when registered with a trailing '.' ("arranger." takes every
// "arranger.*"); an exact registration wins over a prefix. Frame hooks run once per GUI frame before the shell builds
// (state that must follow the engine: queued scene switches, capture progress).
//
// Message thread only. Providers return pointers valid until the next call of the same provider.
#pragma once

#include "gui/core/ScreenHost.h"

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace edit
{
class CommandBus;
}

namespace hal
{
class KeyBindings;
class Platform;
}

namespace gui
{
struct UiState;
}

namespace app
{
class Document;
class EngineHost;
class ControllerHost;
class ExtAudioHost;
class MidiHost;
class SampleHost;
class SettingsValues;
struct StripLive;

// What an area's providers may reach. Pointers may be null (no engine without a device is still an engine; no document
// with document=0; no platform in tests). `host` is set once the shell exists.
struct AppContext
{
    edit::CommandBus* bus = nullptr; // never null once the GUI runs
    EngineHost* engine = nullptr;
    SampleHost* samples = nullptr;
    Document* document = nullptr;
    SettingsValues* settings = nullptr;
    hal::Platform* platform = nullptr;
    MidiHost* midi = nullptr;          // the MIDI ports (null: midi=0, tests)
    ExtAudioHost* extAudio = nullptr;  // the external audio interface (null: no master device, tests)
    ControllerHost* controllers = nullptr; // the MIDI controllers (null: no MIDI, tests)
    hal::KeyBindings* keys = nullptr;      // KEYBOARD MAP (null: the platform has no keyboard)
    const StripLive* strip = nullptr;      // the touch strip's live contact (null: not observed)
    gui::ScreenHost* host = nullptr;
    // The UI's selection (1-based track / scene / pattern as UiState holds them).
    const gui::UiState* state() const;
};

class UiRouter
{
public:
    using Command = std::function<bool(const gui::UiCommand&)>;
    using View = std::function<const void*()>;
    using Frame = std::function<void(double nowMs)>;

    void addCommand(std::string_view idOrPrefix, Command c);
    void addView(std::string_view name, View v);
    void addFrame(Frame f) { frames_.push_back(std::move(f)); }

    // False: no handler, or the handler refused (the screen shows its own refusal).
    bool command(const gui::UiCommand& c) const;
    const void* view(std::string_view name) const;
    void frame(double nowMs) const;

    bool hasCommand(std::string_view id) const;
    std::size_t commands() const noexcept { return exact_.size() + prefixes_.size(); }
    std::size_t views() const noexcept { return views_.size(); }

private:
    std::map<std::string, Command, std::less<>> exact_;
    std::vector<std::pair<std::string, Command>> prefixes_; // longest first
    std::map<std::string, View, std::less<>> views_;
    std::vector<Frame> frames_;
};
} // namespace app
