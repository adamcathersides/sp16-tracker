#include "domain/Render.h"

#include "deck/base/Log.h"
#include "deck/base/rt/RealtimeContract.h"
#include "domain/EngineSync.h"
#include "domain/FxEdits.h"
#include "domain/TrackerEdits.h"
#include "domain/TrackerEngine.h"
#include "domain/TrackerSong.h"
#include "edit/CommandBus.h"
#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/seq/TrackerPlayer.h"
#include "plugin/host/OfflinePlugins.h"
#include "plugin/host/PluginRef.h"
#include "services/library/Locations.h"
#include "services/store/AtomicWriter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <system_error>

namespace domain::render
{
namespace
{
using engine::Engine;
namespace eb = engine::bridge;

std::size_t at(int i) noexcept { return static_cast<std::size_t>(i); }

constexpr float kSilence = 3.1622776e-5f; // −90 dBFS
constexpr double kNormalizeTarget = 0.8912509381337456; // −1 dBFS (REN-011)
constexpr int kSettleBlocks = 16; // the project's messages (≤ 512 a block) and sample swaps are in before PLAY
constexpr double kMinBpm = 20.0;  // a scene BPM below it is none (the project's tempo)
constexpr int kAttempts = 64;     // a message sent again after a stopped block while the queue is full
constexpr int kPoolSlots = 64;    // the slots STEP × BAR reach (01–64): TO POOL fills them

// The tempo the song plays at: the current scene's BPM, else the project's.
double tempoOf(const model::Project& p) noexcept
{
    const auto& s = p.scenes[at(p.settings.currentScene & (core::kScenes - 1))];
    return s.bpm && *s.bpm >= kMinBpm ? *s.bpm : p.settings.tempo;
}

std::int64_t framesOf(double sixteenths, double bpm, double rate) noexcept
{
    return static_cast<std::int64_t>(std::llround(sixteenths * 15.0 / std::max(bpm, 1.0) * rate)); // 1/16 = 15/bpm s
}

// The project as the job hears it.
std::unique_ptr<model::Project> prepared(const model::Project& source, const Job& job)
{
    auto p = std::make_unique<model::Project>(source);
    const int s = p->settings.currentScene & (core::kScenes - 1);
    p->settings.currentScene = s;
    p->settings.playArrangement = false;
    p->settings.tempo = tempoOf(source); // the scene's BPM from the first block on
    if (job.source == Source::Track)
    {
        auto& scene = p->scenes[at(s)];
        const int keep = job.track & (core::kTracks - 1);
        for (int t = 0; t < core::kTracks; ++t)
        {
            auto& tr = scene.tracks[at(t)];
            tr.solo = false;
            tr.mute = t != keep;
            if (t == keep)
                tr.send.amount = 0; // no send FX on a direct output
        }
        scene.sendFx.type = model::EffectType::Off;
        scene.masterFx.type = model::EffectType::Off;
    }
    return p;
}

void put16(std::vector<std::byte>& b, std::uint32_t v)
{
    b.push_back(static_cast<std::byte>(v & 0xFFu));
    b.push_back(static_cast<std::byte>((v >> 8) & 0xFFu));
}
void put32(std::vector<std::byte>& b, std::uint32_t v)
{
    put16(b, v & 0xFFFFu);
    put16(b, v >> 16);
}
void tag(std::vector<std::byte>& b, const char (&t)[5])
{
    for (int i = 0; i < 4; ++i) // lint-ok: a RIFF tag has four characters
        b.push_back(static_cast<std::byte>(t[i]));
}

// LEAVE / WRAP: the song's end releases every track (an OFF row, as a song OFF: one-shots and envelopes ring out, FX
// tails too), then empty rows for the longest tail, so it never starts again (a STOP would choke the tracks).
void addTail(engine::seq::SongImage& image, double bpm)
{
    for (int t = 0; t < core::kTracks; ++t)
    {
        engine::seq::SongEvent off;
        off.row = image.totalRows;
        off.track = static_cast<std::uint8_t>(t);
        off.note = model::trk::kNoteOff;
        image.events.push_back(off);
    }
    const double rowsPerSecond = std::max(bpm, 1.0) / 60.0 * std::max(image.lpb, 1);
    image.totalRows += static_cast<std::int32_t>(std::ceil((OfflineRender::kMaxTailSeconds + 1.0) * rowsPerSecond)) + 1;
    image.finish(); // the lock sets again (the vectors grew)
}

// Where a plug-in sits, as the render's report names it (1-based).
std::string placeOf(int track, int fxSlot)
{
    static constexpr const char* kSlots[] = {"FX1", "FX2", "SEND FX", "MASTER FX"};
    const int k = std::clamp(fxSlot, 0, 3);
    return k < 2 ? "track " + std::to_string(track + 1) + " " + kSlots[k] : std::string(kSlots[k]);
}
} // namespace

model::TrackerSong songOf(const model::Project& p, const Job& job)
{
    if (job.span == Span::Pattern)
        return trk::songOfPattern(p.song, job.pattern, std::max(job.repeats, 1));
    if (p.song.order.empty()) // no order list yet: the edited pattern, as playback loops it
        return trk::songOfPattern(p.song, job.pattern);
    auto song = p.song;
    song.loopStart = song.loopEnd = -1; // once to the end
    return song;
}

struct OfflineRender::Rig
{
    std::unique_ptr<Engine> engine;
    std::unique_ptr<eb::EngineBridge> bridge;
    std::unique_ptr<EngineSync> sync;
    std::unique_ptr<plugin::host::OfflinePlugins> plugins; // the job's CLAP instances (null = none hosted)
    std::unique_ptr<model::Project> project;
    std::vector<std::vector<float>> bufs;
    std::array<float*, Engine::kOutputs> out {};
    std::array<const float*, Engine::kInputs> in {};
    std::vector<float> silence;
    std::uint64_t blocks = 0;

    ~Rig()
    {
        sync.reset();
        bridge.reset();  // the engine is not running: frees what it holds (its plug-in references too)
        plugins.reset(); // the last references: each instance is stopped (if processing), deactivated, destroyed here
        engine.reset();
    }

    void block()
    {
        engine::AudioIO io;
        io.in = in.data();
        io.numIn = Engine::kInputs;
        io.out = out.data();
        io.numOut = Engine::kOutputs;
        io.frames = engine::kBlockFrames;
        {
            base::rt::ScopedRealtimeThread rt; // the plug-ins' audio thread for this block (offline: they may allocate)
            engine->process(io);
        }
        ++blocks;
        if (plugins) // between blocks: their main-thread work, on the render's clock
            plugins->idle(static_cast<std::uint32_t>(static_cast<double>(blocks * engine::kBlockFrames) * 1000.0 /
                                                     engine->sampleRate()));
    }
    // The bridge's queue is full: a stopped block takes its messages (nothing is recorded before PLAY).
    void drain()
    {
        block();
        bridge->collect();
    }
};

OfflineRender::OfflineRender(const model::Project& project, const Job& job, const SampleLookup& samples,
                             const Plugins& plugins)
    : rig_(std::make_unique<Rig>()), job_(job)
{
    auto& r = *rig_;
    r.project = prepared(project, job);
    r.engine = std::make_unique<Engine>();
    r.engine->prepare(engine::EngineConfig {});
    r.bridge = std::make_unique<eb::EngineBridge>(*r.engine);
    r.sync = std::make_unique<EngineSync>(*r.bridge, r.engine->fx());
    r.bufs.assign(Engine::kOutputs, std::vector<float>(engine::kBlockFrames, 0.0f));
    for (int c = 0; c < Engine::kOutputs; ++c)
        r.out[at(c)] = r.bufs[at(c)].data();
    r.silence.assign(engine::kBlockFrames, 0.0f);
    for (auto& i : r.in)
        i = r.silence.data();
    const auto& p = *r.project;
    r.sync->installProject(p); // the mixer, the tracks' FX, the tempo (tracks have no sound of their own)
    // The instrument pool and the song, as the live app sends them (app/SampleHost, app/views/track/Tracker.cpp).
    if (! trk::installPool(*r.bridge, p, samples, r.engine->fx().types(::fx::SlotKind::Insert), [&r] { r.drain(); }))
        DECK_LOG_WARN("render", "the engine's queue stayed full: part of the instrument pool is missing");
    for (int k = 0; k < 2; ++k) // lint-ok: room in the queue for the plug-ins' installs
        r.drain();
    hostPlugins(plugins);
    const auto played = songOf(p, job);
    double rows = 0, lpb = 1;
    bool installed = false;
    for (int k = 0; k < kAttempts && ! installed; ++k)
    {
        if (k > 0)
            r.drain();
        auto image = engine::seq::buildSong(played); // a full queue frees the one it refused
        rows = static_cast<double>(image->totalRows);
        lpb = static_cast<double>(std::max(image->lpb, 1));
        if (job.remainder != Remainder::Cut)
            addTail(*image, p.settings.tempo);
        installed = r.bridge->install(eb::InstallKind::Song, 0, 0, std::move(image));
    }
    if (! installed)
        DECK_LOG_WARN("render", "the engine's queue stayed full: the song is missing");

    out_.sampleRate = r.engine->sampleRate();
    out_.sixteenths = rows * 4.0 / lpb; // the song's rows at its LPB (four sixteenths a beat)
    nominal_ = framesOf(out_.sixteenths, p.settings.tempo, out_.sampleRate);
}

OfflineRender::~OfflineRender() = default;

void OfflineRender::hostPlugins(const Plugins& with)
{
    auto& r = *rig_;
    const auto& p = *r.project;
    if (with.registry != nullptr)
        r.plugins = std::make_unique<plugin::host::OfflinePlugins>(*with.registry, *r.bridge, r.engine->sampleRate());
    const int keep = job_.source == Source::Track ? (job_.track & (core::kTracks - 1)) : -1; // a stem: its track only
    // A slot's state: a state that cannot be read leaves the plug-in its defaults, as the live host does.
    const auto stateOf = [&](const plugin::host::PluginRef& ref, const std::string& where) {
        std::vector<std::byte> bytes;
        if (ref.stateFile.empty())
            return bytes;
        auto st = with.state ? with.state(ref.stateFile)
                             : base::Result<std::vector<std::byte>>::failure("The plug-in state is missing");
        if (st)
            bytes = std::move(st.value());
        else
            DECK_LOG_WARN("render", "%s %s: %s (%s): defaults", where.c_str(), ref.pluginId.c_str(),
                         st.error().message.c_str(), ref.stateFile.c_str());
        return bytes;
    };
    // One slot: its binary, its state, then `add`; one that cannot be hosted is reported.
    const auto host = [&](const plugin::host::PluginRef& ref, const std::string& where, const auto& add) {
        base::Result<void> added = base::Result<void>::failure("Plug-ins are not available here");
        if (r.plugins != nullptr)
        {
            auto path = with.binary ? with.binary(ref)
                                    : base::Result<std::string>::failure("The plug-in is not installed", ref.pluginId);
            added = path ? add(path.value(), stateOf(ref, where)) : base::Result<void>(path.error());
        }
        if (added)
            return;
        out_.missing.push_back(where + " " + ref.pluginId + ": " + added.error().message);
        DECK_LOG_WARN("render", "%s: rendered as missing", out_.missing.back().c_str());
    };
    // The pool's PLUGIN instruments (a stem: those heard on its track, their OUTPUT TRACK).
    const int n = std::min(static_cast<int>(p.instruments.size()), model::kTrackerInstruments);
    for (int i = 0; i < n; ++i)
    {
        const auto& inst = p.instruments[at(i)];
        if (! inst.isPlugin() || (keep >= 0 && std::clamp(inst.outputTrack, 0, core::kTracks - 1) != keep))
            continue;
        plugin::host::PluginRef ref;
        ref.pluginId = inst.plugin.id;
        ref.stateFile = inst.plugin.state;
        ref.presetRef = inst.plugin.preset;
        ref.bypass = inst.plugin.bypass;
        char where[24];
        std::snprintf(where, sizeof where, "instrument %02d", i + 1);
        host(ref, where, [&](const std::string& path, const std::vector<std::byte>& state) {
            return r.plugins->addPoolInstrument(i, path, ref.pluginId, state, ref.bypass, ref.presetRef);
        });
    }
    // The current scene's PLUGIN FX: the tracks' FX1 / FX2, SEND, MASTER (a stem: its inserts; SEND / MASTER are off).
    const int s = p.settings.currentScene & (core::kScenes - 1);
    for (int e = 0; e < engine::fxbank::kFxSlots; ++e)
    {
        int slot = 0, track = 0;
        fxSlotOfEngine(e, slot, track);
        const auto& fx = fxSlotOf(p, slot, s, track);
        if (fx.type != model::EffectType::Plugin || fx.plugin.id.empty() || (keep >= 0 && (slot > 1 || track != keep)))
            continue;
        plugin::host::PluginRef ref;
        ref.pluginId = fx.plugin.id;
        ref.pathHint = fx.plugin.path;
        ref.stateFile = fx.plugin.state;
        ref.presetRef = fx.plugin.preset;
        host(ref, placeOf(track, slot), [&](const std::string& path, const std::vector<std::byte>& state) {
            return r.plugins->addEffect(s, e, path, ref.pluginId, state, ref.presetRef);
        });
    }
}

bool OfflineRender::step(int blocks)
{
    if (done_ || ! rig_)
        return false;
    auto& r = *rig_;
    for (int k = 0; k < blocks && ! done_; ++k)
    {
        if (cancelled_)
        {
            out_.cancelled = true;
            done_ = true;
            break;
        }
        if (nominal_ <= 0) // nothing to play: an empty file
        {
            finish();
            break;
        }
        if (settle_ < kSettleBlocks)
        {
            r.block(); // stopped: the messages and sample swaps land, nothing is recorded
            r.bridge->collect();
            if (++settle_ == kSettleBlocks)
                r.bridge->transport(engine::TransportCmd::Play);
            continue;
        }
        r.block();
        if ((frames_ / engine::kBlockFrames) % 16 == 0) // lint-ok: collect every 16 blocks, not a count
            r.bridge->collect();
        const auto& l = r.bufs[at(2 * static_cast<int>(engine::OutPort::Main))];
        const auto& rr = r.bufs[at(2 * static_cast<int>(engine::OutPort::Main) + 1)];
        out_.left.insert(out_.left.end(), l.begin(), l.end());
        out_.right.insert(out_.right.end(), rr.begin(), rr.end());
        frames_ += engine::kBlockFrames;
        started_ = true;

        if (nominal_ > 0 && frames_ >= nominal_)
        {
            if (job_.remainder == Remainder::Cut)
            {
                finish();
                continue;
            }
            // The tail runs until the last 50 ms are below −90 dBFS (or the limit).
            tailFrames_ = frames_ - nominal_;
            const auto window = static_cast<std::int64_t>(0.05 * out_.sampleRate);
            bool quiet = frames_ - nominal_ >= window;
            for (std::int64_t i = std::max<std::int64_t>(nominal_, frames_ - window); quiet && i < frames_; ++i)
                quiet = std::fabs(out_.left[static_cast<std::size_t>(i)]) < kSilence &&
                        std::fabs(out_.right[static_cast<std::size_t>(i)]) < kSilence;
            if (quiet || static_cast<double>(tailFrames_) >= kMaxTailSeconds * out_.sampleRate)
                finish();
        }
    }
    if (done_)
        rig_.reset(); // the job ended (or was cancelled): the engine and its plug-ins go now
    return ! done_;
}

void OfflineRender::finish()
{
    done_ = true;
    const auto n = static_cast<std::size_t>(nominal_);
    out_.nominalFrames = nominal_;
    auto& L = out_.left;
    auto& R = out_.right;
    if (job_.remainder == Remainder::Cut || L.size() <= n)
    {
        L.resize(n, 0.0f);
        R.resize(n, 0.0f);
    }
    else if (job_.remainder == Remainder::Wrap && n > 0)
    {
        for (std::size_t i = n; i < L.size(); ++i)
        {
            L[(i - n) % n] += L[i];
            R[(i - n) % n] += R[i];
        }
        L.resize(n);
        R.resize(n);
    }
    else // LEAVE: up to the last sample above −90 dBFS
    {
        std::size_t end = L.size();
        while (end > n && std::fabs(L[end - 1]) < kSilence && std::fabs(R[end - 1]) < kSilence)
            --end;
        L.resize(end);
        R.resize(end);
    }
    const double seconds = static_cast<double>(nominal_) / out_.sampleRate;
    out_.bpm = seconds > 0 ? 240.0 * (out_.sixteenths / 16.0) / seconds : 0.0; // lint-ok: sixteenths per bar
}

float OfflineRender::fraction() const noexcept
{
    if (done_)
        return 1.0f;
    if (nominal_ <= 0)
        return 0.0f;
    return static_cast<float>(std::min(0.99, static_cast<double>(frames_) / static_cast<double>(nominal_)));
}

Rendered OfflineRender::take()
{
    return std::move(out_);
}

std::vector<std::byte> encodeWav(const Rendered& r, int bitDepth, bool normalize, double& peakDb)
{
    const std::size_t n = std::min(r.left.size(), r.right.size());
    float peak = 0;
    for (std::size_t i = 0; i < n; ++i)
        peak = std::max({peak, std::fabs(r.left[i]), std::fabs(r.right[i])});
    const double gain = normalize && peak > 0 ? kNormalizeTarget / static_cast<double>(peak) : 1.0;
    const double written = static_cast<double>(peak) * gain;
    peakDb = written > 0 ? 20.0 * std::log10(written) : -120.0;

    const bool isFloat = bitDepth >= 32; // lint-ok: bit depths
    const int bytes = isFloat ? 4 : bitDepth == 16 ? 2 : 3; // lint-ok: bytes per sample of the bit depths
    const auto dataBytes = static_cast<std::uint32_t>(n * 2 * static_cast<std::size_t>(bytes));
    std::vector<std::byte> b;
    b.reserve(44 + dataBytes); // lint-ok: the canonical WAV header size
    tag(b, "RIFF");
    put32(b, 36 + dataBytes); // lint-ok: header bytes after the RIFF size
    tag(b, "WAVE");
    tag(b, "fmt ");
    put32(b, 16);                  // lint-ok: the fmt chunk's size
    put16(b, isFloat ? 3u : 1u);   // IEEE float / PCM
    put16(b, 2);                   // stereo
    const auto rate = static_cast<std::uint32_t>(std::lround(r.sampleRate));
    put32(b, rate);
    put32(b, rate * 2 * static_cast<std::uint32_t>(bytes));
    put16(b, static_cast<std::uint32_t>(2 * bytes));
    put16(b, static_cast<std::uint32_t>(isFloat ? 32 : bitDepth)); // lint-ok: bits per sample
    tag(b, "data");
    put32(b, dataBytes);
    const auto sample = [&](float v) {
        const double x = static_cast<double>(v) * gain;
        if (isFloat)
        {
            const float f = static_cast<float>(x);
            std::uint32_t u = 0;
            std::memcpy(&u, &f, sizeof u);
            put32(b, u);
            return;
        }
        const double full = bytes == 2 ? 32767.0 : 8388607.0;
        const auto q = static_cast<std::int32_t>(std::lround(std::clamp(x, -1.0, 1.0) * full));
        const auto u = static_cast<std::uint32_t>(q);
        b.push_back(static_cast<std::byte>(u & 0xFFu));
        b.push_back(static_cast<std::byte>((u >> 8) & 0xFFu));
        if (bytes == 3)
            b.push_back(static_cast<std::byte>((u >> 16) & 0xFFu)); // lint-ok: the third byte
    };
    for (std::size_t i = 0; i < n; ++i)
    {
        sample(r.left[i]);
        sample(r.right[i]);
    }
    return b;
}

base::Result<void> writeWav(const std::filesystem::path& file, const Rendered& r, int bitDepth, bool normalize, double& peakDb)
{
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    const auto bytes = encodeWav(r, bitDepth, normalize, peakDb);
    return services::store::AtomicWriter::writeFileAtomically(file, bytes);
}

std::filesystem::path fileFor(const std::filesystem::path& dir, std::string_view project, const Job& job)
{
    std::string stem = services::library::safeFileName(project.empty() ? std::string_view("Untitled") : project);
    char buf[48];
    if (job.span == Span::Song)
        std::snprintf(buf, sizeof buf, "_SONG");
    else
        std::snprintf(buf, sizeof buf, "_PAT%02d", std::clamp(job.pattern, 0, model::trk::kMaxPatterns - 1));
    stem += buf;
    if (job.source == Source::Track)
    {
        std::snprintf(buf, sizeof buf, "_T%02d", (job.track & (core::kTracks - 1)) + 1);
        stem += buf;
    }
    std::error_code ec;
    for (int n = 1;; ++n)
    {
        auto f = dir / (stem + "_" + std::to_string(n) + ".wav");
        if (! std::filesystem::exists(f, ec))
            return f;
    }
}

std::vector<int> freeSlots(const model::Project& p)
{
    std::vector<int> out;
    for (int i = 0; i < kPoolSlots; ++i)
        if (i >= static_cast<int>(p.instruments.size()) || ! p.instruments[at(i)].used())
            out.push_back(i);
    return out;
}

bool placeInPool(edit::CommandBus& bus, const std::vector<model::SampleRef>& refs)
{
    const auto free = freeSlots(bus.project());
    if (refs.empty() || free.size() < refs.size())
        return false;
    bus.beginGroup("RENDER TO POOL");
    for (std::size_t k = 0; k < refs.size(); ++k)
        trackerLoadInstrument(bus, free[k], refs[k]);
    bus.endGroup();
    return true;
}
} // namespace domain::render
