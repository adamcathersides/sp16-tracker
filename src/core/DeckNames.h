// freesp16's short names for deck's namespaces, force-included in every freesp16 file (cmake/Flags.cmake): the app's
// code says base::Log, hal::Platform, sp16::Control::Play, platform::shared::… for deck::base::Log, deck::hal::… .
// deck's own code never sees these aliases (it is built as its own CMake project).
#pragma once

namespace deck::base
{
}
namespace deck::hal
{
}
namespace deck::sp16
{
}
namespace deck::platform
{
}

namespace base = deck::base;
namespace hal = deck::hal;
namespace sp16 = deck::sp16;
namespace platform = deck::platform;
