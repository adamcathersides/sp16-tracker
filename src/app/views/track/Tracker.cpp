// TRACKER (fork: freesp16-tracker DESIGN.md §5; gui/screens/tracker/Commands.md): view "tracker" (every track's cells
// of the current pattern as tracker rows, the playing row) and the commands trk.note, trk.velocity, trk.clear over
// domain/TrackerEdits.
#include "app/views/track/TrackShared.h"

#include "app/EngineHost.h"
#include "app/SampleHost.h"
#include "app/SettingsValues.h"
#include "edit/CommandBus.h"
#include "engine/seq/TrackerPlayer.h"
#include "domain/TrackerEdits.h"
#include "engine/notes/NoteRouter.h"
#include "gui/screens/tracker/PhraseView.h"
#include "gui/screens/tracker/TrackerView.h"
#include "model/Project.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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

constexpr std::uint8_t kAuditionPort = 0xEE;

int instrumentArg(int b) noexcept // trk.note / trk.noteAt: b's bits 8–15
{
    const int v = (b >> 8) & 0xFF;
    return v == 0 ? domain::kNoInstrument : v - 2; // 1 → −1 (clear)
} // the tracker's own "port" for its audition notes

struct TrackerPart
{
    explicit TrackerPart(Shared& s) : sh(s) {}
    Shared& sh;
    gui::screens::TrackerView view;
    gui::screens::PhraseView phraseView;
    // Fork, tracker-first: the song the engine plays (tracker mode), sent when the project changed.
    std::uint64_t songGeneration = ~std::uint64_t {0};
    bool songInstalled = false;
    int songPattern = -1;
    void syncSong()
    {
        if (sh.ctx.engine == nullptr)
            return;
        const bool on = sh.ctx.settings != nullptr && sh.ctx.settings->get("tracker.mode", 0) >= 0.5f;
        auto& bridge = sh.ctx.engine->bridge();
        if (! on)
        {
            if (songInstalled && bridge.installRaw(engine::bridge::InstallKind::Song, 0, 0, nullptr, nullptr))
                songInstalled = false;
            return;
        }
        const auto gen = sh.bus().generation();
        const int edited = sh.ctx.settings != nullptr ? static_cast<int>(sh.ctx.settings->get("tracker.pattern", 0)) : 0;
        if (songInstalled && gen == songGeneration && edited == songPattern)
            return;
        model::TrackerSong song = sh.project().song;
        if (song.order.empty()) // no order list yet: the pattern being edited loops
        {
            if (static_cast<int>(song.patterns.size()) <= edited)
                song.patterns.resize(static_cast<std::size_t>(edited + 1));
            song.order = {edited};
        }
        if (bridge.install(engine::bridge::InstallKind::Song, 0, 0, engine::seq::buildSong(song)))
        {
            songInstalled = true;
            songGeneration = gen;
            songPattern = edited;
        }
    }
    int focusInstrument = -1, focusPhrase = -1; // trk.phraseFocus

    const gui::screens::PhraseView* fillPhrase()
    {
        auto& v = phraseView;
        v = {};
        v.note.fill(gui::screens::PhraseView::kNoNote);
        v.velocity.fill(127);
        const auto& list = sh.project().instruments;
        if (focusInstrument < 0 || focusInstrument >= static_cast<int>(list.size()) ||
            list[static_cast<std::size_t>(focusInstrument)].sample.empty())
            return &v;
        const auto& inst = list[static_cast<std::size_t>(focusInstrument)];
        v.instrument = focusInstrument;
        v.phraseCount = static_cast<int>(inst.phrases.size());
        v.playing = inst.phrase;
        const auto* ref = sh.project().sample(inst.sample);
        std::snprintf(v.name.data(), v.name.size(), "%s",
                      ! inst.name.empty() ? inst.name.c_str() : ref != nullptr ? ref->name.c_str() : "");
        if (focusPhrase >= v.phraseCount)
            focusPhrase = v.phraseCount - 1;
        if (focusPhrase < 0 && v.phraseCount > 0)
            focusPhrase = std::max(0, inst.phrase);
        v.phrase = focusPhrase;
        if (focusPhrase < 0)
            return &v;
        const auto& ph = inst.phrases[static_cast<std::size_t>(focusPhrase)];
        v.lines = ph.lines;
        v.lpb = ph.lpb;
        v.loop = ph.loop;
        v.baseNote = ph.baseNote;
        for (int l = 0; l < ph.lines && l < static_cast<int>(ph.rows.size()); ++l)
        {
            v.note[static_cast<std::size_t>(l)] = ph.rows[static_cast<std::size_t>(l)].note;
            v.velocity[static_cast<std::size_t>(l)] = ph.rows[static_cast<std::size_t>(l)].velocity;
        }
        return &v;
    }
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

    // The INS list: each slot's name (its own, else its sample's) and whether its sample is in the engine's pool.
    void fillInstruments(const model::Project& p)
    {
        const int n = std::min(static_cast<int>(p.instruments.size()), gui::screens::TrackerView::kInstruments);
        view.instrumentCount = n;
        for (int i = 0; i < gui::screens::TrackerView::kInstruments; ++i)
        {
            auto& name = view.instrumentNames[static_cast<std::size_t>(i)];
            auto& state = view.instrumentState[static_cast<std::size_t>(i)];
            name[0] = '\0';
            state = 0;
            view.instrumentPhrases[static_cast<std::size_t>(i)] = 0;
            view.instrumentPlaying[static_cast<std::size_t>(i)] = -1;
            if (i >= n)
                continue;
            const auto& inst = p.instruments[static_cast<std::size_t>(i)];
            if (inst.sample.empty())
                continue;
            view.instrumentPhrases[static_cast<std::size_t>(i)] = static_cast<std::int8_t>(inst.phrases.size());
            view.instrumentPlaying[static_cast<std::size_t>(i)] = static_cast<std::int8_t>(inst.phrase);
            const auto* ref = p.sample(inst.sample);
            const std::string& label = ! inst.name.empty() ? inst.name : ref != nullptr ? ref->name : inst.sample;
            std::snprintf(name.data(), name.size(), "%s", label.c_str());
            state = ref != nullptr ? 1 : 3; // its sample known (not loaded yet) / missing from the pool
            if (sh.ctx.samples != nullptr)
            {
                auto& slots = sh.ctx.samples->instruments();
                const core::SceneIndex si(i / core::kTracks);
                const core::TrackIndex ti(i % core::kTracks);
                state = slots.loading(si, ti) ? 1 : slots.current(si, ti) != nullptr ? 2 : ref != nullptr ? 1 : 3;
            }
        }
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
            auto& v = view.cells[t][static_cast<std::size_t>(l.step & (core::kStepsPerPattern - 1))];
            if (l.slot == model::LockSlot::Instrument) // the INS column
            {
                v.instrument = static_cast<std::int8_t>(std::clamp(static_cast<int>(std::lround(l.value)), 0, 127));
                continue;
            }
            if (l.slot == noteSlot)
                continue;
            if (v.locks++ == 0)
            {
                v.fxSlot = static_cast<std::uint8_t>(l.slot);
                v.fxValue = static_cast<float>(l.value);
            }
        }
        view.playStep = sh.playStep(view.patternLength, &view.playFraction);
        view.clipTracks = clip.tracks;
        view.clipRows = clip.rows;
        fillInstruments(p);
        return &view;
    }
};
} // namespace

void registerTracker(UiRouter& r, Shared& sh)
{
    auto part = std::make_shared<TrackerPart>(sh);
    r.addView("tracker", [part] { return static_cast<const void*>(part->fill()); });
    r.addView("tracker.phrase", [part] { return static_cast<const void*>(part->fillPhrase()); });
    r.addFrame([part](double) { part->syncSong(); }); // fork, tracker-first: tracker mode's song to the engine
    // ---- phrases (fork, DESIGN.md §6a) ----
    // trk.phraseFocus: a = instrument, b = phrase (−1 = its playing one): what "tracker.phrase" shows.
    r.addCommand("trk.phraseFocus", [part](const gui::UiCommand& c) {
        part->focusInstrument = c.a;
        part->focusPhrase = c.b;
        return true;
    });
    // trk.phraseNew: a = instrument: a new phrase, focused and playing.
    r.addCommand("trk.phraseNew", [part](const gui::UiCommand& c) {
        const int i = domain::trackerAddPhrase(part->sh.bus(), c.a);
        if (i < 0)
            return false;
        part->focusInstrument = c.a;
        part->focusPhrase = i;
        return true;
    });
    // trk.phraseSelect: a = instrument, b = phrase its notes play (−1 = off).
    r.addCommand("trk.phraseSelect", [part](const gui::UiCommand& c) {
        return domain::trackerSelectPhrase(part->sh.bus(), c.a, c.b);
    });
    // trk.phraseLine: a = instrument, b = phrase | line << 8, c = note + 2 (0 = OFF, 1 = clear) | velocity << 8.
    r.addCommand("trk.phraseLine", [part](const gui::UiCommand& c) {
        const int n = (c.c & 0xFF) - 2;
        return domain::trackerSetPhraseLine(part->sh.bus(), c.a, c.b & 0xFF, (c.b >> 8) & 0xFF,
                                            n == -2 ? model::kPhraseNoteOff : n, (c.c >> 8) & 0x7F);
    });
    // trk.phraseProps: a = instrument, b = phrase, c = property << 8 | value (0 LINES, 1 LPB, 2 LOOP, 3 BASE).
    r.addCommand("trk.phraseProps", [part](const gui::UiCommand& c) {
        const int what = (c.c >> 8) & 0xFF, value = c.c & 0xFF;
        return domain::trackerSetPhraseProps(part->sh.bus(), c.a, c.b, what == 0 ? value : -1, what == 1 ? value : -1,
                                             what == 2 ? value : -1, what == 3 ? value : -1);
    });
    // trk.note: a = track 0–15, b = row 0–63, c = MIDI note | velocity << 8 (velocity 0 = keep / a new step's 127).
    // b's bits 8–15 (trk.note, trk.noteAt): the step's INSTR — 0 = leave it, 1 = clear it, n + 2 = instrument n.
    r.addCommand("trk.note", [part](const gui::UiCommand& c) {
        return domain::trackerSetNote(part->sh.bus(), part->at(c.a), c.b & 0xFF, c.c & 0xFF, (c.c >> 8) & 0x7F,
                                      domain::kNoOffset, instrumentArg(c.b));
    });
    // trk.noteAt (live recording): as trk.note, c's bits 16–23 = micro timing + 64 (1/24 step, −23…+23).
    r.addCommand("trk.noteAt", [part](const gui::UiCommand& c) {
        return domain::trackerSetNote(part->sh.bus(), part->at(c.a), c.b & 0xFF, c.c & 0xFF, (c.c >> 8) & 0x7F,
                                      ((c.c >> 16) & 0xFF) - 64, instrumentArg(c.b));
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
    // trk.instFromTrack: a = instrument 0–127, b = track: the instrument takes the sample that track plays in this
    // scene (load it there with BROWSE first). trk.instClear: a = instrument: the slot is emptied.
    r.addCommand("trk.instFromTrack", [part](const gui::UiCommand& c) {
        const auto& p = part->sh.project();
        const auto& track = p.scenes[static_cast<std::size_t>(part->sh.scene())].tracks[static_cast<std::size_t>(c.b & (core::kTracks - 1))];
        const auto* ref = track.playback.sample.empty() ? nullptr : p.sample(track.playback.sample);
        if (ref == nullptr)
            return false;
        return domain::trackerSetInstrument(part->sh.bus(), c.a, ref->id, ref->name);
    });
    r.addCommand("trk.instClear", [part](const gui::UiCommand& c) {
        return domain::trackerSetInstrument(part->sh.bus(), c.a, {});
    });
    // trk.clear: a = track, b = row: the row's trigger and locks.
    r.addCommand("trk.clear", [part](const gui::UiCommand& c) {
        return domain::trackerClearStep(part->sh.bus(), part->at(c.a), c.b);
    });
}
} // namespace app::track
