#include "deck/base/threads/Role.h"

#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>

namespace deck::base::threads
{
namespace
{
// Constant-initialised, so app roles defined during static initialisation of any file find it ready.
constinit std::array<std::string_view, kMaxRoles> names {
    "ui",    "render",    "worker",   "audio",  "dsp",   "stream",  "recorder", "clock",
    "midi_in", "panel",   "usb_audio", "midi_out", "strip", "devmgr", "hotplug", "watchdog"};
constinit std::array<Role, kMaxRoles> bases {};
constinit std::atomic<std::size_t> count {kBuiltinRoleCount};

std::size_t indexOf(Role r) noexcept { return static_cast<std::size_t>(r); }
} // namespace

std::size_t roleCount() noexcept
{
    return count.load(std::memory_order_acquire);
}

std::string_view roleName(Role r) noexcept
{
    return indexOf(r) < roleCount() ? names[indexOf(r)] : std::string_view {"?"};
}

std::optional<Role> roleFromName(std::string_view name) noexcept
{
    const std::size_t n = roleCount();
    for (std::size_t i = 0; i < n; ++i)
        if (names[i] == name)
            return static_cast<Role>(i);
    return std::nullopt;
}

Role roleBase(Role r) noexcept
{
    return indexOf(r) < kBuiltinRoleCount || indexOf(r) >= roleCount() ? r : bases[indexOf(r)];
}

Role defineRole(std::string_view name, Role like) noexcept
{
    if (const auto existing = roleFromName(name))
        return *existing;
    const std::size_t i = count.load(std::memory_order_relaxed);
    if (i >= kMaxRoles)
    {
        std::fprintf(stderr, "base::threads::defineRole(\"%.*s\"): more than %zu roles\n", static_cast<int>(name.size()),
                     name.data(), kMaxRoles);
        std::abort();
    }
    names[i] = name;
    bases[i] = roleBase(like);
    count.store(i + 1, std::memory_order_release);
    return static_cast<Role>(i);
}
} // namespace deck::base::threads
