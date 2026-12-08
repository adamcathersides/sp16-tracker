// The GUI's ParamSource over the document (plan §12.2): values by catalogue key read from the model, written through
// the CommandBus (so every knob turn is an undoable SetParam and reaches the engine through domain::EngineSync), step
// locks through SetStepLock on the current pattern. Keys outside the catalogue (machine settings, effect knobs) go to
// the fallback source when one is set (null: unknown here).
//
// P1 one pool (DESIGN-v2 §2a): with an instrument provider set, the sound parameters (playback.*, env.*: PLAYBACK,
// AMP ENVELOPE) of any track scope read and write the selected pool instrument (domain::instrumentParam) — tracks have
// no sound of their own. An empty slot reads the defaults and ignores writes.
//
// GUI scope (UiState::trackScope): scene in bits 4–7, track in bits 0–3; a Scene or Project parameter ignores the
// bits it does not use. Message thread only.
#pragma once

#include "gui/core/ScreenHost.h"

#include <functional>

namespace edit
{
class CommandBus;
}

namespace app
{
class ModelParamSource final : public gui::ParamSource
{
public:
    // `pattern` (0-based) = the pattern whose step locks the strip edits while a step is held: the UI's current one.
    explicit ModelParamSource(edit::CommandBus& bus, const int* pattern = nullptr) noexcept : bus_(bus), pattern_(pattern)
    {
    }
    void setFallback(gui::ParamSource* f) noexcept { fallback_ = f; }
    // The selected pool instrument (−1 = none; kTrackSound = the track's own, step mode); unset = always the track's.
    static constexpr int kTrackSound = -2;
    void setInstrument(std::function<int()> f) { instrument_ = std::move(f); }
    // DESIGN-v2 §2b: the instrument the INSTRUMENT MENU targets (UiState::fxInstrument; −1 = none): its LFO's lfo.*.
    void setMenuInstrument(std::function<int()> f) { menuInstrument_ = std::move(f); }

    const gui::ColumnSpec* spec(std::string_view key) const override;
    float get(std::string_view key, std::uint16_t scope) const override;
    void set(std::string_view key, std::uint16_t scope, float value) override;
    bool lockOf(std::string_view key, std::uint16_t scope, int step, float& value) const override;
    void setLock(std::string_view key, std::uint16_t scope, int step, float value) override;

private:
    int instrument() const { return instrument_ ? instrument_() : kTrackSound; }
    edit::CommandBus& bus_;
    const int* pattern_;
    gui::ParamSource* fallback_ = nullptr;
    std::function<int()> instrument_;
    std::function<int()> menuInstrument_;
    int menuInstrument() const { return menuInstrument_ ? menuInstrument_() : -1; }
};
} // namespace app
