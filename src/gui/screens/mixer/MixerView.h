// What MIXER shows that is not a parameter value (v1 read fx::environment()): the effect names of the two bus slots of
// the current scene for the FX SETTING card. View name "mixer"; null = both NONE.
#pragma once

#include <string_view>

namespace gui::screens
{
struct MixerView
{
    std::string_view sendFx = "NONE", masterFx = "NONE";
};
} // namespace gui::screens
