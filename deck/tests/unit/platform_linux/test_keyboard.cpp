// Keyboard input of the Linux desktop: X keysyms → KeyMap codes, the UI-120 map, the strip wheel. Ported from v1
// tests/unit/platform/test_linux_input.
#include "deck/boards/sp16/Controls.h"
#include "deck/boards/sp16/keyboard/KeyMap.h"
#include "deck/boards/sp16/keyboard/StripWheel.h"
#include "deck/platforms/linux/input/XKeyMap.h"

#include <catch_amalgamated.hpp>

// After Catch: X.h defines None, Always … as macros.
#include <X11/X.h>
#include <X11/keysym.h>

#include <vector>

using namespace deck::platform::linux_desktop;
using namespace deck::sp16::keyboard;
using Kind = deck::hal::ControlEvent::Kind;

TEST_CASE("x keysyms map to the KeyMap codes")
{
    CHECK(keyCodeForKeysym(XK_a) == 'a');
    CHECK(keyCodeForKeysym(XK_A) == 'a');
    CHECK(keyCodeForKeysym(XK_z) == 'z');
    CHECK(keyCodeForKeysym(XK_1) == '1');
    CHECK(keyCodeForKeysym(XK_minus) == '-');
    CHECK(keyCodeForKeysym(XK_bracketleft) == '[');
    CHECK(keyCodeForKeysym(XK_grave) == '`');
    CHECK(keyCodeForKeysym(XK_space) == ' ');
    CHECK(keyCodeForKeysym(XK_F1) == kKeyF1);
    CHECK(keyCodeForKeysym(XK_F12) == kKeyF1 + 11);
    CHECK(keyCodeForKeysym(XK_Left) == kKeyLeft);
    CHECK(keyCodeForKeysym(XK_Right) == kKeyRight);
    CHECK(keyCodeForKeysym(XK_Up) == kKeyUp);
    CHECK(keyCodeForKeysym(XK_Down) == kKeyDown);
    CHECK(keyCodeForKeysym(XK_Return) == kKeyReturn);
    CHECK(keyCodeForKeysym(XK_KP_Enter) == kKeyReturn);
    CHECK(keyCodeForKeysym(XK_Escape) == kKeyEscape);
    CHECK(keyCodeForKeysym(XK_Home) == kKeyHome);
    CHECK(keyCodeForKeysym(XK_Delete) == kKeyDelete);
    CHECK(keyCodeForKeysym(XK_BackSpace) == kKeyBackspace);
    CHECK(keyCodeForKeysym(XK_Shift_L) == 0);
    CHECK(keyCodeForKeysym(XK_Tab) == kKeyTab); // fork 0.2.2: the tracker keyboard's keys
    CHECK(keyCodeForKeysym(XK_ISO_Left_Tab) == kKeyTab);
    CHECK(keyCodeForKeysym(XK_Page_Up) == kKeyPageUp);
    CHECK(keyCodeForKeysym(XK_Page_Down) == kKeyPageDown);
    CHECK(keyCodeForKeysym(XK_End) == kKeyEnd);
    CHECK(keyCodeForKeysym(XK_Insert) == kKeyInsert);
    CHECK(keyCodeForKeysym(XK_KP_Divide) == kKeyKpDivide);
    CHECK(keyCodeForKeysym(XK_KP_Multiply) == kKeyKpMultiply);
    CHECK(keyCodeForKeysym(XK_eacute) == 0);

    CHECK(modsForState(0) == 0);
    CHECK(modsForState(ShiftMask) == kModShift);
    CHECK(modsForState(ControlMask | Mod1Mask) == (kModCtrl | kModAlt));
    CHECK(modsForState(Mod4Mask | LockMask | Mod2Mask) == kModCmd); // Caps/Num Lock ignored
    CHECK(modifierForKeysym(XK_Shift_R) == kModShift);
    CHECK(modifierForKeysym(XK_Control_L) == kModCtrl);
    CHECK(modifierForKeysym(XK_Alt_L) == kModAlt);
    CHECK(modifierForKeysym(XK_Super_L) == kModCmd);
    CHECK(modifierForKeysym(XK_a) == 0);

    // Through the tracker keyboard: z is C of OCT, space PLAY / STOP.
    KeyMap map;
    std::vector<deck::hal::ControlEvent> out;
    map.key(keyCodeForKeysym(XK_z), 0, true, false, 0, out);
    map.key(keyCodeForKeysym(XK_space), 0, true, false, 0, out);
    REQUIRE(out.size() == 2);
    CHECK(out[0].control == deck::sp16::Control::ExtNote1);
    CHECK(out[1].control == deck::sp16::Control::ExtPlayStop);
}

TEST_CASE("key map: the tracker keyboard — notes over two octaves, repeats only for the cursor, Alt = fine, Shift + Tab, "
          "Ctrl / Cmd shortcuts, releases, the text mode")
{
    namespace C = deck::sp16::Control;
    KeyMap map;
    std::vector<deck::hal::ControlEvent> out;
    REQUIRE(map.key('z', 0, true, false, 10, out));
    REQUIRE(out.back().control == C::ExtNote1);
    REQUIRE(out.back().value == 100); // a note key's velocity
    REQUIRE(out.back().timeNs == 10);
    REQUIRE(map.key('z', 0, true, true, 11, out)); // auto-repeat: ignored for notes
    REQUIRE(out.size() == 1);
    REQUIRE(map.key('z', 0, false, false, 12, out));
    REQUIRE(out.back().kind == Kind::Release);
    out.clear();
    map.key(']', 0, true, false, 0, out);
    CHECK(out.back().control == C::ExtNote32);
    map.key(',', 0, true, false, 0, out); // the upper octave's C on the lower row too
    CHECK(out.back().control == C::ExtNote13);
    map.key('2', 0, true, false, 0, out);
    CHECK(out.back().control == C::ExtNote14);

    out.clear();
    map.key(kKeyDown, 0, true, false, 0, out); // the cursor repeats
    map.key(kKeyDown, 0, true, true, 0, out);
    REQUIRE(out.size() == 2);
    CHECK(out[1].control == C::ExtRowDown);
    CHECK(out[1].kind == Kind::Press);
    map.key(kKeyDown, 0, false, false, 0, out);
    CHECK(out.back().kind == Kind::Release);

    out.clear();
    map.key(kKeyUp, kModAlt, true, false, 0, out); // fine: wrapped in Shift
    REQUIRE(out.size() == 3);
    CHECK(out[0].control == C::Shift);
    CHECK(out[1].control == C::ExtRowUp);
    CHECK(out[2].kind == Kind::Release);
    map.key(kKeyUp, kModAlt, false, false, 0, out);

    out.clear();
    map.key(kKeyTab, kModShift, true, false, 0, out); // SHIFT, then the previous track
    REQUIRE(out.size() == 2);
    CHECK(out[0].control == C::Shift);
    CHECK(out[1].control == C::ExtTrackPrev);
    map.key(kKeyTab, kModShift, false, false, 0, out);
    map.modifiers(0, 0, out);

    out.clear();
    map.key(kKeyUp, kModCtrl, true, false, 0, out);
    CHECK(out.back().control == C::ExtStepUp);
    map.key('z', kModCmd, true, false, 0, out);
    CHECK(out.back().control == C::ExtUndo);
    map.key(kKeyEscape, 0, true, false, 0, out);
    CHECK(out.back().control == C::Rec);

    out.clear();
    map.releaseAll(5, out); // focus lost: every held key comes up
    REQUIRE_FALSE(out.empty());
    for (const auto& e : out)
        REQUIRE(e.kind == Kind::Release);

    out.clear();
    map.setTextMode(true);
    REQUIRE_FALSE(map.key('a', 0, true, false, 0, out));
    REQUIRE(map.key(kKeyEscape, 0, true, false, 0, out));
    REQUIRE(out.back().control == C::Back); // Esc cancels the text popup
}

namespace
{
struct SwapPlay final : KeyResolver
{
    bool offer(int, unsigned) override { return false; }
    deck::hal::Control resolve(int code, unsigned, deck::hal::Control fallback) override
    {
        return code == ' ' ? deck::sp16::Control::Stop : fallback;
    }
};
} // namespace

TEST_CASE("key map: a resolver remaps keys")
{
    KeyMap map;
    SwapPlay remap;
    map.setResolver(&remap);
    std::vector<deck::hal::ControlEvent> out;
    map.key(' ', 0, true, false, 0, out);
    REQUIRE(out.back().control == deck::sp16::Control::Stop);
}

TEST_CASE("strip wheel: touch, move, lift")
{
    StripWheel s;
    const auto a = s.wheel(1, 1);
    REQUIRE(a.kind == Kind::Touch);
    REQUIRE(a.value == 64 + StripWheel::kStep);
    const auto b = s.wheel(-20, 2);
    REQUIRE(b.kind == Kind::Value);
    REQUIRE(b.value == 0);
    const auto c = s.lift(3);
    REQUIRE(c.has_value());
    REQUIRE(c->kind == Kind::Release);
    REQUIRE_FALSE(s.lift(4).has_value());
}
