// The DJS-1000's DJ section in the application (Jérémi Panneton's DJS-1000 port, freesp16 PR #32): the keys and
// faders the SP-16 does not have, mapped to what the app already does, so the unit plays live without the screen.
//
//   TEMPO, TEMPO RANGE, TEMPO RESET   the running tempo around the project's (DeckTempo; the project BPM stays)
//   SYNC                              follow an external tempo for this session: the last SYNC SOURCE, else MIDI CLOCK;
//                                     pressed again, INTERNAL (UTILITY's SYNC SOURCE ends the session's choice)
//   MASTER                            MIDI OUT CLOCK on / off
//   FX                                the MASTER FX page (the bus's)
//   FX ON                             MASTER FX bypass on / off (no effect yet: the MASTER FX page)
//   FX LEVEL                          the MASTER effect's MIX, where its last knob is one
//   LIVE SAMPLING                     LIVE SAMPLING
//   HOT SLICE                         nothing yet
// The PHONES level knob is the platform's (deck: it scales PHONES in the audio thread). The DJS-1000's UnitSection
// (Djs1000Unit): SurfaceHost asks it first for every control event. UI thread only.
#pragma once

#include "app/units/Unit.h"
#include "app/units/djs1000/DeckTempo.h"
#include "deck/hal/Input.h"

namespace app
{
class DjsSection final : public UnitSection
{
public:
    DjsSection(gui::Shell& shell, surface::ShellPort& port, EngineHost* engine, SettingsValues* settings);

    bool control(const hal::ControlEvent& e) override;
    void frame(const engine::UiFeed& feed, bool nudging) override;
    void lamps(surface::LampFrame& f) const override;

    const DeckTempo& tempo() const noexcept { return tempo_; }

private:
    bool following() const;
    void toggleSync();
    void fxControl(const hal::ControlEvent& e);

    gui::Shell& shell_;
    surface::ShellPort& port_;
    EngineHost* engine_;
    SettingsValues* settings_;
    DeckTempo tempo_;
    int lastSyncSource_ = 1; // MIDI CLOCK
};
} // namespace app
