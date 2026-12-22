#include "app/SampleHost.h"

#include "app/EngineHost.h"
#include "app/MidiHost.h"
#include "core/Limits.h"
#include "deck/base/Log.h"
#include "domain/SliceEdits.h"
#include "domain/TrackerEngine.h"
#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/seq/PhrasePlayer.h"
#include "engine/seq/TrackerPlayer.h"

#include <algorithm>

namespace app
{
namespace lib = services::library;

SampleHost::SampleHost(const base::threads::ThreadMap& threads, std::filesystem::path library,
                       std::function<std::filesystem::path()> bundle)
    : library_(std::move(library)), bundle_(std::move(bundle)),
      sliceSettings_(static_cast<std::size_t>(core::kScenes * core::kTracks)),
      slicesSent_(static_cast<std::size_t>(core::kScenes * core::kTracks)),
      slicesValid_(static_cast<std::size_t>(core::kScenes * core::kTracks), false)
{
    workers_ = std::make_unique<lib::Workers>(threads);
    pool_ = std::make_unique<lib::SamplePool>(*workers_);
    lib::SampleRoots roots;
    roots.library = library_;
    tracks_ = std::make_unique<lib::TrackSamples>(*pool_, roots);
    instruments_ = std::make_unique<lib::TrackSamples>(*pool_, roots); // fork (tracker)
    instrumentPaths_.assign(static_cast<std::size_t>(model::kTrackerInstruments), std::string {});
    phrasesSent_.assign(static_cast<std::size_t>(model::kTrackerInstruments), model::Phrase {0, 0, false, 0, {}, {}});
    phraseAllSent_.assign(static_cast<std::size_t>(model::kTrackerInstruments * model::kPhrasesPerInstrument),
                          model::Phrase {0, 0, false, 0, {}, {}});
    poolSent_.assign(static_cast<std::size_t>(model::kTrackerInstruments), engine::voice::PoolSettings {});
    poolWant_.assign(static_cast<std::size_t>(model::kTrackerInstruments), engine::voice::PoolSettings {});
    instrumentSlices_.assign(static_cast<std::size_t>(model::kTrackerInstruments), model::SliceSettings {});
    hostPorts_.assign(static_cast<std::size_t>(model::kTrackerInstruments), std::string {});
    pool_->onReplaced = [t = tracks_.get(), i = instruments_.get()](const dsp::SampleBuffer* o, const dsp::SampleBuffer* n)
    {
        t->replace(o, n);
        i->replace(o, n);
    };
    browser_ = std::make_unique<lib::SampleLibrary>(*workers_);
    if (! library_.empty())
        if (auto r = browser_->setRoot(library_); ! r)
            DECK_LOG_WARN("samples", "library %s: %s", library_.string().c_str(), r.error().message.c_str());
    preview_ = std::make_unique<lib::PreviewService>(*pool_, *workers_, core::kEngineRate);
}

SampleHost::~SampleHost()
{
    detach();
    preview_.reset(); // its own buffers, before the pool
    tracks_.reset(); // the slots' references back to the pool, then the pool frees what nobody holds
    instruments_.reset();
    pool_.reset();
    workers_.reset();
}

void SampleHost::attach(EngineHost& engine)
{
    engine_ = &engine;
    tracks_->onInstalled = [this](core::SceneIndex s, core::TrackIndex t, const dsp::SampleBuffer* buffer)
    {
        if (engine_ != nullptr && ! engine_->bridge().installSample(s.value(), t.value(), buffer))
            DECK_LOG_WARN("samples", "scene %d track %d: the engine's queue is full, the sample waits for a re-sync",
                         s.value() + 1, t.value() + 1);
        installSlices(s.value(), t.value()); // the table follows the new frame count
    };
    instruments_->onInstalled = [this](core::SceneIndex s, core::TrackIndex t, const dsp::SampleBuffer* buffer)
    {
        const int index = s.value() * core::kTracks + t.value();
        if (engine_ != nullptr && ! engine_->bridge().installPoolSample(index, buffer))
            DECK_LOG_WARN("samples", "instrument %02X: the engine's queue is full, the sample waits for a re-sync", index);
        sendPoolSettings(index); // its slice table follows the new frame count
    };
    preview_->onPlay = [this](const dsp::SampleBuffer* b) {
        return engine_ != nullptr && engine_->bridge().installPreview(b);
    };
    engine.sync().setSampleHook(
        [this](const model::Project& p, int scene, int track)
        {
            auto roots = tracks_->roots();
            roots.bundle = bundle_ ? bundle_() : std::filesystem::path {};
            tracks_->setRoots(std::move(roots));
            tracks_->sync(p, core::SceneIndex(scene), core::TrackIndex(track), core::kEngineRate,
                          [](core::SceneIndex s, core::TrackIndex t, base::Result<lib::SampleHandle> r,
                             const lib::LoadInfo&)
                          {
                              if (! r)
                                  DECK_LOG_WARN("samples", "scene %d track %d: %s", s.value() + 1, t.value() + 1,
                                               r.error().message.c_str());
                          });
            const auto at = static_cast<std::size_t>((scene & (core::kScenes - 1)) * core::kTracks +
                                                     (track & (core::kTracks - 1)));
            sliceSettings_[at] = p.scenes[static_cast<std::size_t>(scene & (core::kScenes - 1))]
                                     .tracks[static_cast<std::size_t>(track & (core::kTracks - 1))]
                                     .slices;
            installSlices(scene, track);
            // Fork (tracker): the pool once per sync — every instrument change is a project-scope Sample change, which
            // calls this hook for every scene × track (256 times); (0, 0) is always one of them (a project open too).
            if (scene == 0 && track == 0)
                syncInstruments(p);
        });
}

// Fork: one phrase as the engine's PhraseImage (scene 0 = the instrument's playing phrase, k + 1 = its phrase k),
// sent only when it differs from `sent`.
bool SampleHost::sendPhrase(int i, int scene, const model::Phrase* ph, model::Phrase& sent)
{
    const model::Phrase none {0, 0, false, 0, {}, {}};
    if ((ph != nullptr ? *ph : none) == sent)
        return true;
    auto img = ph != nullptr ? domain::trk::phraseImage(*ph) : nullptr;
    const bool ok = img != nullptr
                        ? engine_->bridge().install(engine::bridge::InstallKind::Phrase, scene, i, std::move(img))
                        : engine_->bridge().installRaw(engine::bridge::InstallKind::Phrase, scene, i, nullptr, nullptr);
    if (ok)
        sent = ph != nullptr ? *ph : none;
    else
        DECK_LOG_WARN("samples", "instrument %02X: the engine's queue is full, its phrase waits for a re-sync", i);
    return ok;
}

void SampleHost::syncInstruments(const model::Project& project)
{
    // Phrases (fork): each instrument's playing phrase as the engine's PhraseImage, sent when it changed.
    if (engine_ != nullptr)
        for (int i = 0; i < model::kTrackerInstruments; ++i)
        {
            sendPhrase(i, 0, domain::trk::enginePhrase(project, i, 0), phrasesSent_[static_cast<std::size_t>(i)]);
            // Fork 0.3.0 (Zxx): every phrase of the instrument, Z01–Z16 (scene k + 1 = phrase k).
            for (int k = 0; k < model::kPhrasesPerInstrument; ++k)
                sendPhrase(i, k + 1, domain::trk::enginePhrase(project, i, k + 1),
                           phraseAllSent_[static_cast<std::size_t>(i * model::kPhrasesPerInstrument + k)]);
        }
    // Playback settings (fork; P1 one pool: freesp16's playback / envelope / slices), sent when changed.
    for (int i = 0; i < model::kTrackerInstruments; ++i)
    {
        const bool has = i < static_cast<int>(project.instruments.size());
        poolWant_[static_cast<std::size_t>(i)] = domain::trk::poolSettingsOf(
            project, i,
            engine_ != nullptr ? engine_->engine().fx().types(::fx::SlotKind::Insert)
                               : std::span<const ::fx::EffectDescriptor* const> {});
        instrumentSlices_[static_cast<std::size_t>(i)] =
            has ? project.instruments[static_cast<std::size_t>(i)].slices : model::SliceSettings {};
        const auto* midi = has ? &project.instruments[static_cast<std::size_t>(i)].midi : nullptr;
        hostPorts_[static_cast<std::size_t>(i)] =
            midi != nullptr && midi->enabled && midi->port == model::MidiPortSel::Host ? midi->hostPort : std::string {};
        sendPoolSettings(i);
    }
    auto roots = tracks_->roots(); // the same $Lib / $Bundle / $Ext as the tracks
    instruments_->setRoots(std::move(roots));
    const int n = std::min(static_cast<int>(project.instruments.size()), model::kTrackerInstruments);
    for (int i = 0; i < model::kTrackerInstruments; ++i)
    {
        const core::SceneIndex s(i / core::kTracks);
        const core::TrackIndex t(i % core::kTracks);
        const model::SampleRef* ref =
            i < n && ! project.instruments[static_cast<std::size_t>(i)].sample().empty()
                ? project.sample(project.instruments[static_cast<std::size_t>(i)].sample())
                : nullptr;
        const std::string want = ref != nullptr ? ref->path : std::string {};
        auto& asked = instrumentPaths_[static_cast<std::size_t>(i)];
        if (want == asked)
            continue; // loaded, on its way, or failed (a new choice asks again)
        asked = want;
        if (want.empty())
        {
            instruments_->clear(s, t);
            continue;
        }
        instruments_->load(s, t, want, core::kEngineRate,
                           [i](core::SceneIndex, core::TrackIndex, base::Result<lib::SampleHandle> r, const lib::LoadInfo&)
                           {
                               if (! r)
                                   DECK_LOG_WARN("samples", "instrument %02X: %s", i, r.error().message.c_str());
                           });
    }
}

bool SampleHost::sendPoolSettings(int i)
{
    if (engine_ == nullptr || i < 0 || i >= model::kTrackerInstruments)
        return true;
    const auto at = static_cast<std::size_t>(i);
    const auto* buffer = instruments_->current(core::SceneIndex(i / core::kTracks), core::TrackIndex(i % core::kTracks));
    auto want = poolWant_[at];
    if (buffer != nullptr)
        domain::trk::addSlices(want, instrumentSlices_[at], buffer->frames);
    if (want.midi.on && ! hostPorts_[at].empty()) // A7b: where its port name is attached now (0 = nowhere)
        want.midi.hostMask = midi_ != nullptr ? midi_->hostPortMask(hostPorts_[at]) : 0u;
    auto& sent = poolSent_[at];
    if (want == sent)
        return true;
    if (engine_->bridge().install(engine::bridge::InstallKind::PoolSettings, 0, i,
                                  std::make_unique<engine::voice::PoolSettings>(want)))
    {
        sent = want;
        return true;
    }
    DECK_LOG_WARN("samples", "instrument %02X: the engine's queue is full, its settings wait for a re-sync", i);
    return false;
}

void SampleHost::installSlices(int scene, int track)
{
    if (engine_ == nullptr)
        return;
    scene &= core::kScenes - 1;
    track &= core::kTracks - 1;
    const auto at = static_cast<std::size_t>(scene * core::kTracks + track);
    const auto* buffer = tracks_->current(core::SceneIndex(scene), core::TrackIndex(track));
    const auto table = domain::slice::buildTable(sliceSettings_[at], buffer != nullptr ? buffer->frames : 0);
    if (slicesValid_[at] && slicesSent_[at].slices == table.slices && slicesSent_[at].window == table.window &&
        slicesSent_[at].frames == table.frames && slicesSent_[at].points == table.points)
        return;
    if (! engine_->bridge().install(engine::bridge::InstallKind::SliceMap, scene, track,
                                    std::make_unique<model::slice::SliceTable>(table)))
    {
        slicesValid_[at] = false; // the next sync posts it again
        return;
    }
    slicesSent_[at] = table;
    slicesValid_[at] = true;
}

void SampleHost::detach()
{
    std::fill(slicesValid_.begin(), slicesValid_.end(), false); // another engine starts without tables
    if (engine_ != nullptr)
        engine_->sync().setSampleHook({});
    if (tracks_)
        tracks_->onInstalled = {};
    if (instruments_)
        instruments_->onInstalled = {};
    if (preview_)
    {
        preview_->stop();
        preview_->onPlay = {};
    }
    engine_ = nullptr;
}

bool SampleHost::setVolumes(std::vector<lib::Location> volumes, const model::Project* project)
{
    if (! browser_->setRemovable(std::move(volumes)))
        return false;
    auto roots = browser_->roots();
    roots.bundle = tracks_->roots().bundle;
    tracks_->setRoots(std::move(roots));
    std::string names;
    for (const auto& l : browser_->locations())
        names += (names.empty() ? "" : ", ") + l.alias + " = " + l.root.string();
    DECK_LOG_INFO("samples", "locations: %s", names.c_str());
    if (project != nullptr)
        tracks_->retryFailed(*project, core::kEngineRate);
    return true;
}

void SampleHost::frame()
{
    workers_->pump();
    preview_->tick();
    pool_->collect();
    if (midi_ != nullptr && midi_->portsGeneration() != midiPortsSeen_) // A7b: a port came or went
    {
        bool sent = true;
        for (int i = 0; i < model::kTrackerInstruments; ++i)
            if (! hostPorts_[static_cast<std::size_t>(i)].empty())
                sent = sendPoolSettings(i) && sent;
        if (sent) // a full queue: every slot again next frame (the ones sent compare equal and are skipped)
            midiPortsSeen_ = midi_->portsGeneration();
    }
}

void SampleHost::setMidiPorts(const MidiHost* midi)
{
    midi_ = midi;
    midiPortsSeen_ = ~std::uint64_t {0}; // resolve again at the next frame
}
} // namespace app
