// Keeping real-time memory resident: no page fault may happen on the audio path.
#pragma once

#include <cstddef>

namespace deck::base::os
{
// Locks all current and future pages (mlockall). False when refused (RLIMIT_MEMLOCK); then lock() the arenas.
// On the SP-16 call it after the display is up: with MCL_FUTURE in force, the Vivante GPU driver's eglInitialize (which
// maps large areas) never returns (seen in app-template 2.0.1, whose fix locked MCL_CURRENT only).
bool lockAllMemory() noexcept;
bool lockMemory(const void* address, std::size_t bytes) noexcept;
// Touches every page of [address, address + bytes) so it is mapped now.
void prefault(void* address, std::size_t bytes) noexcept;
// Touches `bytes` of the calling thread's stack (call at thread start).
void prefaultStack(std::size_t bytes) noexcept;
std::size_t pageSize() noexcept;
} // namespace deck::base::os
