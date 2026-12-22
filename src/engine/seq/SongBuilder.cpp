// Fork, tracker-first: model::TrackerSong → SongImage (TrackerPlayer.h). Message thread (allocates).
#include "engine/seq/TrackerPlayer.h"

#include "engine/fx/FxModel.h"
#include "engine/scene/SceneImage.h"

#include "model/Project.h"
#include "params/Params.h"
#include "model/TrackerSong.h"

#include <algorithm>
#include <array>

namespace engine::seq
{
std::unique_ptr<SongImage> buildSong(const model::TrackerSong& song)
{
    auto img = std::make_unique<SongImage>(); // rt-ok: message thread
    img->lpb = std::clamp(song.lpb, 1, 32); // (TrackerPlayer's SEND EARLY ring is sized for LPB ≤ 32)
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
            if (c.row >= rows)
                continue;
            SongEvent e;
            for (const auto& f : {c.fx1, c.fx2})
                if (f.command == 'S') // Sxx: play from slice xx (tracker sample offset)
                    e.slice = f.param;
                else if (f.command == 'Z') // Zxx (0.3.0): Z00 = a plain hit, Z01–Z16 = that phrase of the instrument
                    e.phrase = f.param == 0 ? SongEvent::kPhraseNone
                                            : static_cast<std::int8_t>(std::min<int>(f.param, 16) - 1);
                else if (f.command == 'W') // Wxx: the track's SEND AMOUNT, 00–FF over 0–127, held
                    e.send = static_cast<std::int16_t>((f.param * 127 + 127) / 255);
            if (c.level >= 0) // VOL: the track's instrument level, held
                e.level = static_cast<std::int16_t>(std::clamp<int>(c.level, 0, 128));
            if (c.note == model::trk::kNoteNone && e.level < 0 && e.send < 0)
                continue; // nothing that plays (an INS / VEL / delay alone)
            e.row = row + c.row;
            e.track = static_cast<std::uint8_t>(c.track & (core::kTracks - 1));
            e.note = c.note;
            e.instrument = c.note == model::trk::kNoteNone ? std::int16_t {-1} : c.instrument;
            e.velocity = static_cast<std::uint8_t>(c.velocity < 0 ? 127 : std::clamp(c.velocity * 127 / 128, 1, 127));
            e.delay = c.delay;
            img->events.push_back(e); // rt-ok: message thread (buildSong)
        }
        row += rows;
    }
    img->totalRows = row;
    // ARRANGER LOOP: positions loopStart–loopEnd as song rows [start, end).
    const int positions = static_cast<int>(img->orderStart.size());
    if (song.loopStart >= 0 && song.loopStart <= song.loopEnd && song.loopEnd < positions)
    {
        img->loopStart = img->orderStart[static_cast<std::size_t>(song.loopStart)];
        img->loopEnd = song.loopEnd + 1 < positions ? img->orderStart[static_cast<std::size_t>(song.loopEnd + 1)] : row;
    }
    std::stable_sort(img->events.begin(), img->events.end(),
                     [](const SongEvent& a, const SongEvent& b) { return a.row < b.row || (a.row == b.row && a.track < b.track); });
    // Classic tracker (Developer, 2026-12-07): a note with no instrument plays the last instrument of its track. Before the
    // track's first instrument, the one it ends the song with (the song loops); a track that never names one plays
    // instrument 01 (P1 one pool: tracks have no sound of their own).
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
            e.instrument = last[e.track] >= 0 ? last[e.track] : std::int16_t {0};
    }
    // SEND EARLY (fork 0.10.0): the instrument each event's track holds before it (−1 after an OFF / CUT); before the
    // track's first event, what it holds at the song's end (the song loops).
    std::array<std::int16_t, core::kTracks> holds {};
    holds.fill(-1);
    for (int pass = 0; pass < 2; ++pass)
        for (auto& e : img->events)
        {
            if (e.note == model::trk::kNoteNone)
                continue; // controls only
            if (pass == 1)
                e.held = holds[e.track];
            holds[e.track] = e.note >= 0 ? e.instrument : std::int16_t {-1};
        }
    img->finish();
    return img;
}

voice::PoolSettings poolSettings(const model::TrackerInstrument& i, const voice::SliceMap* slices,
                                 std::span<const ::fx::EffectDescriptor* const> insertTypes) noexcept
{
    voice::PoolSettings s;
    s.playback = scene::playbackParamsOf(i.playback);
    s.env = scene::ampEnvParamsOf(i.ampEnv);
    if (slices != nullptr)
        s.slices = *slices;
    s.sliceNotes = i.sliceNotes;
    s.outputTrack = std::clamp(i.outputTrack, 0, core::kTracks - 1);
    const params::ParamSpec* dest = i.lfo.destination.empty() ? nullptr : params::find(i.lfo.destination);
    s.lfo = mod::LfoParams::fromModel(i.lfo, dest != nullptr ? dest->id : mod::kNoDest);
    if (i.midi.enabled)
    {
        const auto& m = i.midi;
        auto& o = s.midi;
        o.on = true;
        o.portMask = m.port == model::MidiPortSel::Din    ? 1
                     : m.port == model::MidiPortSel::Usb  ? 2
                     : m.port == model::MidiPortSel::Both ? 3
                                                          : 0; // Host: hostMask, resolved by the app (SampleHost)
        o.channel = static_cast<std::uint8_t>(std::clamp(m.channel, 1, 16) - 1);
        o.program = static_cast<std::int16_t>(std::clamp(m.program, -1, 127));
        o.bankMsb = static_cast<std::int16_t>(std::clamp(m.bankMsb, -1, 127));
        o.bankLsb = static_cast<std::int16_t>(std::clamp(m.bankLsb, -1, 127));
        o.transpose = static_cast<std::int8_t>(std::clamp(m.transpose, -48, 48));
        o.mono = m.voices == model::MidiVoices::Mono;
        o.audioIn = static_cast<std::uint8_t>(m.audioIn);
        o.sendEarlyTenthsMs = static_cast<std::uint16_t>(std::clamp(m.sendEarlyTenthsMs, 0, 1000));
    }
    if (! insertTypes.empty())
        for (int u = 0; u < fxbank::kInsertUnits; ++u)
            s.fx[static_cast<std::size_t>(u)] =
                fxbank::settingsOf(i.insertFx[static_cast<std::size_t>(u)], ::fx::SlotKind::Insert, insertTypes);
    return s;
}
} // namespace engine::seq
