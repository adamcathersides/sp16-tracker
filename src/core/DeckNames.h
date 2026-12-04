// freesp16's short names for deck's namespaces, force-included in every freesp16 file (cmake/Flags.cmake): the app's
// code says base::Log, hal::Platform, sp16::Control::Play, djs1000::is, platform::shared::… for deck::base::Log, deck::hal::… .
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
namespace deck::djs1000
{
}
namespace deck::platform
{
}
namespace deck::render
{
}
namespace deck::midi
{
}

namespace base = deck::base;
namespace hal = deck::hal;
namespace sp16 = deck::sp16;
namespace djs1000 = deck::djs1000;
namespace platform = deck::platform;

// deck's 2D drawing (DrawList, the renderers, the glyph atlas) is part of the GUI's vocabulary: gui::DrawList ….
namespace gui
{
using namespace ::deck::render;
}

// deck's MIDI parser and DIN budget are part of the app's midi:: (midi::Parser, midi::Message …).
namespace midi
{
using namespace ::deck::midi;
}
