// Offline render (REN-001…021; v1 services/render ported onto the v2 engine): a private Engine, its bridge and its own
// EngineSync are fed a copy of the project, the tracker song (engine::seq::buildSong) and the instrument pool
// (domain/TrackerEngine: phrases, settings, slice tables, the document's decoded samples, pool plug-ins), then run block
// by block as fast as the caller lets them — the live engine's code, never a device, nothing shared with the live audio
// thread. Fork, tracker: it renders the tracker song as playback sounds, not the old step sequencer.
//
//   Span   SONG     the order list once from position 0 to its end (no ARRANGER loop, no wrap; an empty order list
//                   = the edited pattern once)
//          PATTERN  the edited pattern × repeats
//   Source MIX      everything, with the send / master FX
//          TRACK    the same with only that track audible, through its insert FX, without the send / master FX
//                   (the other tracks muted, its send at 0, the bus slots off: what a direct output carries)
// Length: the song's rows at its LPB and the tempo.
//
// Remainder (REN-002): CUT = the nominal length; LEAVE = the song's end releases every track (an OFF on each, as in the
// song: nothing new starts, notes and FX ring out) and the output runs on until its last 50 ms peak below −90 dBFS (at most 10 s), trimmed after the last sample above it;
// WRAP = that tail added onto the start, length nominal (a loop that continues seamlessly).
//
// CLAP plug-ins (Plugins): the job's own instances of every pool PLUGIN instrument (a stem: those on its track) and
// PLUGIN FX slot's effect of the current scene (the tracks' FX1 / FX2, SEND, MASTER; a stem: its track's inserts), from
// the states the job's copy names (app/PluginHost::forRender: the live ones as the user hears them), hosted on the
// private engine by plugin::host::OfflinePlugins, their main-thread work done between blocks, all released once the job
// ends or is cancelled. One that cannot be loaded renders as missing, as live (Rendered::missing, and the log, say
// which).
//
// Message thread: step() runs a bounded number of blocks so a UI frame stays responsive (the RENDER screen's
// progress); deterministic for a given project, samples and job. The thread that constructs the render and steps it
// is its plug-ins' main thread and, inside the engine's blocks (marked real-time), their audio thread.
#pragma once

#include "deck/base/Result.h"
#include "model/Project.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace edit
{
class CommandBus;
}
namespace dsp
{
struct SampleBuffer;
}
namespace plugin::clap
{
class DsoRegistry;
}
namespace plugin::host
{
struct PluginRef;
}

namespace domain::render
{
enum class Source : std::uint8_t
{
    Mix,
    Track
};
enum class Span : std::uint8_t
{
    Song,
    Pattern
};
enum class Remainder : std::uint8_t
{
    Cut,
    Wrap,
    Leave
};

struct Job
{
    Source source = Source::Mix;
    Span span = Span::Song;
    int pattern = 0; // the edited pattern (tracker.pattern, 0-based): PATTERN, and SONG with an empty order list
    int track = 0;   // TRACK: 0-based
    int repeats = 1; // PATTERN: passes of the pattern
    Remainder remainder = Remainder::Cut;
    int bitDepth = 24;      // 16 / 24 / 32 (= 32-bit float)
    bool normalize = false; // REN-010: peak to −1 dBFS
};

// The song the job plays (the order list as SongImage plays it: no ARRANGER loop).
model::TrackerSong songOf(const model::Project&, const Job&);

struct Rendered
{
    std::vector<float> left, right;
    double sampleRate = 44100.0;
    std::int64_t nominalFrames = 0;
    double sixteenths = 0; // the musical length (bars = sixteenths / 16)
    double bpm = 0;        // REN-021: from the bars and the nominal length
    bool cancelled = false;
    std::vector<std::string> missing; // plug-ins rendered as missing: "<where> <plug-in id>: <why>"
};

// The decoded buffer pool instrument `instrument` plays, null = none (SampleHost::instruments().current).
using SampleLookup = std::function<const dsp::SampleBuffer*(int instrument)>;

// What the render needs to host the job's CLAP plug-ins (app/PluginHost::forRender). Without a registry every PLUGIN
// slot renders as missing: a PLUGIN instrument silent, an insert or MASTER slot passing its input, a SEND slot silent. The
// lookups are called while the render is constructed, never later.
struct Plugins
{
    plugin::clap::DsoRegistry* registry = nullptr; // the live host's (one init per library); outlives the render
    std::function<base::Result<std::string>(const plugin::host::PluginRef&)> binary;       // the file to load
    std::function<base::Result<std::vector<std::byte>>(const std::string& stateId)> state; // a state's bytes
};

class OfflineRender
{
public:
    static constexpr double kMaxTailSeconds = 10.0;

    OfflineRender(const model::Project&, const Job&, const SampleLookup& samples, const Plugins& plugins = {});
    ~OfflineRender();
    OfflineRender(const OfflineRender&) = delete;
    OfflineRender& operator= (const OfflineRender&) = delete;

    // Runs up to `blocks` engine blocks; false once the render is complete (or cancelled): the engine and its plug-ins
    // are released then.
    bool step(int blocks);
    void cancel() noexcept { cancelled_ = true; }
    bool done() const noexcept { return done_; }
    float fraction() const noexcept;
    // The result (once done()).
    Rendered take();

private:
    struct Rig;
    void hostPlugins(const Plugins& plugins);
    void finish();

    std::unique_ptr<Rig> rig_;
    Job job_;
    Rendered out_;
    std::int64_t nominal_ = 0; // 0 = nothing to play (done at once)
    std::int64_t frames_ = 0, tailFrames_ = 0;
    bool started_ = false, done_ = false, cancelled_ = false;
    int settle_ = 0;
};

// Encodes the render as RIFF WAVE (16 / 24-bit PCM or 32-bit float; stereo) after normalising it when asked; `peakDb`
// is the written file's peak. Pure.
std::vector<std::byte> encodeWav(const Rendered&, int bitDepth, bool normalize, double& peakDb);
// Writes the file through the store's atomic single-file writer.
base::Result<void> writeWav(const std::filesystem::path& file, const Rendered&, int bitDepth, bool normalize, double& peakDb);
// REN-003 names in `dir`: "<project>_SONG_<n>.wav" / "<project>_PAT03_<n>.wav" (the pattern as TRACKER numbers it),
// stems add "_T<track>" (1-based); n = the first free number from 1.
std::filesystem::path fileFor(const std::filesystem::path& dir, std::string_view project, const Job&);

// REN-004 TO POOL (fork, tracker): the empty pool slots (01–64, 0-based) a rendered file may go to, in order.
std::vector<int> freeSlots(const model::Project&);
// The files into the first free slots in order (each a fresh sample instrument; the project's sample pool gains them,
// an id it already lists is reused), one undo step "RENDER TO POOL". False (nothing changed) when `refs` is empty or
// there are fewer free slots than refs.
bool placeInPool(edit::CommandBus&, const std::vector<model::SampleRef>& refs);
} // namespace domain::render
