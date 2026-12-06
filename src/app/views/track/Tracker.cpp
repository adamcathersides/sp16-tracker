// TRACKER (fork: freesp16-tracker DESIGN.md §5; gui/screens/tracker/Commands.md): view "tracker" (every track's cells
// of the current pattern as tracker rows, the playing row) and the commands trk.note, trk.velocity, trk.clear over
// domain/TrackerEdits.
#include "app/views/track/TrackShared.h"

#include "app/EngineHost.h"
#include "domain/TrackerEdits.h"
#include "engine/notes/NoteRouter.h"
#include "gui/screens/tracker/TrackerView.h"
#include "model/Project.h"

#include <algorithm>
#include <memory>

namespace app::track
{
namespace
{
using gui::screens::TrackerCellKind;
using gui::screens::TrackerTrackKind;

TrackerCellKind kindOf(model::Trig t) noexcept
{
    switch (t)
    {
    case model::Trig::Full:
        return TrackerCellKind::Full;
    case model::Trig::Half:
        return TrackerCellKind::Half;
    case model::Trig::Param:
        return TrackerCellKind::Param;
    case model::Trig::Off:
        break;
    }
    return TrackerCellKind::Empty;
}

TrackerTrackKind kindOf(model::TrackType t) noexcept
{
    switch (t)
    {
    case model::TrackType::Thru:
        return TrackerTrackKind::Thru;
    case model::TrackType::Midi:
        return TrackerTrackKind::Midi;
    case model::TrackType::As1:
        return TrackerTrackKind::As1;
    case model::TrackType::Plugin:
        return TrackerTrackKind::Plugin;
    case model::TrackType::Sample:
        break;
    }
    return TrackerTrackKind::Sample;
}

constexpr std::uint8_t kAuditionPort = 0xEE; // the tracker's own "port" for its audition notes

struct TrackerPart
{
    explicit TrackerPart(Shared& s) : sh(s) {}
    Shared& sh;
    gui::screens::TrackerView view;
    domain::TrackerClip clip; // the BLOCK clipboard (this session; shared by every pattern and scene)

    // trk.copy / trk.cut / trk.clearBlock: a = first | last track << 8, b = first | last row << 8.
    static domain::TrackerBlock blockOf(const gui::UiCommand& c) noexcept
    {
        return domain::trackerBlock(c.a & 0xFF, c.b & 0xFF, (c.a >> 8) & 0xFF, (c.b >> 8) & 0xFF);
    }
    const model::Pattern& pattern() const
    {
        return sh.project().scenes[static_cast<std::size_t>(sh.scene())].patterns[static_cast<std::size_t>(sh.pattern())];
    }

    domain::TrackPattern at(int track) const noexcept
    {
        return {sh.scene(), sh.pattern(), track & (core::kTracks - 1)};
    }

    const gui::screens::TrackerView* fill()
    {
        const auto& p = sh.project();
        const auto& scene = p.scenes[static_cast<std::size_t>(sh.scene())];
        const auto& pat = scene.patterns[static_cast<std::size_t>(sh.pattern())];
        view.patternLength = std::clamp(pat.length, 1, core::kStepsPerPattern);
        for (int t = 0; t < core::kTracks; ++t)
        {
            const auto where = at(t);
            auto& tv = view.tracks[static_cast<std::size_t>(t)];
            tv.kind = kindOf(scene.tracks[static_cast<std::size_t>(t)].type);
            tv.muted = pat.trackMutes[static_cast<std::size_t>(t)];
            tv.length = static_cast<std::uint8_t>(pat.trackLength[static_cast<std::size_t>(t)]);
            tv.noteMin = static_cast<std::int16_t>(domain::trackerNoteMin(p, where));
            tv.noteMax = static_cast<std::int16_t>(domain::trackerNoteMax(p, where));
            const auto& cells = pat.cells[static_cast<std::size_t>(t)];
            auto& out = view.cells[static_cast<std::size_t>(t)];
            for (int s = 0; s < core::kStepsPerPattern; ++s)
            {
                const auto& c = cells[static_cast<std::size_t>(s)];
                auto& v = out[static_cast<std::size_t>(s)];
                v = {};
                v.kind = kindOf(c.trig);
                v.velocity = c.empty() ? 0 : c.velocity;
                v.note = static_cast<std::int16_t>(domain::trackerNoteAt(p, where, s));
            }
        }
        // The locks besides the note lock: counted per cell, the first shown in the FX column.
        for (const auto& l : pat.locks) // sorted by (step, track, slot)
        {
            const auto t = static_cast<std::size_t>(l.track & (core::kTracks - 1));
            const bool midi = view.tracks[t].kind == TrackerTrackKind::Midi || view.tracks[t].kind == TrackerTrackKind::As1
                           || view.tracks[t].kind == TrackerTrackKind::Plugin;
            const auto noteSlot = midi ? model::LockSlot::MidiNote : model::LockSlot::Pitch;
            if (l.slot == noteSlot)
                continue;
            auto& v = view.cells[t][static_cast<std::size_t>(l.step & (core::kStepsPerPattern - 1))];
            if (v.locks++ == 0)
            {
                v.fxSlot = static_cast<std::uint8_t>(l.slot);
                v.fxValue = static_cast<float>(l.value);
            }
        }
        view.playStep = sh.playStep(view.patternLength, &view.playFraction);
        view.clipTracks = clip.tracks;
        view.clipRows = clip.rows;
        return &view;
    }
};
} // namespace

void registerTracker(UiRouter& r, Shared& sh)
{
    auto part = std::make_shared<TrackerPart>(sh);
    r.addView("tracker", [part] { return static_cast<const void*>(part->fill()); });
    // trk.note: a = track 0–15, b = row 0–63, c = MIDI note | velocity << 8 (velocity 0 = keep / a new step's 127).
    r.addCommand("trk.note", [part](const gui::UiCommand& c) {
        return domain::trackerSetNote(part->sh.bus(), part->at(c.a), c.b, c.c & 0xFF, (c.c >> 8) & 0x7F);
    });
    // trk.noteAt (live recording): as trk.note, c's bits 16–23 = micro timing + 64 (1/24 step, −23…+23).
    r.addCommand("trk.noteAt", [part](const gui::UiCommand& c) {
        return domain::trackerSetNote(part->sh.bus(), part->at(c.a), c.b, c.c & 0xFF, (c.c >> 8) & 0x7F,
                                      ((c.c >> 16) & 0xFF) - 64);
    });
    // trk.insertRow / trk.deleteRow: a = track, b = row (Renoise's Insert / Backspace on one track).
    r.addCommand("trk.insertRow", [part](const gui::UiCommand& c) {
        return domain::trackerShiftRows(part->sh.bus(), part->at(c.a), c.b, true);
    });
    r.addCommand("trk.deleteRow", [part](const gui::UiCommand& c) {
        return domain::trackerShiftRows(part->sh.bus(), part->at(c.a), c.b, false);
    });
    // trk.velocity: a = track, b = row, c = velocity 1–127.
    r.addCommand("trk.velocity", [part](const gui::UiCommand& c) {
        return domain::trackerSetVelocity(part->sh.bus(), part->at(c.a), c.b, c.c);
    });
    // trk.audition: a = track, b = MIDI note, c = velocity 1–127 (0 = release): the note heard as a MIDI keyboard
    // would play it on that track (key 60 = no transpose), so a pad entering a note also sounds it.
    r.addCommand("trk.audition", [part](const gui::UiCommand& c) {
        if (part->sh.ctx.engine == nullptr)
            return false;
        engine::notes::LiveNote n;
        n.pad = -1; // not a pad: the router takes the track as given
        n.track = static_cast<std::uint8_t>(c.a & (core::kTracks - 1));
        n.key = static_cast<std::uint8_t>(std::clamp(c.b, 0, 127));
        n.velocity = static_cast<std::uint8_t>(std::clamp(c.c, 0, 127));
        n.channel = n.track;
        n.port = kAuditionPort; // apart from the MIDI ports' held notes
        return part->sh.ctx.engine->bridge().postNote(n);
    });
    r.addCommand("trk.copy", [part](const gui::UiCommand& c) {
        part->clip = domain::trackerCopy(part->pattern(), TrackerPart::blockOf(c));
        return ! part->clip.empty();
    });
    r.addCommand("trk.cut", [part](const gui::UiCommand& c) {
        const auto b = TrackerPart::blockOf(c);
        part->clip = domain::trackerCopy(part->pattern(), b);
        domain::trackerClearBlock(part->sh.bus(), part->at(b.track0), b);
        return ! part->clip.empty();
    });
    r.addCommand("trk.clearBlock", [part](const gui::UiCommand& c) {
        const auto b = TrackerPart::blockOf(c);
        return domain::trackerClearBlock(part->sh.bus(), part->at(b.track0), b) > 0;
    });
    // trk.paste: a = track, b = row: the clipboard's top-left there.
    r.addCommand("trk.paste", [part](const gui::UiCommand& c) {
        return domain::trackerPaste(part->sh.bus(), part->at(c.a), c.b, part->clip);
    });
    // trk.clear: a = track, b = row: the row's trigger and locks.
    r.addCommand("trk.clear", [part](const gui::UiCommand& c) {
        return domain::trackerClearStep(part->sh.bus(), part->at(c.a), c.b);
    });
}
} // namespace app::track
