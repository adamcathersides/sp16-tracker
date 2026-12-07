// Fork, tracker-first: model::TrackerSong → SongImage (TrackerPlayer.h). Message thread (allocates).
#include "engine/seq/TrackerPlayer.h"

#include "model/Project.h"
#include "model/TrackerSong.h"

#include <algorithm>
#include <array>

namespace engine::seq
{
std::unique_ptr<SongImage> buildSong(const model::TrackerSong& song)
{
    auto img = std::make_unique<SongImage>(); // rt-ok: message thread
    img->lpb = std::clamp(song.lpb, 1, 32);
    std::int32_t row = 0;
    for (const int index : song.order)
    {
        img->orderStart.push_back(row); // rt-ok: message thread (buildSong)
        if (index < 0 || index >= static_cast<int>(song.patterns.size()))
            continue; // a missing pattern: no rows
        const auto& p = song.patterns[static_cast<std::size_t>(index)];
        const int rows = std::clamp(p.rows, 1, model::trk::kMaxRows);
        for (const auto& c : p.cells)
        {
            if (c.row >= rows || c.note == model::trk::kNoteNone)
                continue; // only notes, OFF and CUT play (volume / FX alone: B3)
            SongEvent e;
            e.row = row + c.row;
            e.track = static_cast<std::uint8_t>(c.track & (core::kTracks - 1));
            e.note = c.note;
            e.instrument = c.instrument;
            e.velocity = static_cast<std::uint8_t>(c.volume < 0 ? 127 : std::clamp(c.volume * 127 / 128, 1, 127));
            e.delay = c.delay;
            img->events.push_back(e); // rt-ok: message thread (buildSong)
        }
        row += rows;
    }
    img->totalRows = row;
    std::stable_sort(img->events.begin(), img->events.end(),
                     [](const SongEvent& a, const SongEvent& b) { return a.row < b.row || (a.row == b.row && a.track < b.track); });
    // Classic tracker (Developer, 2026-12-07): a note with no instrument plays the last instrument of its track. Before the
    // track's first instrument, the one it ends the song with (the song loops); a track that never names one plays
    // its own sound.
    std::array<std::int16_t, core::kTracks> last {};
    last.fill(-1);
    for (const auto& e : img->events)
        if (e.note >= 0 && e.instrument >= 0)
            last[e.track] = e.instrument;
    for (auto& e : img->events)
    {
        if (e.note < 0)
            continue; // OFF / CUT
        if (e.instrument >= 0)
            last[e.track] = e.instrument;
        else
            e.instrument = last[e.track];
    }
    img->finish();
    return img;
}

voice::PoolSettings poolSettings(const model::TrackerInstrument& i) noexcept
{
    voice::PoolSettings s;
    s.region.start = std::max<std::int64_t>(0, i.start);
    s.region.loopStart = std::max<std::int64_t>(0, i.loopStart);
    s.region.length = i.length > 0 ? i.length : model::playback::kWholeSample;
    s.region.loop = i.loop;
    s.region.reverse = i.reverse;
    s.pitchCents = static_cast<float>(std::clamp(i.transpose, -48, 48) * 100 + std::clamp(i.fine, -100, 100));
    s.volume = std::clamp(i.volume, 0, 127);
    s.envelope = i.envelope;
    s.attack = std::clamp(i.attack, 0, 127);
    s.hold = std::clamp(i.hold, 0, 128);
    s.release = std::clamp(i.release, 0, 128);
    s.slices = i.slices >= 2 ? std::min(i.slices, 64) : 0;
    s.outputTrack = std::clamp(i.outputTrack, 0, core::kTracks - 1);
    return s;
}
} // namespace engine::seq
