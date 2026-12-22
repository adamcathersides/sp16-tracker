// TRACKER (fork: DESIGN-v2.md; gui/screens/tracker/Commands.md): view "tracker" (every track's cells
// of the current pattern as tracker rows, the playing row) and the commands trk.note, trk.velocity, trk.clear over
// domain/TrackerEdits.
#include "app/views/track/TrackShared.h"

#include "app/EngineHost.h"
#include "app/MidiHost.h"
#include "app/PluginHost.h"
#include "app/SampleHost.h"
#include "app/SettingsValues.h"
#include "core/Names.h"
#include "edit/CommandBus.h"
#include "engine/seq/TrackerPlayer.h"
#include "domain/SliceEdits.h"
#include "domain/TrackerEdits.h"
#include "domain/TrackerEngine.h"
#include "domain/TrackerSong.h"
#include "dsp/SampleBuffer.h"
#include "engine/EngineEvent.h"
#include "engine/midi_rt/LatencyProbe.h"
#include "engine/notes/NoteRouter.h"
#include "engine/sources/ReturnLanes.h"
#include "engine/voice/PoolSettings.h"
#include "gui/core/ScreenHost.h"
#include "gui/screens/tracker/PhraseView.h"
#include "gui/screens/tracker/ArrangerView.h"
#include "gui/screens/tracker/TrackerView.h"
#include "model/Project.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace app::track
{
namespace
{
// The INSTRUMENT page sends the MIDI fields by number (gui has no domain): they must stay domain::InstrumentField's.
using MidiField = gui::screens::TrackerView::MidiField;
static_assert(MidiField::kOutputTrack == static_cast<int>(domain::InstrumentField::OutputTrack));
static_assert(MidiField::kPort == static_cast<int>(domain::InstrumentField::MidiPort));
static_assert(MidiField::kChannel == static_cast<int>(domain::InstrumentField::MidiChannel));
static_assert(MidiField::kProgram == static_cast<int>(domain::InstrumentField::MidiProgram));
static_assert(MidiField::kBankMsb == static_cast<int>(domain::InstrumentField::MidiBankMsb));
static_assert(MidiField::kBankLsb == static_cast<int>(domain::InstrumentField::MidiBankLsb));
static_assert(MidiField::kTranspose == static_cast<int>(domain::InstrumentField::MidiTranspose));
static_assert(MidiField::kVoices == static_cast<int>(domain::InstrumentField::MidiVoices));
static_assert(MidiField::kAudioIn == static_cast<int>(domain::InstrumentField::MidiAudioIn));
static_assert(MidiField::kSendEarly == static_cast<int>(domain::InstrumentField::MidiSendEarly));
static_assert(MidiField::kHostPort == static_cast<int>(domain::InstrumentField::MidiHostPort));
using gui::screens::TrackerCellKind;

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
    // Fork, tracker-first: the song the engine plays (tracker mode), sent whenever it differs from the one sent last
    // (an edit, undo / redo, OPEN, another edited pattern). Compared by value: CommandBus::generation() counts project
    // replacements only, not edits (using it left the engine with the song as it was at start: PLAY was silent).
    model::TrackerSong songSent {};
    bool songInstalled = false;
    int liveSent = -1; // P3c: the live pattern of the song sent last
    void syncSong()
    {
        if (sh.ctx.engine == nullptr)
            return;
        auto& bridge = sh.ctx.engine->bridge();
        if (! songInstalled && sh.ctx.settings != nullptr) // start-up: ARRANGEMENT, whatever LIVE looped last time
            sh.ctx.settings->set("tracker.livePattern", 0, -1.0f);
        const int live = livePattern();
        model::TrackerSong song = songToPlay(live);
        if (songInstalled && song == songSent && live == liveSent)
            return;
        auto img = engine::seq::buildSong(song);
        img->livePattern = static_cast<std::int16_t>(live);
        if (bridge.install(engine::bridge::InstallKind::Song, 0, 0, std::move(img)))
        {
            songInstalled = true;
            songSent = std::move(song);
            liveSent = live;
        }
    }
    // P3c (JAM): the pattern looping live (−1 = the song: the order list, or the edited pattern without one).
    int livePattern() const
    {
        const int v = sh.ctx.settings != nullptr ? static_cast<int>(sh.ctx.settings->get("tracker.livePattern", 0)) : -1;
        return v >= 0 && v < model::trk::kMaxPatterns ? v : -1;
    }
    // The colour picker's RECENT row (Developer 2026-12-12): newest first, one "RRGGBB" line each in the preference
    // arranger.recentColours, shared by every project.
    static constexpr std::string_view kRecentKey = "arranger.recentColours";
    std::vector<std::int32_t> recentColours() const
    {
        std::vector<std::int32_t> out;
        if (sh.ctx.settings == nullptr)
            return out;
        for (const auto& line : sh.ctx.settings->list(kRecentKey))
        {
            char* end = nullptr;
            const long v = std::strtol(line.c_str(), &end, 16);
            if (end != line.c_str() && *end == 0 && v >= 0 && v <= model::trk::kColourMax &&
                static_cast<int>(out.size()) < gui::screens::ArrangerView::kRecentColours)
                out.push_back(static_cast<std::int32_t>(v));
        }
        return out;
    }
    void rememberColour(int rgb)
    {
        if (sh.ctx.settings == nullptr)
            return;
        // The new colour first, then the others without it (built front to back: GCC -O3 flags vector::insert at
        // begin() here as a potential null dereference, which broke the 0.1.8 release build).
        std::vector<std::int32_t> colours;
        colours.reserve(gui::screens::ArrangerView::kRecentColours);
        colours.push_back(rgb);
        for (const auto c : recentColours())
            if (c != rgb && static_cast<int>(colours.size()) < gui::screens::ArrangerView::kRecentColours)
                colours.push_back(c);
        std::vector<std::string> lines;
        for (const auto c : colours)
        {
            char hex[8];
            std::snprintf(hex, sizeof hex, "%06X", static_cast<unsigned>(c));
            lines.emplace_back(hex);
        }
        sh.ctx.settings->setList(kRecentKey, lines);
    }
    model::TrackerSong songToPlay(int live) const
    {
        const auto& song = sh.project().song;
        const int loop = live >= 0 ? live : song.order.empty() ? editedPattern() : -1;
        if (loop >= 0) // a live pattern, or no order list yet: that pattern loops
            return domain::trk::songOfPattern(song, loop);
        return song;
    }
    // trk.queue: `pattern` (−1 = back to the song) starts where the playing pass ends (stopped: at once).
    bool queue(int pattern)
    {
        if (sh.ctx.engine == nullptr || pattern >= model::trk::kMaxPatterns)
            return false;
        const int live = std::max(-1, pattern);
        auto song = songToPlay(live);
        auto img = engine::seq::buildSong(song);
        img->livePattern = static_cast<std::int16_t>(live);
        if (! sh.ctx.engine->bridge().install(engine::bridge::InstallKind::SongNext, 0, 0, std::move(img)))
            return false;
        songInstalled = true;
        songSent = std::move(song); // what plays from the boundary: no immediate re-send of it
        liveSent = live;
        if (sh.ctx.settings != nullptr)
        {
            sh.ctx.settings->set("tracker.livePattern", 0, static_cast<float>(live));
            if (live >= 0) // the TRACKER shows the pattern that plays
                sh.ctx.settings->set("tracker.pattern", 0, static_cast<float>(live));
        }
        return true;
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
            ! list[static_cast<std::size_t>(focusInstrument)].used()) // a sample, plug-in or MIDI slot's phrases
            return &v;
        const auto& inst = list[static_cast<std::size_t>(focusInstrument)];
        v.instrument = focusInstrument;
        v.phraseCount = static_cast<int>(inst.phrases.size());
        v.playing = inst.phrase;
        std::snprintf(v.name.data(), v.name.size(), "%s", domain::trackerInstrumentLabel(sh.project(), focusInstrument).c_str());
        if (focusPhrase >= v.phraseCount)
            focusPhrase = v.phraseCount - 1;
        if (focusPhrase < 0 && v.phraseCount > 0)
            focusPhrase = std::max(0, inst.phrase);
        v.phrase = focusPhrase;
        v.chordsPlay = inst.isPlugin() || inst.isMidi(); // every column sounds (a MIDI MONO slot: as one chord)
        if (focusPhrase < 0)
            return &v;
        const auto& ph = inst.phrases[static_cast<std::size_t>(focusPhrase)];
        v.lines = ph.lines;
        v.lpb = ph.lpb;
        v.loop = ph.loop;
        v.baseNote = ph.baseNote;
        v.columns = std::clamp(ph.columns, 1, gui::screens::PhraseView::kMaxColumns);
        for (auto& c : v.extraNote)
            c.fill(gui::screens::PhraseView::kNoNote);
        for (auto& c : v.extraVelocity)
            c.fill(127);
        for (int l = 0; l < ph.lines && l < static_cast<int>(ph.rows.size()); ++l)
        {
            const auto& row = ph.rows[static_cast<std::size_t>(l)];
            v.note[static_cast<std::size_t>(l)] = row.note;
            v.velocity[static_cast<std::size_t>(l)] = row.velocity;
            for (int c = 1; c < gui::screens::PhraseView::kMaxColumns; ++c)
            {
                v.extraNote[static_cast<std::size_t>(c - 1)][static_cast<std::size_t>(l)] = row.noteAt(c);
                v.extraVelocity[static_cast<std::size_t>(c - 1)][static_cast<std::size_t>(l)] = row.velocityAt(c);
            }
        }
        return &v;
    }
    domain::trk::Clip songClip; // fork, tracker-first: song mode's BLOCK clipboard (every song pattern)

    // trk.copy / trk.cut / trk.clearBlock: a = first | last track << 8, b = first | last row << 8.

    // The INS list: each slot's name (its own, else its sample's) and whether its sample is in the engine's pool.
    void fillInstruments(const model::Project& p)
    {
        const int n = std::min(static_cast<int>(p.instruments.size()), gui::screens::TrackerView::kInstruments);
        view.instrumentCount = n;
        for (int pad = 0; pad < core::kPads; ++pad) // P3 JAM KIT
            view.kit[static_cast<std::size_t>(pad)] = static_cast<std::int16_t>(domain::trackerKitInstrument(p, pad));
        fillMidiShared(p, n);
        forgetStale(p);
        const auto returns = planReturns(p, n);
        for (int i = 0; i < gui::screens::TrackerView::kInstruments; ++i)
        {
            auto& name = view.instrumentNames[static_cast<std::size_t>(i)];
            auto& state = view.instrumentState[static_cast<std::size_t>(i)];
            name[0] = '\0';
            state = 0;
            view.instrumentPhrases[static_cast<std::size_t>(i)] = 0;
            view.instrumentPlaying[static_cast<std::size_t>(i)] = -1;
            auto& play = view.instrumentPlay[static_cast<std::size_t>(i)];
            play = {};
            if (i >= n)
                continue;
            const auto& inst = p.instruments[static_cast<std::size_t>(i)];
            view.instrumentKind[static_cast<std::size_t>(i)] = gui::screens::TrackerView::InstrumentKind::Sample;
            if (inst.isMidi()) // 0.10.0: a MIDI instrument (notes to external gear, its audio back on LINE IN)
            {
                fillMidi(p, i, returns);
                continue;
            }
            if (inst.isPlugin()) // M3: a PLUGIN instrument (its host: app/PluginHost's pool)
            {
                view.instrumentKind[static_cast<std::size_t>(i)] = gui::screens::TrackerView::InstrumentKind::Plugin;
                const std::string& label = ! inst.name.empty() ? inst.name : inst.plugin.name.empty() ? inst.plugin.id : inst.plugin.name;
                std::snprintf(name.data(), name.size(), "%s", label.c_str());
                play.outputTrack = inst.outputTrack;
                state = sh.ctx.plugins != nullptr ? static_cast<std::uint8_t>(sh.ctx.plugins->poolState(i)) : 2;
                continue;
            }
            if (inst.sample().empty())
                continue;
            // P1 one pool: freesp16's Playback / AmpEnvelope / SliceSettings, as the INSTRUMENT page's knobs show them.
            const auto& pb = inst.playback;
            const auto& env = inst.ampEnv;
            play.frames = instrumentFrames(i);
            const std::int64_t whole = play.frames > 0 ? play.frames : model::playback::kWholeSample;
            play.start = pb.start;
            play.end = pb.length <= 0 || pb.length >= model::playback::kWholeSample || pb.start + pb.length > whole
                           ? whole
                           : pb.start + pb.length;
            play.loopStart = pb.loopStart;
            play.loop = pb.loop;
            play.reverse = pb.reverse;
            play.transpose = pb.pitchCents / 100;
            play.fine = pb.pitchCents - play.transpose * 100;
            play.volume = env.volume;
            play.entryVelocity = std::clamp(env.entryVelocity, 0, 127);
            play.envelope = ! env.bypass;
            play.attack = static_cast<int>(std::lround(env.attack * 127.0));
            play.hold = static_cast<int>(std::lround(env.hold * 128.0));
            play.release = static_cast<int>(std::lround(env.release * 128.0));
            play.slices = inst.sliceNotes ? domain::slice::validCount(inst.slices.gridCount) : 0;
            play.area = std::max(0, inst.slices.windowOffset);
            view.instrumentPhrases[static_cast<std::size_t>(i)] = static_cast<std::int8_t>(inst.phrases.size());
            view.instrumentPlaying[static_cast<std::size_t>(i)] = static_cast<std::int8_t>(inst.phrase);
            const auto* ref = p.sample(inst.sample());
            const std::string& label = ! inst.name.empty() ? inst.name : ref != nullptr ? ref->name : inst.sample();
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

    // ---- 0.10.0: MIDI slots (design §6.5) ----
    // MEASURE: each slot's last result (MidiPlay::latencyHits / latencyTenths) and the slot being measured (−1 = none).
    std::array<std::int16_t, gui::screens::TrackerView::kInstruments> latencyHits = [] {
        std::array<std::int16_t, gui::screens::TrackerView::kInstruments> a {};
        a.fill(gui::screens::TrackerView::MidiPlay::kNotMeasured);
        return a;
    }();
    std::array<std::int16_t, gui::screens::TrackerView::kInstruments> latencyTenths {};
    int measuring = -1;
    std::vector<engine::voice::PoolSettings> planStore; // the MIDI slots' return settings (planReturns' input)
    std::vector<app::MidiHost::HostPort> hostPorts; // A7b: PORT's host devices as the view shows them (trk.insParam names them)
    // A result belongs to the slot's MIDI set-up as it was measured (SEND EARLY left out): the slot changed
    // (cleared, replaced, duplicated into, another port / channel / sound, undo / redo) or another project = forgotten.
    std::array<model::MidiInstrument, gui::screens::TrackerView::kInstruments> latencyKey {};
    std::uint64_t latencyProject = 0;
    double nowMs = 0, measureSinceMs = -1; // the UI clock (frame hook); when MEASURE was asked (−1 = not yet seen)
    static constexpr double kMeasureTimeoutMs = 8000; // the engine answers within ≈ 5.1 s; past this: NO RESULT
    static model::MidiInstrument keyOf(const model::TrackerInstrument& in)
    {
        auto k = in.midi;
        k.sendEarlyTenthsMs = 0;
        return k;
    }
    void forgetStale(const model::Project& p)
    {
        using MidiPlay = gui::screens::TrackerView::MidiPlay;
        const bool otherProject = sh.bus().generation() != latencyProject;
        latencyProject = sh.bus().generation();
        for (int i = 0; i < gui::screens::TrackerView::kInstruments; ++i)
        {
            const auto at = static_cast<std::size_t>(i);
            if (latencyHits[at] == MidiPlay::kNotMeasured)
                continue;
            const bool same = i < static_cast<int>(p.instruments.size()) && p.instruments[at].isMidi() &&
                              keyOf(p.instruments[at]) == latencyKey[at];
            if (same && ! otherProject)
                continue;
            latencyHits[at] = MidiPlay::kNotMeasured;
            latencyTenths[at] = 0;
            if (measuring == i)
                measuring = -1; // the engine cancels a measurement whose slot changed / a project load itself
        }
    }
    // The audio returns as the engine plans them (engine::sources::planReturns over the MIDI slots).
    engine::sources::ReturnPlans planReturns(const model::Project& p, int n)
    {
        std::array<const engine::voice::PoolSettings*, gui::screens::TrackerView::kInstruments> slots {};
        planStore.clear();
        for (int i = 0; i < n; ++i)
            if (p.instruments[static_cast<std::size_t>(i)].isMidi())
                planStore.emplace_back();
        std::size_t k = 0;
        for (int i = 0; i < n; ++i)
        {
            const auto& in = p.instruments[static_cast<std::size_t>(i)];
            if (! in.isMidi())
                continue;
            auto& s = planStore[k++];
            s = domain::trk::poolSettingsOf(p, i, {}); // what SampleHost sends the engine (no FX types: not needed)
            slots[static_cast<std::size_t>(i)] = &s;
        }
        return engine::sources::planReturns(slots.data(), n);
    }
    // A7b: a name into a view's fixed buffer, cut on a character (core::utf8Prefix).
    template <std::size_t N>
    static void copyName(std::array<char, N>& out, std::string_view name)
    {
        const auto cut = core::utf8Prefix(name, N - 1);
        std::snprintf(out.data(), N, "%.*s", static_cast<int>(cut.size()), cut.data());
    }
    // What every MIDI slot's page shows: the port names (the desktop's by name), playing, the input monitor. With no
    // MIDI slot the port names are not built (nothing shows them; final review A).
    void fillMidiShared(const model::Project& p, int n)
    {
        bool anyMidi = false;
        for (int i = 0; i < n && ! anyMidi; ++i)
            anyMidi = p.instruments[static_cast<std::size_t>(i)].isMidi();
        if (! anyMidi)
        {
            for (auto& name : view.midiPortNames)
                name[0] = '\0';
            hostPorts.clear();
            view.midiHostCount = 0;
            for (auto& name : view.midiHostPorts)
                name[0] = '\0';
        }
        for (int k = 0; anyMidi && k < 2; ++k)
        {
            const std::string name = sh.ctx.midi != nullptr ? sh.ctx.midi->poolPortName(k) : std::string {};
            std::snprintf(view.midiPortNames[static_cast<std::size_t>(k)].data(), view.midiPortNames[0].size(), "%s",
                          name.c_str());
        }
        if (anyMidi)
        {
            hostPorts = sh.ctx.midi != nullptr ? sh.ctx.midi->hostPorts() : std::vector<app::MidiHost::HostPort> {};
            if (hostPorts.size() > static_cast<std::size_t>(gui::screens::TrackerView::kHostPorts))
                hostPorts.resize(static_cast<std::size_t>(gui::screens::TrackerView::kHostPorts));
            view.midiHostCount = static_cast<int>(hostPorts.size());
            for (std::size_t k = 0; k < view.midiHostPorts.size(); ++k)
                copyName(view.midiHostPorts[k],
                         k < hostPorts.size() ? std::string_view(hostPorts[k].name) : std::string_view {});
        }
        view.playing = false;
        view.inputMonitored = false;
        if (sh.ctx.engine != nullptr)
        {
            const auto feed = sh.ctx.engine->feed();
            view.playing = feed.playing;
            view.inputMonitored = feed.returnMonitored;
        }
    }
    void fillMidi(const model::Project& p, int i, const engine::sources::ReturnPlans& returns)
    {
        using MidiPlay = gui::screens::TrackerView::MidiPlay;
        const auto at = static_cast<std::size_t>(i);
        const auto& inst = p.instruments[at];
        view.instrumentKind[at] = gui::screens::TrackerView::InstrumentKind::Midi;
        std::snprintf(view.instrumentNames[at].data(), view.instrumentNames[at].size(), "%s",
                      domain::trackerInstrumentLabel(p, i).c_str());
        view.instrumentState[at] = 2;
        view.instrumentPhrases[at] = static_cast<std::int8_t>(inst.phrases.size());
        view.instrumentPlaying[at] = static_cast<std::int8_t>(inst.phrase);
        auto& play = view.instrumentPlay[at];
        play.outputTrack = std::clamp(inst.outputTrack, 0, core::kTracks - 1);
        auto& m = play.midi;
        const auto& mi = inst.midi;
        m.port = static_cast<int>(mi.port);
        m.channel = mi.channel;
        m.program = mi.program;
        m.bankMsb = mi.bankMsb;
        m.bankLsb = mi.bankLsb;
        m.transpose = mi.transpose;
        m.mono = mi.voices == model::MidiVoices::Mono;
        m.audioIn = static_cast<int>(mi.audioIn);
        m.sendEarly = mi.sendEarlyTenthsMs;
        if (mi.port == model::MidiPortSel::Host) // A7b: its device, and whether (and where in PORT's list) it is now
        {
            copyName(m.hostName, mi.hostPort);
            // MidiHost's resolution (the slot the engine sends to); its place in PORT's list follows from it.
            const int slot = sh.ctx.midi != nullptr ? sh.ctx.midi->hostPortSlot(mi.hostPort) : -1;
            m.hostConnected = slot >= 0;
            m.hostIndex = -1;
            for (std::size_t k = 0; k < hostPorts.size(); ++k)
                if (hostPorts[k].slot == slot && slot >= 0)
                    m.hostIndex = static_cast<int>(k);
        }
        m.latencyHits = latencyHits[at];
        m.latencyTenths = latencyTenths[at];
        // The return: its own lane, a lower slot's shared one, or refused (the lane on the other track that takes
        // its LINE IN side).
        const auto sides = [](int code) { return code == 0 ? 3 : code == 1 ? 1 : 2; }; // model/InputCodes: 0 LR, 1 L, 2 R
        const int code = m.audioIn == 1 ? 0 : m.audioIn == 2 ? 1 : m.audioIn == 3 ? 2 : -1;
        m.returnState = MidiPlay::kReturnOff;
        m.returnTrack = play.outputTrack;
        m.returnOwner = -1;
        if (code < 0)
            return;
        for (const auto& ln : returns.lane)
        {
            if (ln.input < 0)
                continue;
            if (returns.clashes(i) && (sides(ln.input) & sides(code)) != 0)
            {
                m.returnState = MidiPlay::kReturnClash;
                m.returnTrack = ln.track;
                return;
            }
            if (! returns.clashes(i) && ln.input == code && ln.track == play.outputTrack)
            {
                m.returnState = ln.owner == i ? MidiPlay::kReturnOwn : MidiPlay::kReturnShared;
                m.returnOwner = ln.owner;
                return;
            }
        }
        if (returns.clashes(i)) // both lanes taken by other inputs
        {
            m.returnState = MidiPlay::kReturnClash;
            m.returnTrack = returns.lane[0].track;
        }
    }
    // trk.measure: MEASURE slot `i` (stopped, a MIDI slot with AUDIO IN; the engine refuses the rest too); −1 cancels.
    bool measure(int i)
    {
        if (sh.ctx.engine == nullptr)
            return false;
        auto& bridge = sh.ctx.engine->bridge();
        if (i < 0)
        {
            if (measuring < 0 || ! bridge.control(engine::bridge::ControlId::MidiMeasure, -1.0f))
                return false;
            latencyHits[static_cast<std::size_t>(measuring)] = engine::EngineEvent::kLatencyCancelled;
            measuring = -1;
            return true;
        }
        const auto& list = sh.project().instruments;
        if (i >= static_cast<int>(list.size()) || i >= gui::screens::TrackerView::kInstruments ||
            ! list[static_cast<std::size_t>(i)].isMidi() || list[static_cast<std::size_t>(i)].midi.audioIn == model::AudioReturn::Off)
            return false;
        if (sh.ctx.engine->feed().playing) // refused while playing (the page says why)
            return false;
        if (! bridge.control(engine::bridge::ControlId::MidiMeasure, static_cast<float>(i)))
            return false;
        if (measuring >= 0 && measuring != i)
            latencyHits[static_cast<std::size_t>(measuring)] = engine::EngineEvent::kLatencyCancelled;
        forgetStale(sh.project());
        measuring = i;
        measureSinceMs = -1; // the next frame starts the clock
        latencyHits[static_cast<std::size_t>(i)] = gui::screens::TrackerView::MidiPlay::kMeasuring;
        latencyKey[static_cast<std::size_t>(i)] = keyOf(list[static_cast<std::size_t>(i)]);
        return true;
    }
    // trk.latency: the engine's MidiLatency (GuiHost forwards it). ≥ 3 hits: SEND EARLY = the median (clamped to its
    // 100 ms, one undo step "MEASURE"); fewer: kept. A toast either way.
    bool latency(int i, int hits, int tenths)
    {
        if (i < 0 || i >= gui::screens::TrackerView::kInstruments)
            return false;
        const auto at = static_cast<std::size_t>(i);
        if (hits == engine::EngineEvent::kLatencyCancelled && measuring != i)
            return true; // the cancel the app asked for (it shows CANCELLED / NO RESULT already), or a stale one
        if (measuring == i)
            measuring = -1;
        const auto& list = sh.project().instruments;
        if (i < static_cast<int>(list.size()) && list[at].isMidi())
            latencyKey[at] = keyOf(list[at]);
        latencyHits[at] = static_cast<std::int16_t>(hits);
        latencyTenths[at] = static_cast<std::int16_t>(std::clamp(tenths, 0, 32767));
        char text[96];
        if (hits >= engine::midi_rt::LatencyProbe::kMinHits) // fewer keep SEND EARLY
        {
            const bool tooLong = tenths > 1000;
            domain::trackerSetMeasuredSendEarly(sh.bus(), i, tenths);
            if (tooLong)
                std::snprintf(text, sizeof text, "TOO LONG: %.1f ms \xC2\xB7 SEND EARLY 100.0 ms (THE MOST)", tenths / 10.0);
            else
                std::snprintf(text, sizeof text, "SEND EARLY %.1f ms (MEASURED %d/5)", tenths / 10.0, hits);
        }
        else if (hits == 0)
            std::snprintf(text, sizeof text, "MEASURE: NO SOUND ON LINE IN \xC2\xB7 SEND EARLY KEPT");
        else if (hits > 0)
            std::snprintf(text, sizeof text, "MEASURE: UNSTEADY (%d/5) \xC2\xB7 SEND EARLY KEPT", hits);
        else if (hits == engine::EngineEvent::kLatencyRefused)
            std::snprintf(text, sizeof text, "MEASURE REFUSED: STOP THE SONG, AUDIO IN ON, A PORT CONNECTED");
        else
            std::snprintf(text, sizeof text, "MEASURE CANCELLED");
        sh.toast(text);
        return true;
    }
    // A running MEASURE ends when its slot is no longer the selected one or the INSTRUMENT page is left.
    void watchMeasure(double now)
    {
        nowMs = now;
        if (measuring < 0)
            return;
        if (measureSinceMs < 0)
            measureSinceMs = now;
        else if (now - measureSinceMs > kMeasureTimeoutMs) // no result came (a lost event): give up, MEASURE again
        {
            const int slot = measuring;
            measure(-1);
            measuring = -1;
            latencyHits[static_cast<std::size_t>(slot)] = gui::screens::TrackerView::MidiPlay::kNoResult;
            sh.toast("MEASURE: NO RESULT \xC2\xB7 TRY AGAIN");
            return;
        }
        const bool otherSlot = sh.ctx.settings != nullptr &&
                               static_cast<int>(sh.ctx.settings->get("tracker.currentInstrument", 0)) != measuring;
        const bool leftPage = sh.ctx.host != nullptr && sh.ctx.host->current().id != "track.instrument";
        if (otherSlot || leftPage)
            measure(-1);
    }

    // The loaded sample's length of instrument i (0 = not loaded, or no sample host: tests).
    std::int64_t instrumentFrames(int i) const
    {
        if (sh.ctx.samples == nullptr)
            return 0;
        const auto* b = sh.ctx.samples->instruments().current(core::SceneIndex(i / core::kTracks), core::TrackIndex(i % core::kTracks));
        return b != nullptr ? b->frames : 0;
    }

    // ---- the song: the view and the edits are the song pattern's (P4: the only mode) ----
    // Without the settings (tests): the pattern trk.pattern last set.
    int localPattern = 0;
    int editedPattern() const
    {
        const int p = sh.ctx.settings != nullptr ? static_cast<int>(sh.ctx.settings->get("tracker.pattern", 0)) : localPattern;
        return std::clamp(p, 0, model::trk::kMaxPatterns - 1);
    }
    model::TrkCell songCell(int track, int row) const
    {
        const auto& song = sh.project().song;
        const int pi = editedPattern();
        if (pi < static_cast<int>(song.patterns.size()))
            if (const auto* c = domain::trk::cellAt(song.patterns[static_cast<std::size_t>(pi)], track, 0, row))
                return *c;
        model::TrkCell c;
        c.track = static_cast<std::uint8_t>(track & (core::kTracks - 1));
        c.row = static_cast<std::uint16_t>(std::clamp(row, 0, model::trk::kMaxRows - 1));
        return c;
    }
    bool writeSongCell(const model::TrkCell& c) { return domain::trk::setCell(sh.bus(), editedPattern(), c); }
    const model::TrkPattern* editedSong() const
    {
        const auto& song = sh.project().song;
        const int pi = editedPattern();
        return pi < static_cast<int>(song.patterns.size()) ? &song.patterns[static_cast<std::size_t>(pi)] : nullptr;
    }
    // trk.copy / trk.cut / trk.clearBlock's block on the song pattern (rows 0–255 in 8 bits).
    domain::trk::Block songBlock(const gui::UiCommand& c) const
    {
        const auto* p = editedSong();
        return domain::trk::block(c.a & 0xFF, c.b & 0xFF, (c.a >> 8) & 0xFF, (c.b >> 8) & 0xFF, p != nullptr ? p->rows : 64);
    }
    // trk.note / trk.noteAt in song mode: note, INSTR (instrumentArg), velocity → VOL, delay.
    bool songNote(int track, int row, int note, int velocity, int instrument, int delay, int slice = -1)
    {
        auto c = songCell(track, row);
        if (slice >= 0) // SLICE pads: Sxx
            c.fx1 = {'S', static_cast<std::uint8_t>(std::min(slice, 255))};
        c.note = static_cast<std::int8_t>(std::clamp(note, 0, domain::kTrackerMaxNote));
        if (instrument != domain::kNoInstrument)
            c.instrument = static_cast<std::int16_t>(instrument < 0 ? model::trk::kNone : std::min(instrument, 127));
        if (velocity > 0)
            c.velocity = static_cast<std::int16_t>(velocity >= 127 ? model::trk::kNone : velocity * 128 / 127);
        if (delay != domain::kNoOffset)
            c.delay = static_cast<std::int8_t>(std::clamp(delay, -domain::kMaxOffset, domain::kMaxOffset));
        return writeSongCell(c);
    }
    const gui::screens::TrackerView* fillSong()
    {
        const auto& p = sh.project();
        const auto& scene = p.scenes[static_cast<std::size_t>(sh.scene())];
        const int pi = editedPattern();
        const model::TrkPattern* pat = pi < static_cast<int>(p.song.patterns.size()) ? &p.song.patterns[static_cast<std::size_t>(pi)] : nullptr;
        view.songMode = true;
        view.songPattern = pi;
        view.lpb = p.song.lpb;
        view.songPatternColour = pat != nullptr ? std::clamp(pat->colour, -1, model::trk::kColourMax) : -1; // ARRANGER's COLOUR / NAME
        std::snprintf(view.songPatternName.data(), view.songPatternName.size(), "%s", pat != nullptr ? pat->name.c_str() : "");
        view.patternUsed = 0; // P3c (JAM): the patterns that hold notes (the STEP lamps)
        view.patternColour.fill(-1); // LIVE's STEP lamps show them (Developer 2026-12-12)
        for (std::size_t k = 0; k < p.song.patterns.size() && k < 64; ++k)
        {
            if (! p.song.patterns[k].cells.empty())
                view.patternUsed |= std::uint64_t {1} << k;
            view.patternColour[k] = std::clamp(p.song.patterns[k].colour, -1, model::trk::kColourMax);
        }
        view.patternLength = pat != nullptr ? std::clamp(pat->rows, 1, gui::screens::TrackerView::kMaxRows) : 64;
        for (int t = 0; t < core::kTracks; ++t)
        {
            auto& tv = view.tracks[static_cast<std::size_t>(t)];
            tv.muted = scene.tracks[static_cast<std::size_t>(t)].mute; // the mixer channel's mute (TRACKER: MUTE key)
            tv.length = 0;
            tv.noteMin = 0;
            tv.noteMax = static_cast<std::int16_t>(domain::kTrackerMaxNote);
            for (auto& v : view.cells[static_cast<std::size_t>(t)])
                v = {};
        }
        if (pat != nullptr)
            for (const auto& c : pat->cells)
            {
                if (c.column != 0 || c.row >= gui::screens::TrackerView::kMaxRows)
                    continue; // one note column shown (more later)
                auto& v = view.cells[static_cast<std::size_t>(c.track & (core::kTracks - 1))][c.row];
                v.kind = c.note >= 0 ? TrackerCellKind::Full : TrackerCellKind::Empty;
                v.note = c.note;
                v.instrument = static_cast<std::int8_t>(c.instrument < 0 ? -1 : std::min<int>(c.instrument, 127));
                v.velocity = static_cast<std::uint8_t>(c.velocity < 0 ? 127 : std::clamp(c.velocity * 127 / 128, 1, 127));
                v.slice = static_cast<std::int16_t>(c.fx1.command == 'S' ? c.fx1.param : -1);
                v.level = static_cast<std::int16_t>(c.level < 0 ? -1 : std::min<int>(c.level, 128)); // VOL
                v.fxCommand = static_cast<char>(c.fx1.command); // the FX column (fx1)
                v.fxParam = c.fx1.param;
            }
        // The playhead: the engine's song row in this pattern (an empty order list loops the edited pattern).
        view.playStep = 0;
        view.playFraction = 0;
        if (sh.ctx.engine != nullptr)
        {
            const auto feed = sh.ctx.engine->feed();
            view.livePlaying = feed.trackerLive; // P3c (JAM)
            view.liveQueued = feed.trackerQueued;
            if (feed.playing && feed.trackerRow >= 0)
            {
                int start = 0, row = feed.trackerRow;
                if (feed.trackerLive >= 0) // a live loop: the playhead on the pattern that loops
                    view.playStep = pi == feed.trackerLive ? row % view.patternLength + 1 : 0;
                else if (p.song.order.empty())
                    view.playStep = row % view.patternLength + 1;
                else
                    for (const int idx : p.song.order)
                    {
                        const int rows = idx >= 0 && idx < static_cast<int>(p.song.patterns.size())
                                             ? p.song.patterns[static_cast<std::size_t>(idx)].rows : 0;
                        if (row < start + rows)
                        {
                            view.playStep = idx == pi ? row - start + 1 : 0;
                            break;
                        }
                        start += rows;
                    }
            }
        }
        view.clipTracks = songClip.tracks;
        view.clipRows = songClip.rows;
        fillInstruments(p);
        return &view;
    }

    const gui::screens::TrackerView* fill() { return fillSong(); }

    // ---- ARRANGER (DESIGN-v2 §2c): the order list ----
    gui::screens::ArrangerView arranger;
    const gui::screens::ArrangerView* fillArranger()
    {
        const auto& song = sh.project().song;
        auto& a = arranger;
        const int edited = editedPattern();
        a.implicit = song.order.empty();
        a.count = a.implicit ? 1 : std::min(static_cast<int>(song.order.size()), gui::screens::ArrangerView::kMaxPositions);
        for (int i = 0; i < a.count; ++i)
        {
            const int p = a.implicit ? edited : song.order[static_cast<std::size_t>(i)];
            a.pattern[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(p);
            a.rows[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(domain::trk::patternRows(song, p));
            const auto* pat = p >= 0 && p < static_cast<int>(song.patterns.size()) ? &song.patterns[static_cast<std::size_t>(p)] : nullptr;
            a.hasNotes[static_cast<std::size_t>(i)] = pat != nullptr && ! pat->cells.empty() ? 1 : 0;
            a.colour[static_cast<std::size_t>(i)] = pat != nullptr ? std::clamp(pat->colour, -1, model::trk::kColourMax) : -1;
            auto& name = a.name[static_cast<std::size_t>(i)];
            std::snprintf(name.data(), name.size(), "%s", pat != nullptr ? pat->name.c_str() : "");
        }
        a.recentCount = 0;
        for (const auto rgb : recentColours())
            a.recent[static_cast<std::size_t>(a.recentCount++)] = rgb;
        a.editedPattern = edited;
        a.lpb = song.lpb;
        a.playingPos = a.playRow = a.liveLoop = -1;
        a.live = livePattern();
        a.queued = -2;
        a.songPattern = edited;
        const bool loop = ! a.implicit && domain::trk::hasLoop(song);
        a.loopStart = loop ? song.loopStart : -1;
        a.loopEnd = loop ? song.loopEnd : -1;
        a.cuePos = -1;
        if (sh.ctx.engine != nullptr)
        {
            const auto feed = sh.ctx.engine->feed();
            a.queued = feed.trackerQueued;
            if (feed.trackerCue > 0) // ARRANGER JUMP while stopped: where PLAY starts (it stays until changed)
                a.cuePos = domain::trk::placeOf(song, feed.trackerCue, -1, edited).pos;
            if (feed.playing && feed.trackerRow >= 0 && feed.trackerLive < 0)
                a.songPattern = domain::trk::placeOf(song, feed.trackerRow, -1, edited).pattern;
            if (feed.playing && feed.trackerRow >= 0)
            {
                const auto place = domain::trk::placeOf(song, feed.trackerRow, feed.trackerLive, edited);
                a.playingPos = place.pos;
                a.playRow = place.row;
                a.liveLoop = feed.trackerLive;
            }
        }
        return &a;
    }
};
} // namespace

void registerTracker(UiRouter& r, Shared& sh)
{
    auto part = std::make_shared<TrackerPart>(sh);
    r.addView("tracker", [part] { return static_cast<const void*>(part->fill()); });
    r.addView("tracker.phrase", [part] { return static_cast<const void*>(part->fillPhrase()); });
    r.addView("arranger", [part] { return static_cast<const void*>(part->fillArranger()); });
    // ---- ARRANGER (DESIGN-v2 §2c) ----
    // arr.op: a = domain::trk::OrderOp, b = the position (an empty order list starts from the edited pattern).
    r.addCommand("arr.op", [part](const gui::UiCommand& c) {
        if (c.a < 0 || c.a > static_cast<int>(domain::trk::OrderOp::MoveDown))
            return false;
        return domain::trk::editOrder(part->sh.bus(), static_cast<domain::trk::OrderOp>(c.a), c.b, part->editedPattern()) >= 0;
    });
    // arr.pattern: a = the position, b = the pattern it plays (0–255).
    r.addCommand("arr.pattern", [part](const gui::UiCommand& c) {
        return domain::trk::setOrderPattern(part->sh.bus(), c.a, std::clamp(c.b, 0, model::trk::kMaxPatterns - 1),
                                            part->editedPattern());
    });
    // arr.rows: a = the pattern, b = its length (1–256). arr.lpb: a = lines per beat (1–32).
    r.addCommand("arr.rows", [part](const gui::UiCommand& c) {
        return domain::trk::setPatternRows(part->sh.bus(), std::clamp(c.a, 0, model::trk::kMaxPatterns - 1), c.b);
    });
    r.addCommand("arr.lpb", [part](const gui::UiCommand& c) { return domain::trk::setLpb(part->sh.bus(), c.a); });
    // arr.loop (0.3.0): a = the position, b = 1: SHIFT (extend the loop to it). domain::trk::loopAt.
    r.addCommand("arr.loop", [part](const gui::UiCommand& c) {
        return domain::trk::loopAt(part->sh.bus(), c.a, c.b == 1, part->editedPattern());
    });
    // arr.jump (0.3.0): a = the position. Playing (ARRANGEMENT): its row 0 plays from the next row tick; stopped: PLAY
    // starts there. Refused in LIVE mode (a pattern loops) and without an engine.
    r.addCommand("arr.jump", [part](const gui::UiCommand& c) {
        const auto& song = part->sh.project().song;
        const int positions = song.order.empty() ? 1 : static_cast<int>(song.order.size());
        if (part->sh.ctx.engine == nullptr || part->livePattern() >= 0 || c.a < 0 || c.a >= positions)
            return false;
        return part->sh.ctx.engine->bridge().control(engine::bridge::ControlId::SongLocate,
                                                     static_cast<float>(domain::trk::orderRow(song, c.a)));
    });
    // arr.colour: a = the pattern, b = its COLOUR (−1 = none, else 0xRRGGBB), c = 1: picked in the colour picker (it
    // goes first in the recent colours; knob turns do not). NAME: the view's setName (text).
    r.addCommand("arr.colour", [part](const gui::UiCommand& c) {
        if (c.c == 1 && c.b >= 0 && c.b <= model::trk::kColourMax)
            part->rememberColour(c.b);
        return domain::trk::setPatternColour(part->sh.bus(), std::clamp(c.a, 0, model::trk::kMaxPatterns - 1), c.b);
    });
    part->arranger.setName = [p = part.get()](int pattern, std::string_view name) {
        domain::trk::setPatternName(p->sh.bus(), std::clamp(pattern, 0, model::trk::kMaxPatterns - 1), name);
    };
    r.addFrame([part](double) { part->syncSong(); }); // fork, tracker-first: tracker mode's song to the engine
    // trk.pattern: a = the song pattern edited (0–255). (trk.mode went with P4: the tracker is the only mode.)
    r.addCommand("trk.pattern", [part](const gui::UiCommand& c) {
        part->localPattern = std::clamp(c.a, 0, model::trk::kMaxPatterns - 1);
        if (part->sh.ctx.settings != nullptr)
            part->sh.ctx.settings->set("tracker.pattern", 0, static_cast<float>(part->localPattern));
        return true;
    });
    // ---- phrases (fork, DESIGN-v2.md appendix A2) ----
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
    // trk.phraseLine: a = instrument, b = phrase | line << 8, c = note + 2 (0 = OFF, 1 = clear) | velocity << 8 |
    // column << 16 (0.10.0: the note column 0–3; absent = column 1).
    r.addCommand("trk.phraseLine", [part](const gui::UiCommand& c) {
        const int n = (c.c & 0xFF) - 2;
        return domain::trackerSetPhraseLine(part->sh.bus(), c.a, c.b & 0xFF, (c.b >> 8) & 0xFF,
                                            n == -2 ? model::kPhraseNoteOff : n, (c.c >> 8) & 0x7F, (c.c >> 16) & 0x3);
    });
    // trk.phraseColumns (0.10.0): a = instrument, b = phrase, c = note columns 1–4.
    r.addCommand("trk.phraseColumns", [part](const gui::UiCommand& c) {
        return domain::trackerSetPhraseColumns(part->sh.bus(), c.a, c.b, c.c);
    });
    // trk.phraseShift (0.3.0): a = instrument, b = phrase | line << 8, c = 1 insert an empty line / 0 delete the line.
    r.addCommand("trk.phraseShift", [part](const gui::UiCommand& c) {
        return domain::trackerShiftPhraseLines(part->sh.bus(), c.a, c.b & 0xFF, (c.b >> 8) & 0xFF, c.c != 0);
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
        return part->songNote(c.a, c.b & 0xFF, c.c & 0xFF, (c.c >> 8) & 0x7F, instrumentArg(c.b), domain::kNoOffset,
                              ((c.c >> 16) & 0xFF) - 1);
    });
    // trk.noteAt (live recording): as trk.note, c's bits 16–23 = micro timing + 64 (1/24 step, −23…+23).
    r.addCommand("trk.noteAt", [part](const gui::UiCommand& c) {
        return part->songNote(c.a, c.b & 0xFF, c.c & 0xFF, (c.c >> 8) & 0x7F, instrumentArg(c.b), ((c.c >> 16) & 0xFF) - 64,
                              ((c.c >> 24) & 0x7F) - 1);
    });
    // trk.off: a = track, b = row, c = 0 OFF (the note is released: its envelope's release plays) / 1 CUT
    // (stopped at once). The cell holds only that (no instrument, volume or delay).
    r.addCommand("trk.off", [part](const gui::UiCommand& c) {
        auto cell = part->songCell(c.a, c.b & 0xFF);
        cell.note = static_cast<std::int8_t>(c.c == 1 ? model::trk::kNoteCut : model::trk::kNoteOff);
        cell.instrument = model::trk::kNone;
        cell.velocity = model::trk::kNone;
        cell.delay = 0;
        return part->writeSongCell(cell);
    });
    // trk.insertRow / trk.deleteRow: a = track, b = row (insert / backspace on one track).
    r.addCommand("trk.insertRow", [part](const gui::UiCommand& c) {
        return domain::trk::shiftRows(part->sh.bus(), part->editedPattern(), c.a, c.b, true);
    });
    r.addCommand("trk.deleteRow", [part](const gui::UiCommand& c) {
        return domain::trk::shiftRows(part->sh.bus(), part->editedPattern(), c.a, c.b, false);
    });
    // trk.velocity: a = track, b = row, c = velocity 1–127.
    r.addCommand("trk.velocity", [part](const gui::UiCommand& c) {
        auto cell = part->songCell(c.a, c.b);
        if (cell.note < 0)
            return false;
        cell.velocity = static_cast<std::int16_t>(c.c >= 127 ? model::trk::kNone : std::clamp(c.c, 1, 127) * 128 / 127);
        return part->writeSongCell(cell);
    });
    // trk.level: a = track, b = row, c = VOL 0–128 (−1 = none): the track's instrument level from this row on (any
    // cell, with or without a note; Developer 2026-12-12).
    r.addCommand("trk.level", [part](const gui::UiCommand& c) {
        auto cell = part->songCell(c.a, c.b);
        cell.level = static_cast<std::int16_t>(c.c < 0 ? model::trk::kNone : std::min(c.c, 128));
        return part->writeSongCell(cell);
    });
    // trk.fx: a = track, b = row, c = command << 8 | value (command 0 = clear): the FX column (fx1), any cell —
    // S = play from slice, W = SEND AMOUNT (held).
    r.addCommand("trk.fx", [part](const gui::UiCommand& c) {
        auto cell = part->songCell(c.a, c.b);
        const int command = (c.c >> 8) & 0xFF;
        cell.fx1 = command == 0 ? model::TrkFx {} : model::TrkFx {static_cast<std::uint8_t>(command), static_cast<std::uint8_t>(c.c & 0xFF)};
        return part->writeSongCell(cell);
    });
    // trk.slice: a = track, b = row, c = slice 0–255 (−1 = none): fx1 = Sxx, the note plays from that slice.
    r.addCommand("trk.slice", [part](const gui::UiCommand& c) {
        auto cell = part->songCell(c.a, c.b);
        if (cell.note < 0)
            return false;
        cell.fx1 = c.c < 0 ? model::TrkFx {} : model::TrkFx {'S', static_cast<std::uint8_t>(std::min(c.c, 255))};
        return part->writeSongCell(cell);
    });
    // trk.audition: a = track, b = MIDI note (bits 0–7) | instrument (bits 8–15, as trk.note: 0 = the track's own
// (c bits 16–23, 0.3.0: the phrase — 0 plain, 1 the instrument's, k + 2 its phrase k)
    // sound), c = velocity 1–127 (0 = release): the note heard as a MIDI keyboard would play it on that track (key 60
    // = no transpose) with that instrument, so a pad entering a note also sounds it.
    r.addCommand("trk.audition", [part](const gui::UiCommand& c) {
        if (part->sh.ctx.engine == nullptr)
            return false;
        engine::notes::LiveNote n;
        n.pad = -1; // not a pad: the router takes the track as given
        n.track = static_cast<std::uint8_t>(c.a & (core::kTracks - 1));
        n.key = static_cast<std::uint8_t>(std::clamp(c.b & 0xFF, 0, 127));
        const int instrument = instrumentArg(c.b);
        n.instrument = static_cast<std::int16_t>(instrument >= 0 ? instrument : -1);
        n.velocity = static_cast<std::uint8_t>(std::clamp(c.c & 0xFF, 0, 127));
        n.slice = static_cast<std::int16_t>(((c.c >> 8) & 0xFF) - 1); // SLICE pads: that slice
        // 0.3.0: bits 16–23 = the phrase: 0 a plain note, 1 the instrument's own phrase, k + 2 its phrase k (Zxx).
        const int phrase = (c.c >> 16) & 0xFF;
        n.phrase = phrase == 0   ? engine::notes::LiveNote::kNoPhrase
                   : phrase == 1 ? engine::notes::LiveNote::kInstrumentPhrase
                                 : static_cast<std::int8_t>(std::min(phrase - 2, 15));
        n.channel = n.track;
        n.port = kAuditionPort; // apart from the MIDI ports' held notes
        return part->sh.ctx.engine->bridge().postNote(n);
    });
    r.addCommand("trk.copy", [part](const gui::UiCommand& c) {
        const auto* p = part->editedSong();
        part->songClip = p != nullptr ? domain::trk::copy(*p, part->songBlock(c)) : domain::trk::Clip {};
        if (p == nullptr) // an empty pattern not yet created: an empty clip of the block's size
        {
            const auto b = part->songBlock(c);
            part->songClip.tracks = b.track1 - b.track0 + 1;
            part->songClip.rows = b.row1 - b.row0 + 1;
        }
        return ! part->songClip.empty();
    });
    r.addCommand("trk.cut", [part](const gui::UiCommand& c) {
        const auto b = part->songBlock(c);
        const auto* p = part->editedSong();
        if (p == nullptr)
            return false;
        part->songClip = domain::trk::copy(*p, b);
        domain::trk::clearBlock(part->sh.bus(), part->editedPattern(), b);
        return ! part->songClip.empty();
    });
    r.addCommand("trk.clearBlock", [part](const gui::UiCommand& c) {
        return domain::trk::clearBlock(part->sh.bus(), part->editedPattern(), part->songBlock(c)) > 0;
    });
    // trk.paste: a = track, b = row: the clipboard's top-left there.
    r.addCommand("trk.paste", [part](const gui::UiCommand& c) {
        return domain::trk::paste(part->sh.bus(), part->editedPattern(), c.a, c.b, part->songClip);
    });
    // trk.instClear: a = instrument: the slot is emptied. (trk.instFromTrack went with P1 one pool: no track sounds.)
    // trk.insParam (fork, tracker-first M2): a = instrument, b = domain::InstrumentField, c = the value (frames,
    // 0 / 1, semitones, cents, 0–127). Positions are clamped against the loaded sample.
    // 0.10.0 A7b: b = MidiHostPort, c = the index in the view's midiHostPorts: that device, by name.
    r.addCommand("trk.insParam", [part](const gui::UiCommand& c) {
        if (c.b == static_cast<int>(domain::InstrumentField::MidiHostPort))
            return c.c >= 0 && c.c < static_cast<int>(part->hostPorts.size()) &&
                   domain::trackerSetMidiHostPort(part->sh.bus(), c.a, part->hostPorts[static_cast<std::size_t>(c.c)].name);
        if (c.b < 0 || c.b > static_cast<int>(domain::InstrumentField::MidiSendEarly)) // 0.10.0: the MIDI fields too
            return false;
        return domain::trackerSetInstrumentField(part->sh.bus(), c.a, static_cast<domain::InstrumentField>(c.b), c.c,
                                                 part->instrumentFrames(c.a));
    });
    // ---- 0.10.0: MIDI slots (design §6.5) ----
    // trk.insMidi: a = instrument, b = its OUTPUT TRACK 0–15 (out of range: the selected track): LOAD INSTRUMENT's MIDI.
    r.addCommand("trk.insMidi", [part](const gui::UiCommand& c) {
        const int track = c.b >= 0 && c.b < core::kTracks ? c.b : part->sh.track();
        const bool ok = domain::trackerLoadMidiInstrument(part->sh.bus(), c.a, track);
        if (ok && c.a >= 0 && c.a < gui::screens::TrackerView::kInstruments)
            part->latencyHits[static_cast<std::size_t>(c.a)] = gui::screens::TrackerView::MidiPlay::kNotMeasured;
        if (ok)
            part->forgetStale(part->sh.project());
        return ok;
    });
    // trk.measure: a = instrument (−1 = cancel): MEASURE (the engine's MidiMeasure; its result comes as trk.latency).
    r.addCommand("trk.measure", [part](const gui::UiCommand& c) { return part->measure(c.a); });
    // trk.latency: a = instrument, b = hits (EngineEvent::MidiLatency: 0–5, −1 refused, −2 cancelled), c = 0.1 ms.
    r.addCommand("trk.latency", [part](const gui::UiCommand& c) { return part->latency(c.a, c.b, c.c); });
    r.addFrame([part](double nowMs) { part->watchMeasure(nowMs); });
    // trk.queue (P3c JAM): a = pattern (−1 = back to the song) — starts where the playing pass ends.
    r.addCommand("trk.queue", [part](const gui::UiCommand& c) { return part->queue(c.a); });
    // trk.kitAssign (P3 JAM): a = pad 0–15, b = instrument 0–127 (−1 = the default, slot n).
    r.addCommand("trk.kitAssign", [part](const gui::UiCommand& c) {
        return domain::trackerSetKit(part->sh.bus(), c.a, c.b);
    });
    // trk.instDuplicate (P2 POOL): a = instrument, b = the slots in use (64): a copy in the next empty slot.
    r.addCommand("trk.instDuplicate", [part](const gui::UiCommand& c) {
        return domain::trackerDuplicateInstrument(part->sh.bus(), c.a, c.b > 0 ? c.b : 64) >= 0;
    });
    r.addCommand("trk.instClear", [part](const gui::UiCommand& c) {
        return domain::trackerSetInstrument(part->sh.bus(), c.a, {});
    });
    // trk.clear: a = track, b = row: the row's trigger and locks.
    r.addCommand("trk.clear", [part](const gui::UiCommand& c) {
        model::TrkCell empty;
        empty.track = static_cast<std::uint8_t>(c.a & (core::kTracks - 1));
        empty.row = static_cast<std::uint16_t>(std::clamp(c.b, 0, model::trk::kMaxRows - 1));
        return part->writeSongCell(empty);
    });
}
} // namespace app::track
