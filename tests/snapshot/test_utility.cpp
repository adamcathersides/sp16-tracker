// UTILITY and its list pages against v1's frames (tests/snapshot/v1/utility*.dl): the SettingsList body with v1's
// rows, the UTILITY settings' defaults (gui/screens/utility/SettingsColumns.h) and the device data v1's capture had
// (no providers: no audio device, no MIDI port, no library location — the UtilityView below is empty).
#include "snapshot/Fixture.h"

#include "gui/screens/utility/SettingsList.h"
#include "gui/screens/utility/UtilityView.h"

#include <catch_amalgamated.hpp>

namespace
{
void checkPage(std::string_view id, std::string_view golden)
{
    static const gui::screens::utility::UtilityView view {}; // v1's capture: every provider empty
    gui::screens::utility::forgetUtilityFocus();
    snapshot::ShellFixture fx;
    fx.views[std::string(gui::screens::utility::kUtilityView)] = &view;
    REQUIRE(fx.shell->open(id));
    fx.settle();
    REQUIRE(fx.shell->current().id == id);
    const auto d = fx.against(golden);
    INFO(golden << ": differing " << d.differing << " in [" << d.x0 << "," << d.y0 << " – " << d.x1 << "," << d.y1
                << "]");
    CHECK(d.same());
}
} // namespace

TEST_CASE("snapshot.utility: UTILITY is v1's frame pixel for pixel", "[snapshot]")
{
    checkPage("utility", "utility");
}
TEST_CASE("snapshot.utility: AUDIO DEVICE is v1's frame pixel for pixel", "[snapshot]")
{
    checkPage("utility.audioDevice", "utility_audioDevice");
}
TEST_CASE("snapshot.utility: CHANNEL MAPPING (MIDI IN) is v1's frame pixel for pixel", "[snapshot]")
{
    checkPage("utility.channelMapIn", "utility_channelMapIn");
}
TEST_CASE("snapshot.utility: CHANNEL MAPPING (MIDI OUT) is v1's frame pixel for pixel", "[snapshot]")
{
    checkPage("utility.channelMapOut", "utility_channelMapOut");
}
TEST_CASE("snapshot.utility: MIDI PORTS is v1's frame pixel for pixel", "[snapshot]")
{
    checkPage("utility.midiPorts", "utility_midiPorts");
}
TEST_CASE("snapshot.utility: OUTPUT CHANNEL MAP is v1's frame pixel for pixel", "[snapshot]")
{
    checkPage("utility.outputMap", "utility_outputMap");
}
TEST_CASE("snapshot.utility: LIBRARY LOCATIONS is v1's frame pixel for pixel", "[snapshot]")
{
    checkPage("utility.library", "utility_library");
}

// ---- behaviour (v1 tests/ui/UtilityTest.cpp's core cases): focus, sub-pages, editing through the ParamSource ----
namespace
{
using Kind = hal::ControlEvent::Kind;
void send(snapshot::ShellFixture& fx, Kind kind, hal::Control c, int value = 0)
{
    hal::ControlEvent e;
    e.kind = kind;
    e.control = c;
    e.value = static_cast<std::int16_t>(value);
    fx.shell->dispatch(e, fx.now);
    fx.settle();
}
void turn(snapshot::ShellFixture& fx, int detents)
{
    send(fx, Kind::Turn, hal::Control::Selector, detents);
}
void push(snapshot::ShellFixture& fx)
{
    send(fx, Kind::Press, hal::Control::SelectorPush);
    send(fx, Kind::Release, hal::Control::SelectorPush);
}
void back(snapshot::ShellFixture& fx)
{
    send(fx, Kind::Press, hal::Control::Back);
    send(fx, Kind::Release, hal::Control::Back);
}
} // namespace

TEST_CASE("snapshot.utility: push on a › row opens its page, BACK returns to the row", "[snapshot]")
{
    gui::screens::utility::forgetUtilityFocus();
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("utility"));
    fx.settle();
    turn(fx, 1); // USER1 → USER2
    push(fx);
    CHECK(fx.shell->current().id == "utility.touchStrip.user2");
    back(fx);
    REQUIRE(fx.shell->current().id == "utility");
    push(fx); // the remembered row (UID-879)
    CHECK(fx.shell->current().id == "utility.touchStrip.user2");
}

TEST_CASE("snapshot.utility: a preference edits live, BACK restores it and stays on the page", "[snapshot]")
{
    gui::screens::utility::forgetUtilityFocus();
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("utility.outputMap"));
    fx.settle();
    CHECK(fx.values.get("audio.out.main", 0) == 1); // 1/2
    push(fx);                                       // MAIN: edit
    turn(fx, 2);
    CHECK(fx.values.get("audio.out.main", 0) == 3); // 5/6, live
    back(fx);
    CHECK(fx.shell->current().id == "utility.outputMap");
    CHECK(fx.values.get("audio.out.main", 0) == 1);
    push(fx);
    turn(fx, 1);
    push(fx); // commit
    CHECK(fx.values.get("audio.out.main", 0) == 2);
}

TEST_CASE("snapshot.utility: project values are written on commit only", "[snapshot]")
{
    gui::screens::utility::forgetUtilityFocus();
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("utility.channelMapIn"));
    fx.settle();
    turn(fx, 2); // TRACK 3
    CHECK(fx.values.get("midi.in.channel", 2) == 3);
    push(fx);
    turn(fx, -3); // OFF, shown only
    CHECK(fx.values.get("midi.in.channel", 2) == 3);
    push(fx);
    CHECK(fx.values.get("midi.in.channel", 2) == 0);
}

TEST_CASE("snapshot.utility: PITCH RANGE steps the ribbon's symmetric range", "[snapshot]")
{
    gui::screens::utility::forgetUtilityFocus();
    snapshot::ShellFixture fx;
    REQUIRE(fx.shell->open("utility"));
    fx.settle();
    turn(fx, 2); // TOUCH STRIP SETTING (PITCH RANGE): its list popup opens on ±2
    push(fx);
    CHECK(fx.shell->popupDepth() == 1);
    turn(fx, 2); // ±2 → ±4
    push(fx);
    fx.settle();
    CHECK(fx.values.get("ribbon.pitchTop", 0) == 400);
    CHECK(fx.values.get("ribbon.pitchBottom", 0) == -400);
}
