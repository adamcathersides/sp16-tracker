#include "app/views/track/TrackShared.h"

#include "app/EngineHost.h"
#include "app/PowerHost.h"
#include "app/SampleHost.h"
#include "app/SettingsValues.h"
#include "domain/ModelSlots.h"
#include "edit/CommandBus.h"
#include "gui/core/ScreenHost.h"
#include "model/Project.h"

#include <algorithm>
#include <cmath>

namespace app::track
{
const model::Project& Shared::project() const noexcept
{
    return ctx.bus->project();
}

bool Shared::screenBlank() const noexcept
{
    return ctx.power != nullptr && ctx.power->dimmed();
}

int Shared::soundInstrument() const noexcept
{
    // P4: the tracker is the only mode — the selected slot (01 without settings: tests).
    return ctx.settings == nullptr ? 0 : std::max(-1, static_cast<int>(ctx.settings->get("tracker.currentInstrument", 0)));
}

const dsp::SampleBuffer* Shared::buffer(int track) const noexcept
{
    if (ctx.samples == nullptr)
        return nullptr;
    if (const int i = soundInstrument(); i != kTrackSound)
        return i >= 0 && ! soundSample(track).empty()
                   ? ctx.samples->instruments().current(core::SceneIndex(i / core::kTracks), core::TrackIndex(i % core::kTracks))
                   : nullptr;
    return ctx.samples->tracks().current(core::SceneIndex(scene()), core::TrackIndex(track & (core::kTracks - 1)));
}

int Shared::fxInstrument() const noexcept
{
    const auto* st = ctx.state();
    return st != nullptr && soundInstrument() != kTrackSound ? st->fxInstrument : -1;
}

int Shared::fxScene(int slot) const noexcept
{
    const int i = fxInstrument();
    return i >= 0 && (slot & 3) < 2 ? domain::instrumentFxScene(i) : scene();
}

const std::string& Shared::soundSample(int track) const noexcept
{
    static const std::string none;
    const auto& p = project();
    if (const int i = soundInstrument(); i != kTrackSound)
        return i >= 0 && i < static_cast<int>(p.instruments.size()) ? p.instruments[static_cast<std::size_t>(i)].sample()
                                                                     : none;
    return p.scenes[static_cast<std::size_t>(scene())].tracks[static_cast<std::size_t>(track & (core::kTracks - 1))].playback.sample;
}

int Shared::scene() const noexcept
{
    if (const auto* st = ctx.state())
        return (st->scene - 1) & (core::kScenes - 1);
    return project().settings.currentScene & (core::kScenes - 1);
}

int Shared::pattern() const noexcept
{
    if (const auto* st = ctx.state())
        return (st->pattern - 1) & (core::kPatterns - 1);
    return project().settings.currentPattern & (core::kPatterns - 1);
}

int Shared::track() const noexcept
{
    if (const auto* st = ctx.state())
        return (st->selectedTrack - 1) & (core::kTracks - 1);
    return 0;
}

int Shared::playStep(int length, float* fraction) const noexcept
{
    if (fraction != nullptr)
        *fraction = 0;
    if (ctx.engine == nullptr || length <= 0)
        return 0;
    const auto feed = ctx.engine->feed();
    if (! feed.playing || feed.scene != scene() || feed.pattern != pattern())
        return 0;
    constexpr double kStepsPerQuarter = 4; // a step is a 16th note
    // The step being heard, from the pattern's pass start (a pass that began off the bar, a chain, a RESTART): the
    // grid the recorder records into.
    const double steps = (feed.heardPpq - feed.patternStartPpq) * kStepsPerQuarter;
    const double whole = std::floor(steps);
    if (fraction != nullptr)
        *fraction = static_cast<float>(steps - whole);
    const auto len = static_cast<long long>(length);
    return static_cast<int>(((static_cast<long long>(whole) % len) + len) % len) + 1;
}

int Shared::trackPlayStep(int patternLength, int ownSteps, float* fraction) const noexcept
{
    const int step = playStep(patternLength, fraction);
    if (step <= 0 || ownSteps <= 0)
        return step;
    const long long run = ctx.engine->feed().heardRunStep(patternLength), own = ownSteps;
    return static_cast<int>((run % own + own) % own) + 1;
}

void Shared::toast(std::string_view text) const
{
    if (ctx.host != nullptr)
        ctx.host->showToast(text);
}
} // namespace app::track
