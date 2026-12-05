// Keeping real-time memory resident: no page fault may happen on the audio path.
#pragma once

#include <cstddef>

namespace deck::base::os
{
// Locks every page mapped now (mlockall MCL_CURRENT): the program's code and what is allocated before the threads
// start. False when refused (RLIMIT_MEMLOCK); then lock() the arenas. Never MCL_FUTURE: with it in force, the Vivante
// GPU driver's eglInitialize on the SP-16 (3.0 kernel, galcore) faults pages into its device mappings and never
// returns. Pages allocated later are not locked; without swap (the unit has none) they stay resident anyway.
bool lockAllMemory() noexcept;
bool lockMemory(const void* address, std::size_t bytes) noexcept;
// Touches every page of [address, address + bytes) so it is mapped now.
void prefault(void* address, std::size_t bytes) noexcept;
// Touches `bytes` of the calling thread's stack (call at thread start).
void prefaultStack(std::size_t bytes) noexcept;
std::size_t pageSize() noexcept;
} // namespace deck::base::os
