// Track popups (v1 ui/screens/trackmenu/TrackMenuScreen.cpp "TRACK TYPE"): the TRACK TYPE ListPopup the context bar's
// type button opens (UI-225), bound to track.type.
#include "gui/popups/Popups.h"

#include <vector>

namespace gui::popups
{
namespace
{
// TRACK TYPE items in the mockup's order, valued by the catalogue's track.type (SAMPLE 0, THRU 1, MIDI 2, AS-1 3); the
// AS-1 item is named as in the manual ("Turn the rotary selector to select [TORAIZ AS-1]", p.40).
void trackTypes(std::string_view, std::vector<ListItem>& out)
{
    out.push_back({"SAMPLE", {}, {}, 0});
    out.push_back({"THRU", {}, {}, 1});
    out.push_back({"MIDI", {}, {}, 2});
    out.push_back({"TORAIZ AS-1", {}, {}, 3});
}
constexpr ListSpec kTrackTypeList {
    .id = "track.type", .title = "TRACK TYPE", .source = &trackTypes, .binds = "track.type"};
} // namespace

void registerTrackPopups(PopupRegistry& r)
{
    r.add({.kind = PopupSpec::Kind::List, .id = "track.type", .title = "TRACK TYPE", .list = &kTrackTypeList});
}
} // namespace gui::popups
