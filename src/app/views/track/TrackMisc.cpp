// The Track area's small views (playback/SampleView.h, popups/MidiChannelsView.h): view "samples" — per track of the
// current scene the buffer it plays with the pool's overview pyramid (PLAYBACK, SET SLICE, the thumbnails), its
// length, rate and name — and SELECT CH: view "midi.outChannels" with the command midi.outChannel (a = track 0–15,
// b = channel 1–16) over the model's MIDI OUT channel mapping (one undo step).
#include "app/SampleHost.h"
#include "app/views/track/TrackShared.h"

#include "domain/ModelSlots.h"
#include "dsp/SampleBuffer.h"
#include "edit/CommandBus.h"
#include "edit/SetValue.h"
#include "gui/popups/MidiChannelsView.h"
#include "gui/screens/playback/SampleView.h"
#include "model/Project.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace app::track
{
namespace
{
struct MiscPart
{
    explicit MiscPart(Shared& s) : sh(s) {}
    Shared& sh;
    gui::screens::SampleViews samples;
    std::array<gui::WaveOverview, base::kTracks> overviews {};
    std::array<std::vector<gui::WaveOverview::Level>, base::kTracks> levels {};
    std::array<std::string, base::kTracks> names {};
    gui::popups::MidiChannelsView channels;

    const gui::screens::SampleViews* fillSamples()
    {
        const auto& scene = sh.project().scenes[static_cast<std::size_t>(sh.scene())];
        for (int t = 0; t < base::kTracks; ++t)
        {
            const auto i = static_cast<std::size_t>(t);
            auto& v = samples.tracks[i];
            v = {};
            const auto* b = sh.buffer(t);
            if (b == nullptr || b->frames <= 0 || sh.ctx.samples == nullptr)
                continue;
            const auto& o = sh.ctx.samples->pool().overview(b);
            auto& lv = levels[i];
            lv.clear();
            for (const auto& l : o.levels)
                lv.push_back({l.min.data(), l.max.data(), static_cast<std::int64_t>(std::min(l.min.size(), l.max.size())),
                              static_cast<double>(l.framesPerBin)});
            auto& w = overviews[i];
            w.levels = lv;
            w.frames = b->frames;
            w.ch = b->ch;
            w.channels = b->channels;
            v.overview = &w;
            v.frames = b->frames;
            v.sampleRate = b->sampleRate;
            names[i].clear();
            if (const auto* ref = sh.project().sample(scene.tracks[i].playback.sample))
                names[i] = ! ref->name.empty() ? ref->name : std::filesystem::path(ref->path).filename().string();
            v.name = names[i];
        }
        return &samples;
    }
};
} // namespace

void registerTrackMisc(UiRouter& r, Shared& sh)
{
    auto part = std::make_shared<MiscPart>(sh);
    r.addView("samples", [part] { return static_cast<const void*>(part->fillSamples()); });
    r.addView("midi.outChannels", [part] {
        part->channels.out = part->sh.project().midi.output.channels;
        return static_cast<const void*>(&part->channels);
    });
    r.addCommand("midi.outChannel", [part](const gui::UiCommand& c) {
        const int t = c.a & (base::kTracks - 1);
        if (c.b < 1 || c.b > base::kMidiChannels)
            return false;
        auto next = part->sh.project().midi.output;
        if (next.channels[static_cast<std::size_t>(t)] == c.b)
            return false;
        next.channels[static_cast<std::size_t>(t)] = c.b;
        part->sh.bus().execute(edit::makeSetValue("MIDI CHANNEL", domain::midiOutValue(), std::move(next),
                                                  edit::Coalesce::No));
        return true;
    });
}
} // namespace app::track
