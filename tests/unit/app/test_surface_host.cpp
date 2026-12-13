// The physical UI in the application: GuiHost::control → app::SurfaceHost → surface::InputRouter, with the real GUI
// shell and its screens. The chords open the real screens (with their breadcrumb parent), the capture masks hand the
// screens their keys, and the status row follows REC and the MUTE key.
#include "app/GuiHost.h"
#include "app/SettingsValues.h"
#include "app/SurfaceHost.h"

#include "deck/boards/sp16/Controls.h"
#include "edit/CommandBus.h"
#include "gui/core/Shell.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

using hal::Control;
using Kind = hal::ControlEvent::Kind;

namespace
{
// Fork, tracker-first (P4): the groovebox surface lives on JAM — its pads play through the surface (the TRACKER takes
// pads, STEP keys and REC itself).
app::AppContext withSettings(app::SettingsValues& settings)
{
    app::AppContext c;
    c.settings = &settings;
    return c;
}

struct Rig
{
    edit::CommandBus bus;
    app::SettingsValues settings;
    app::GuiHost gui {bus, nullptr, "", {}, withSettings(settings)};
    double now = 1000.0;
    Rig() { gui.shell().open("track.jam"); }
    void ev(Kind k, Control c, int v = 100)
    {
        hal::ControlEvent e;
        e.kind = k;
        e.control = c;
        e.value = static_cast<std::int16_t>(v);
        e.source = hal::kSourceKeyboard;
        gui.control(e, now);
        now += 10;
    }
    void tap(Control c)
    {
        ev(Kind::Press, c);
        ev(Kind::Release, c, 0);
    }
    void shiftTap(Control c)
    {
        ev(Kind::Press, sp16::Control::Shift);
        tap(c);
        ev(Kind::Release, sp16::Control::Shift, 0);
    }
    std::string_view screen() { return gui.shell().current().id; }
    bool frame() { return gui.surface().frame(now, nullptr); }
};
} // namespace

TEST_CASE("surface in the app: pads select and mute, the MUTE key reaches the status row, REC on LIVE does nothing")
{
    Rig r;
    r.tap(sp16::Control::Pad4);
    CHECK(r.gui.shell().state().selectedTrack == 4);
    r.tap(sp16::Control::PadModeMute);
    r.tap(sp16::Control::Pad2);
    CHECK(r.bus.project().scenes[0].tracks[1].mute);
    CHECK(r.frame()); // input since the last frame: GuiHost draws
    CHECK_FALSE(r.frame());
    CHECK(r.gui.shell().state().padMuteView == gui::UiState::PadMuteView::Mute);
    r.tap(sp16::Control::Rec); // on LIVE (the rig's page) REC does nothing (0.8.0: it armed the old step recorder)
    r.frame();
    CHECK_FALSE(r.gui.shell().state().recArmed);
}

TEST_CASE("surface in the app: UTILITY's MUTE LED BRIGHTNESS lights a muted pad at its level")
{
    Rig r;
    r.tap(sp16::Control::PadModeMute);
    r.tap(sp16::Control::Pad2); // mute track 2
    r.frame();
    const auto pad2 = [&r] {
        surface::LampFrame f;
        r.gui.surface().router().lamps(f, {}, r.now);
        return f[sp16::Control::Pad2];
    };
    CHECK(r.gui.surface().router().options().mutedPadLevel == 0); // OFF by default: the muted pad is dark
    CHECK(pad2().mode == surface::LampMode::Off);
    auto& values = r.gui.shell().values();
    REQUIRE(values.spec("lamps.mutedBrightness") != nullptr);
    values.set("lamps.mutedBrightness", 0, 3); // MEDIUM
    r.now += 1000;                             // the settings are read every 250 ms
    r.frame();
    CHECK(r.gui.surface().router().options().mutedPadLevel == surface::mutedPadLevel(3));
    CHECK(pad2().mode == surface::LampMode::Level);
    CHECK(pad2().level == surface::mutedPadLevel(3));
    values.set("lamps.mutedBrightness", 0, 0);
    r.now += 1000;
    r.frame();
    CHECK(pad2().mode == surface::LampMode::Off);
}

TEST_CASE("surface in the app: the mute latch's MUTE + TRACK gesture shows MUTE LATCH in the status row")
{
    Rig r;
    using View = gui::UiState::PadMuteView;
    r.ev(Kind::Press, sp16::Control::PadModeMute);
    r.ev(Kind::Press, sp16::Control::PadModeTrack);
    r.frame();
    CHECK(r.gui.shell().state().padMuteView == View::Latch);
    r.tap(sp16::Control::Pad6);
    r.ev(Kind::Release, sp16::Control::PadModeTrack, 0);
    r.ev(Kind::Release, sp16::Control::PadModeMute, 0);
    r.frame();
    CHECK(r.bus.project().scenes[0].tracks[5].mute); // no engine: at once
    CHECK(r.gui.shell().state().padMuteView == View::None);
}
