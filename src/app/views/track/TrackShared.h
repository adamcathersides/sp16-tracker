// What the Track area's parts share (app/views/TrackArea.cpp registers them): the app context, the UI's selection as
// 0-based indices, and the small session state the screens' commands set that the model does not keep (the shown
// bar, the step entry's trigger type). One per GUI; message thread only.
#pragma once

#include "app/UiRouter.h"
#include "gui/core/UiState.h"
#include "model/Enums.h"

#include "core/Limits.h"

#include <string>

namespace dsp
{
struct SampleBuffer;
}
namespace edit
{
class CommandBus;
}

namespace model
{
struct Project;
}

namespace app::track
{
class FxKeys;

struct Shared
{
    explicit Shared(AppContext& c) noexcept : ctx(c) {}
    AppContext& ctx;

    // The selection (0-based); without a shell: scene / pattern of the project, track 0.
    int scene() const noexcept;
    int pattern() const noexcept;
    int track() const noexcept;
    edit::CommandBus& bus() const noexcept { return *ctx.bus; }
    const model::Project& project() const noexcept;
    // The transport's step in the current pattern (1–length) while it plays the current scene / pattern, else 0;
    // `fraction` = the position inside that step.
    int playStep(int length, float* fraction = nullptr) const noexcept;
    // TRACK LENGTH: the step 1–ownSteps a free-running track plays (the run step mod its length), 0 = not playing.
    int trackPlayStep(int patternLength, int ownSteps, float* fraction = nullptr) const noexcept;
    // P1 one pool: the pool instrument the sound pages (PLAYBACK, AMP ENVELOPE, SET SLICE) show and edit — in tracker
    // mode the selected slot (tracker.currentInstrument, −1 = none), else kTrackSound (step mode: the track's own).
    static constexpr int kTrackSound = -2;
    int soundInstrument() const noexcept;
    // The buffer the sound pages show for track `track` (0-based): the sound instrument's sample (any track), else
    // the track's in the current scene (null: no library, nothing loaded yet, an empty slot).
    const dsp::SampleBuffer* buffer(int track) const noexcept;
    // The pool id of that sample ("" = none).
    const std::string& soundSample(int track) const noexcept;
    // DESIGN-v2 §2b: the pool instrument whose own FX1 / FX2 the FX pages edit (UiState::fxInstrument, tracker mode),
    // −1 = the selected track's; and the scene value domain/FxEdits takes for FX slot `slot` (FX1 / FX2 of that
    // instrument: domain::instrumentFxScene; else the current scene).
    int fxInstrument() const noexcept;
    int fxScene(int slot) const noexcept;
    // A toast on the shell (none in tests without one).
    void toast(std::string_view text) const;
    // The screen saver has blanked the screen (nothing drawn is seen: a plug-in's canvas need not render).
    bool screenBlank() const noexcept;

    // The effects' key layer (set by registerEffects): MOTION and LFO name FX knobs with it.
    const FxKeys* fx = nullptr;
};

// Area parts (one file each under app/views/track/).
void registerSequence(UiRouter&, Shared&);
void registerTracker(UiRouter&, Shared&); // fork: the TRACKER screen (Tracker.cpp)
void registerEffects(UiRouter&, Shared&);
void registerPlugins(UiRouter&, Shared&);
void registerPluginPage(UiRouter&, Shared&); // the PLUGIN page and a PLUGIN track's encoders (PluginPage.cpp)
void registerBrowse(UiRouter&, Shared&);
void registerMotion(UiRouter&, Shared&);
void registerSlices(UiRouter&, Shared&);
void registerLfo(UiRouter&, Shared&);
void registerTrackMisc(UiRouter&, Shared&); // samples, midi.outChannels
void registerSampling(UiRouter&, Shared&);
} // namespace app::track
