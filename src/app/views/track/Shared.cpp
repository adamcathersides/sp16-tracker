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

void Shared::toast(std::string_view text) const
{
    if (ctx.host != nullptr)
        ctx.host->showToast(text);
}
} // namespace app::track
