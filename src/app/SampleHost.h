// The samples in the application (plan §8, LIB-012/013): the library's workers, sample pool and per-track slots, wired
// between the model and the engine. domain::EngineSync's sample hook asks for a (scene, track) whenever the model's
// choice may have changed (a project open, a track's sample, a scene copy); TrackSamples loads it on a worker and, on
// the message thread, the new buffer goes to EngineBridge::installSample (the engine takes its own reference; the old
// buffer plays until then). Roots: $Lib = the data root (its Samples/, Recordings/, RenderedAudio/), $Bundle = the open project's bundle (asked for per sync).
//
// The engine's slice maps follow too (SLC-003/004/010): a track's slice table is built from its slice settings
// (cached at each sync) and the frame count of the buffer it plays, and installed when either changes.
//
// Lifetime: create before the EngineHost and destroy after it (the pool must outlive the engine's references);
// detach() before the engine goes. Message thread only.
#pragma once

#include "engine/voice/PoolSettings.h"
#include "model/SliceTable.h"
#include "model/Track.h"
#include "services/library/PreviewService.h"
#include "services/library/SampleLibrary.h"
#include "services/library/SamplePool.h"
#include "services/library/TrackSamples.h"
#include "services/library/Workers.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

namespace app
{
class EngineHost;
class MidiHost;

class SampleHost
{
public:
    SampleHost(const base::threads::ThreadMap& threads, std::filesystem::path library,
               std::function<std::filesystem::path()> bundle);
    ~SampleHost();
    SampleHost(const SampleHost&) = delete;
    SampleHost& operator= (const SampleHost&) = delete;

    // Installs loaded buffers into this engine and becomes its sync's sample hook.
    void attach(EngineHost& engine);
    void detach(); // before the engine goes: nothing reaches it any more
    // Once per UI frame: completed loads are delivered (and installed), unreferenced buffers beyond the cache freed.
    void frame();
    // The platform's volumes as BROWSE locations and sample roots (app/SampleVolumes: the internal disk, sticks).
    // When the list changed, the project's tracks whose sample was missing are loaded again. True when it changed.
    bool setVolumes(std::vector<services::library::Location> volumes, const model::Project* project);

    services::library::TrackSamples& tracks() noexcept { return *tracks_; }
    // Fork (tracker): the project's instrument pool (model::Project::instruments) loaded into the engine's pool
    // (EngineBridge::installPoolSample). A second TrackSamples whose slot (scene i / 16, track i % 16) is instrument i.
    // Loads what changed, clears what went; cheap when nothing did. Called on every sample sync and after edits.
    void syncInstruments(const model::Project& project);
    services::library::TrackSamples& instruments() noexcept { return *instruments_; }
    // Fork (0.10.0 A7b): the MIDI ports a MIDI slot on a host port (PORT = a USB-A / desktop device by name) is
    // resolved against — its PoolSettings' hostMask = midi->hostPortMask(name); frame() resolves again (and sends
    // what changed) when the port list changed. Null (the default, or before the MidiHost goes) = never connected.
    void setMidiPorts(const MidiHost* midi);
    services::library::SamplePool& pool() noexcept { return *pool_; }
    services::library::Workers& workers() noexcept { return *workers_; }
    // BROWSE: the library tree ($Lib = the data root) and the preview feed (installed into the attached engine's
    // preview voice).
    services::library::SampleLibrary& library() noexcept { return *browser_; }
    services::library::PreviewService& preview() noexcept { return *preview_; }

private:
    void installSlices(int scene, int track);
    bool sendPoolSettings(int instrument); // fork: poolWant_ with its slice table for the loaded sample, if changed
                                           // (false = the engine's queue was full: not sent)

    std::filesystem::path library_;
    std::function<std::filesystem::path()> bundle_;
    std::unique_ptr<services::library::Workers> workers_;
    std::unique_ptr<services::library::SamplePool> pool_;
    std::unique_ptr<services::library::TrackSamples> tracks_;
    std::unique_ptr<services::library::TrackSamples> instruments_; // fork (tracker)
    std::vector<std::string> instrumentPaths_; // fork: the path last asked for per instrument (a sync asks once)
    std::vector<model::Phrase> phrasesSent_; // fork: the phrase last installed per instrument (lines 0 = none)
    std::vector<model::Phrase> phraseAllSent_; // fork 0.3.0 (Zxx): every phrase, instrument × 16 + k (lines 0 = none)
    bool sendPhrase(int instrument, int scene, const model::Phrase* phrase, model::Phrase& sent);
    std::vector<engine::voice::PoolSettings> poolSent_; // fork, tracker-first M2: the settings last installed
    // P1 one pool: per instrument, its settings (as the last sync saw them, no slice table) and its slice settings,
    // so a sample that finishes loading gets the table for its length.
    std::vector<engine::voice::PoolSettings> poolWant_;
    std::vector<model::SliceSettings> instrumentSlices_;
    std::vector<std::string> hostPorts_; // A7b: per instrument, its MIDI host port's name ("" = none)
    const MidiHost* midi_ = nullptr;
    std::uint64_t midiPortsSeen_ = ~std::uint64_t {0};
    std::unique_ptr<services::library::SampleLibrary> browser_;
    std::unique_ptr<services::library::PreviewService> preview_;
    EngineHost* engine_ = nullptr;
    // Per scene × track (scene · kTracks + track): the slice settings of the last sync and the table last installed.
    std::vector<model::SliceSettings> sliceSettings_;
    std::vector<model::slice::SliceTable> slicesSent_;
    std::vector<bool> slicesValid_;
};
} // namespace app
