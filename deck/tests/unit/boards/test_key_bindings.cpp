// KEYBOARD MAP (boards/sp16/keyboard/KeyBindings): the default map's rows (fork 0.2.2: the classic tracker keyboard,
// bindings with modifiers), a capture through the KeyMap (the next key binds, any key and modifiers; Esc cancels), the
// moved control no longer answers to its old key and the key's previous control is left without one, reset, and the
// overrides as preference text.
#include "deck/boards/sp16/Controls.h"
#include "deck/boards/sp16/keyboard/KeyBindings.h"
#include "deck/boards/sp16/keyboard/KeyMap.h"

#include <catch_amalgamated.hpp>

#include <algorithm>

using namespace deck::sp16::keyboard;
using deck::hal::Control;

namespace
{
const deck::hal::KeyBindings::Row& row(const std::vector<deck::hal::KeyBindings::Row>& rows, Control c)
{
    const auto it = std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return r.control == c; });
    REQUIRE(it != rows.end());
    return *it;
}

std::vector<deck::hal::ControlEvent> tap(KeyMap& map, int code, unsigned mods = 0)
{
    std::vector<deck::hal::ControlEvent> out;
    map.key(code, mods, true, false, 0, out);
    map.key(code, mods, false, false, 0, out);
    return out;
}
} // namespace

TEST_CASE("key bindings: the tracker keyboard's rows; capture (any key, with modifiers), the moved and the robbed "
          "control, reset, save / restore")
{
    namespace C = deck::sp16::Control;
    KeyBindings keys;
    KeyMap map;
    map.setResolver(&keys);
    auto rows = keys.rows();
    CHECK(row(rows, C::ExtNote1).key == "Z");
    CHECK(row(rows, C::ExtNote13).key == "Q"); // the upper octave's C: Q first (and ,)
    CHECK(row(rows, C::ExtNote32).key == "]");
    CHECK(row(rows, C::ExtPlayStop).key == "SPACE");
    CHECK(row(rows, C::Rec).key == "ESC");
    CHECK(row(rows, C::ExtRowUp).key == "UP");
    CHECK(row(rows, C::ExtTrackPrev).key == "SHIFT+TAB");
    CHECK(row(rows, C::ExtUndo).key == "CTRL+Z");
    CHECK(row(rows, C::ExtRedo).key == "CTRL+SHIFT+Z");
    CHECK(row(rows, C::Back).key == "CTRL+B");
    CHECK(row(rows, C::Bar1).key == "F1");
    CHECK(row(rows, C::ExtOctaveUp).key == "NUM *");
    CHECK_FALSE(row(rows, C::ExtNote1).changed);
    CHECK(std::is_sorted(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.control < b.control; }));
    CHECK_FALSE(keys.capture(deck::sp16::pad(1))); // the pads have no key in the tracker layout

    // Bind PLAY / STOP to the Enter key; Enter leaves SELECT push.
    REQUIRE(keys.capture(C::ExtPlayStop));
    const auto before = keys.revision();
    CHECK(tap(map, kKeyReturn).empty()); // taken by the capture
    CHECK(keys.capturing() == deck::hal::kNoControl);
    CHECK(keys.revision() != before);
    rows = keys.rows();
    CHECK(row(rows, C::ExtPlayStop).key == "RETURN");
    CHECK(row(rows, C::ExtPlayStop).changed);
    CHECK(row(rows, C::SelectorPush).key == "\xE2\x80\x94"); // Return was SELECT push's
    auto e = tap(map, kKeyReturn);
    REQUIRE(e.size() == 2);
    CHECK(e[0].control == C::ExtPlayStop);
    CHECK(tap(map, ' ').empty()); // the old key no longer does it

    // A binding with a modifier: Ctrl + P = PLAY / STOP; plain P stays a note.
    REQUIRE(keys.capture(C::ExtPlayStop));
    CHECK(tap(map, 'p', kModCtrl).empty());
    CHECK(row(keys.rows(), C::ExtPlayStop).key == "CTRL+P");
    e = tap(map, 'p', kModCmd); // Cmd counts as Ctrl
    REQUIRE_FALSE(e.empty());
    CHECK(e[0].control == C::ExtPlayStop);
    e = tap(map, 'p');
    REQUIRE_FALSE(e.empty());
    CHECK(e[0].control == C::ExtNote29);

    // Esc cancels a capture.
    REQUIRE(keys.capture(C::ExtNote1));
    CHECK(tap(map, kKeyEscape).empty());
    CHECK(keys.capturing() == deck::hal::kNoControl);
    CHECK(row(keys.rows(), C::ExtNote1).key == "Z");

    // Preference text round trip (a chord: code | mods << 24).
    const auto text = keys.save();
    CHECK(text == "ext.playStop=" + std::to_string(chordOf('p', kModCtrl)));
    KeyBindings other;
    other.restore(text + ",nonsense,play=-3,pad.1=97,ext.note.1=" + std::to_string(kKeyUp));
    CHECK(row(other.rows(), C::ExtPlayStop).key == "CTRL+P");
    CHECK(row(other.rows(), C::ExtNote1).key == "UP"); // any key now (the arrows too)
    CHECK(row(other.rows(), C::ExtRowUp).key == "\xE2\x80\x94");

    keys.reset(C::ExtPlayStop);
    rows = keys.rows();
    CHECK(row(rows, C::ExtPlayStop).key == "SPACE");
    CHECK(keys.save().empty());
}
