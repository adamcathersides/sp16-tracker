// Thread roles (plan §7.1). Every long-lived thread of the program has one; the platform's ThreadMap says what
// scheduling each role gets on that platform, and base::threads::spawn applies it before the thread does any work.
//
// The roles of the enum are the ones the platform layers and every app share. An app adds its own with defineRole():
// a name for the `thread_map` setting and the built-in role whose scheduling it starts from (kMaxRoles in all).
// Define them during static initialisation or start-up, before a ThreadMap is built or a thread spawned:
//
//   inline const base::threads::Role kPdjlRole = base::threads::defineRole("pdjl", base::threads::Role::Hotplug);
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace deck::base::threads
{
enum class Role : std::uint8_t
{
    Ui,       // main loop, domain, viewmodels
    Render,   // GL submit + present / soft raster
    Worker,   // library scan, decode, import, SceneImage build, save, render-to-disk
    Audio,    // the master device's period loop; runs the engine
    Dsp,      // fork-join helper: renders a partition of the tracks each block
    Stream,   // sample prefetch
    Recorder, // live-sampling disk writer
    Clock,    // MIDI clock out
    MidiIn,   // one per MIDI input: read, parse, stamp
    Panel,    // the unit's panel link (pad fast path)
    UsbAudio, // one per secondary audio device
    MidiOut,  // one per MIDI output: deadline writer
    Strip,    // touch strip reader
    DevMgr,   // audio device manager
    Hotplug,  // hot-plug listener
    Watchdog, // heartbeat monitor
    Count     // the built-in roles; app roles follow (defineRole)
};

inline constexpr std::size_t kBuiltinRoleCount = static_cast<std::size_t>(Role::Count);
inline constexpr std::size_t kMaxRoles = 32;

// Roles defined so far: the built-ins, then the app's in the order they were defined.
std::size_t roleCount() noexcept;
std::string_view roleName(Role r) noexcept;
std::optional<Role> roleFromName(std::string_view name) noexcept;
// The built-in role whose scheduling an app role starts from; a built-in role is its own.
Role roleBase(Role r) noexcept;

// Adds an app role (or returns the one already defined under `name`). Aborts past kMaxRoles. [start-up only]
Role defineRole(std::string_view name, Role like) noexcept;

// Roles whose threads run DSP: denormals are flushed to zero on them.
constexpr bool runsDsp(Role r) noexcept { return r == Role::Audio || r == Role::Dsp || r == Role::UsbAudio; }
} // namespace deck::base::threads
