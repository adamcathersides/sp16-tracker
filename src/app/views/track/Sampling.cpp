// SAMPLING/EDIT and LIVE SAMPLING (sampling/Commands.md, SamplingView.h): the app's sampling session. It owns the
// capture hub (allocated on the first REC or arm, installed in the engine's SamplingStage through the bridge), sends
// the session values the screens set (sampling.set) as the stage's ControlIds, and watches the hub's status once per
// frame: a finished take (sampling: Done; live: the window complete) is copied out of the ring, written to
// <library>/Recordings/ as a 16-bit WAV, decoded onto its track and assigned through domain/SampleEdits (one undo
// step). A live take is then reported to the LiveSampler (LiveTakeReady) so LOOP AFTER REC starts at the next
// boundary.
//
// A take stays "unsaved" (RECORDED TEMP., SMP-010) until it is saved or discarded: DISCARD puts the track's previous
// sample and slices back (undoable) and deletes the file. v2 writes the take into Recordings/ at once (v1 kept a part
// file until SAVE); live.save marks it saved.
#include "app/views/track/TrackShared.h"

#include "app/EngineHost.h"
#include "app/SampleHost.h"
#include "base/rt/CaptureHub.h"
#include "domain/SampleEdits.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/taps/LiveSampler.h"
#include "engine/taps/SamplingStage.h"
#include "gui/core/ScreenHost.h"
#include "gui/screens/sampling/SamplingView.h"
#include "model/Project.h"
#include "platform/shared/audio/WavWriter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <new>
#include <system_error>
#include <vector>

namespace app::track
{
namespace
{
namespace fs = std::filesystem;
namespace cap = base::capture;
namespace lib = services::library;
using engine::bridge::ControlId;
using gui::screens::SamplingSetting;

constexpr int kChunk = 4096;
// Ring length: the longest take plus room for PRE-ROLL, the input latency and a live take's margins.
constexpr double kRingSeconds = engine::taps::kMaxTakeSeconds + 8.0;
// LIVE SAMPLING's REC LENGTH (bars, live.length) → the LiveSampler's length index (beats; 8 bars clamps to 16 beats).
constexpr std::array<int, 6> kLiveLengthIndex {2, 3, 4, 5, 6, 6};

struct Take
{
    int scene = 0, track = 0;
    fs::path file;
    model::Playback playback; // the track before the take (DISCARD)
    model::SliceSettings slices;
    bool live = false;
};

struct SamplingPart : std::enable_shared_from_this<SamplingPart>
{
    explicit SamplingPart(Shared& s) : sh(s) {}
    ~SamplingPart()
    {
        if (hub != nullptr)
            hub->release();
    }
    SamplingPart(const SamplingPart&) = delete;
    SamplingPart& operator= (const SamplingPart&) = delete;

    Shared& sh;
    cap::CaptureHub* hub = nullptr; // our reference (the engine's slot holds its own)
    std::array<float, gui::screens::kSamplingSettings> settings = gui::screens::kSamplingDefaults;
    std::uint32_t builtSeq = 0, builtLiveSeq = 0;
    std::vector<Take> takes; // unsaved, one per (scene, track) at most
    int liveTrack = -1, liveScene = 0;
    bool liveUnsaved = false;
    bool samplingOpen = false, liveOpen = false;
    gui::screens::SamplingView view;

    engine::bridge::EngineBridge* bridge() const noexcept
    {
        return sh.ctx.engine != nullptr ? &sh.ctx.engine->bridge() : nullptr;
    }
    void control(ControlId id, float value, bool flag = false, int a = 0, int b = 0) const
    {
        if (auto* br = bridge())
            br->control(id, value, flag, a, b);
    }
    int setting(SamplingSetting s) const noexcept
    {
        return static_cast<int>(std::lround(settings[static_cast<std::size_t>(s)]));
    }

    // The hub, allocated and installed on first use. False = no memory for the ring (the toast says so).
    bool ensureHub()
    {
        if (hub != nullptr)
            return true;
        auto* h = new (std::nothrow) cap::CaptureHub;
        if (h == nullptr || ! h->ring.allocate(static_cast<std::int64_t>(kRingSeconds * base::kEngineRate)))
        {
            delete h;
            sh.toast("Not enough memory to record");
            return false;
        }
        h->sampleRate = base::kEngineRate;
        hub = h;
        if (auto* br = bridge())
        {
            hub->retain(); // the engine slot's reference
            if (! br->installRaw(engine::bridge::InstallKind::CaptureHub, 0, 0, hub, &cap::releaseCaptureHub))
                hub->release();
        }
        sendAll();
        return true;
    }

    void send(SamplingSetting s) const
    {
        const int v = setting(s);
        switch (s)
        {
        case gui::screens::kSmpSource: control(ControlId::SamplingSource, static_cast<float>(v)); break;
        case gui::screens::kSmpThreshold: control(ControlId::SamplingThreshold, static_cast<float>(v)); break;
        case gui::screens::kSmpLength: control(ControlId::SamplingLength, static_cast<float>(v)); break;
        case gui::screens::kSmpQuantize: control(ControlId::SamplingQuantize, static_cast<float>(v)); break;
        case gui::screens::kLiveLength:
            control(ControlId::LiveLength,
                    static_cast<float>(kLiveLengthIndex[static_cast<std::size_t>(std::clamp(v, 0, 5))]));
            break;
        case gui::screens::kLiveLoopAfterRec: control(ControlId::LiveLoopAfterRec, 0, v != 0); break;
        case gui::screens::kLiveNudge: control(ControlId::LiveNudge, static_cast<float>(v)); break;
        default: break; // live.track, live.saveTo: the session's own
        }
    }
    void sendAll() const
    {
        for (int s = 0; s < gui::screens::kSamplingSettings; ++s)
            send(static_cast<SamplingSetting>(s));
    }
    void monitor() const { control(ControlId::Monitor, 0, samplingOpen || liveOpen); }

    // ---- takes ----
    Take* takeOf(int scene, int track)
    {
        for (auto& t : takes)
            if (t.scene == scene && t.track == track)
                return &t;
        return nullptr;
    }

    fs::path recordings() const
    {
        if (sh.ctx.samples == nullptr)
            return {};
        const auto& lib = sh.ctx.samples->tracks().roots().library;
        return lib.empty() ? fs::path {} : lib / "Recordings";
    }

    fs::path freeName(const fs::path& dir, int scene, int track) const
    {
        char name[48];
        for (int n = 1;; ++n)
        {
            std::snprintf(name, sizeof name, "REC S%02d T%02d %03d.wav", scene + 1, track + 1, n);
            std::error_code ec;
            if (! fs::exists(dir / name, ec))
                return dir / name;
        }
    }

    // Ring [from, from + frames) → a 16-bit WAV of `channels` (1: the left side). Empty path = failed.
    fs::path writeTake(int scene, int track, std::int64_t from, std::int64_t frames, int channels)
    {
        const auto dir = recordings();
        if (dir.empty() || frames <= 0)
            return {};
        std::error_code ec;
        fs::create_directories(dir, ec);
        const auto file = freeName(dir, scene, track);
        auto part = file;
        part += ".part";
        platform::shared::WavWriter w;
        if (! w.open(part.string(), static_cast<int>(hub->sampleRate), channels, platform::shared::WavSampleFormat::Pcm16))
            return {};
        std::vector<float> l(kChunk), r(kChunk);
        std::vector<std::int16_t> out(static_cast<std::size_t>(kChunk * channels));
        const auto pcm = [](float x) {
            return static_cast<std::int16_t>(std::lround(std::clamp(x, -1.0f, 1.0f) * 32767.0f));
        };
        bool ok = true;
        for (std::int64_t at = 0; ok && at < frames; at += kChunk)
        {
            const int n = static_cast<int>(std::min<std::int64_t>(kChunk, frames - at));
            ok = hub->ring.read(from + at, n, l.data(), r.data());
            for (int i = 0; ok && i < n; ++i)
            {
                out[static_cast<std::size_t>(i * channels)] = pcm(l[static_cast<std::size_t>(i)]);
                if (channels > 1)
                    out[static_cast<std::size_t>(i * channels + 1)] = pcm(r[static_cast<std::size_t>(i)]);
            }
            ok = ok && w.write(std::span<const std::int16_t>(out.data(), static_cast<std::size_t>(n * channels)));
        }
        ok = w.close() && ok;
        if (ok)
            fs::rename(part, file, ec);
        if (! ok || ec)
        {
            fs::remove(part, ec);
            return {};
        }
        return file;
    }

    // A written take onto its track (decode on the workers, then the model edit). live: tell the LiveSampler.
    void loadTake(int scene, int track, const fs::path& file, bool live, std::uint32_t seq)
    {
        if (sh.ctx.samples == nullptr)
            return;
        Take t;
        t.scene = scene;
        t.track = track;
        t.file = file;
        t.live = live;
        const auto& tr = sh.project().scenes[static_cast<std::size_t>(scene)].tracks[static_cast<std::size_t>(track)];
        if (const auto* old = takeOf(scene, track)) // a take over an unsaved take: DISCARD goes back to before both
        {
            t.playback = old->playback;
            t.slices = old->slices;
        }
        else
        {
            t.playback = tr.playback;
            t.slices = tr.slices;
        }
        std::erase_if(takes, [&](const Take& o) { return o.scene == scene && o.track == track; });
        takes.push_back(t);
        std::weak_ptr<SamplingPart> self = weak_from_this();
        sh.ctx.samples->tracks().loadFile(
            base::SceneIndex {scene}, base::TrackIndex {track}, file, base::kEngineRate,
            [self, live, seq](base::SceneIndex s, base::TrackIndex tr2, base::Result<lib::SampleHandle> r,
                              const lib::LoadInfo& info) {
                auto part = self.lock();
                if (! part)
                    return;
                if (! r)
                {
                    part->sh.toast("Recording could not be loaded");
                    return;
                }
                domain::SampleLoad load;
                load.ref = part->sh.ctx.samples->tracks().refFor(info.file, info);
                load.frames = r.value() ? r.value()->frames : 0;
                load.resetSlices = true; // a new recording starts on the default grid
                domain::assignSample(part->sh.bus(), s.value(), tr2.value(), load);
                if (live)
                    part->control(ControlId::LiveTakeReady, static_cast<float>(seq), false, tr2.value());
            });
    }

    void frame()
    {
        if (hub == nullptr)
            return;
        const auto& st = hub->status;
        const std::int64_t head = hub->ring.head();
        // SAMPLING: a take whose end is known and written.
        const auto seq = st.takeSeq.load(std::memory_order_acquire);
        if (seq != builtSeq && static_cast<cap::RecState>(st.state.load(std::memory_order_acquire)) == cap::RecState::Done)
        {
            const auto start = st.takeStart.load(std::memory_order_relaxed), end = st.takeEnd.load(std::memory_order_relaxed);
            if (start >= 0 && end > start && head >= end)
            {
                builtSeq = seq;
                const int scene = st.takeScene.load(std::memory_order_relaxed) & (base::kScenes - 1);
                const int track = st.takeTrack.load(std::memory_order_relaxed) & (base::kTracks - 1);
                const int channels = st.takeChannels.load(std::memory_order_relaxed) == 1 ? 1 : 2;
                if (const auto file = writeTake(scene, track, start, end - start, channels); ! file.empty())
                    loadTake(scene, track, file, false, seq);
                else
                    sh.toast("The recording could not be saved");
            }
        }
        // LIVE SAMPLING: the window is complete; the take buffer keeps one beat (the margin) on each side (SMP-024).
        const auto liveSeq = st.liveSeq.load(std::memory_order_acquire);
        if (liveSeq != builtLiveSeq && static_cast<cap::LiveState>(st.liveState.load(std::memory_order_acquire)) ==
                                           cap::LiveState::Done)
        {
            const auto start = st.liveStart.load(std::memory_order_relaxed);
            const auto length = st.liveLength.load(std::memory_order_relaxed);
            const auto margin = static_cast<std::int64_t>(st.liveMargin.load(std::memory_order_relaxed));
            const auto from = std::max<std::int64_t>(0, start - margin);
            const auto to = start + length + margin;
            if (start >= 0 && length > 0 && head >= to)
            {
                builtLiveSeq = liveSeq;
                const int scene = st.liveScene.load(std::memory_order_relaxed) & (base::kScenes - 1);
                const int track = st.liveTrack.load(std::memory_order_relaxed) & (base::kTracks - 1);
                const int channels = st.ringChannels.load(std::memory_order_relaxed) == 1 ? 1 : 2;
                if (const auto file = writeTake(scene, track, from, to - from, channels); ! file.empty())
                {
                    liveTrack = track;
                    liveScene = scene;
                    liveUnsaved = true;
                    loadTake(scene, track, file, true, liveSeq);
                }
                else
                    sh.toast("The recording could not be saved");
            }
        }
    }

    const gui::screens::SamplingView* fill()
    {
        view.hub = hub;
        view.unsaved = 0;
        const int scene = sh.scene();
        for (const auto& t : takes)
            if (t.scene == scene)
                view.unsaved |= 1u << t.track;
        view.liveTrack = liveScene == scene ? liveTrack : -1;
        view.liveUnsaved = liveUnsaved && view.liveTrack >= 0;
        view.settings = settings;
        if (sh.ctx.engine != nullptr)
        {
            const auto feed = sh.ctx.engine->feed();
            view.bpm = feed.bpm > 0 ? static_cast<double>(feed.bpm) : 120.0;
            view.ppq = feed.ppq;
            view.playing = feed.playing;
        }
        return &view;
    }

    bool discard(int track, int scene)
    {
        auto* t = takeOf(scene & (base::kScenes - 1), track & (base::kTracks - 1));
        if (t == nullptr)
            return false;
        const Take take = *t;
        std::erase_if(takes, [&](const Take& o) { return o.scene == take.scene && o.track == take.track; });
        domain::restoreSample(sh.bus(), take.scene, take.track, take.playback, take.slices, "DISCARD RECORDING");
        std::error_code ec;
        fs::remove(take.file, ec);
        if (take.live && liveTrack == take.track && liveScene == take.scene)
        {
            control(ControlId::LiveUnload, 0, false, take.track);
            liveTrack = -1;
            liveUnsaved = false;
        }
        return true;
    }
};
} // namespace

void registerSampling(UiRouter& r, Shared& sh)
{
    auto part = std::make_shared<SamplingPart>(sh);
    r.addView("sampling", [part] { return static_cast<const void*>(part->fill()); });
    r.addFrame([part](double) { part->frame(); });
    r.addCommand("sampling.screen", [part](const gui::UiCommand& c) {
        part->samplingOpen = c.a != 0;
        part->control(ControlId::SamplingScreen, 0, part->samplingOpen);
        part->monitor();
        return true;
    });
    r.addCommand("sampling.record", [part](const gui::UiCommand& c) {
        if (! part->ensureHub())
            return false;
        part->control(ControlId::SamplingRec, 0, true, c.b & (base::kScenes - 1), c.a & (base::kTracks - 1));
        return true;
    });
    r.addCommand("sampling.stop", [part](const gui::UiCommand& c) {
        part->control(ControlId::SamplingRec, 0, false, c.b & (base::kScenes - 1), c.a & (base::kTracks - 1));
        return true;
    });
    r.addCommand("sampling.drop", [part](const gui::UiCommand& c) {
        part->control(ControlId::SamplingDrop, 0, false, c.b & (base::kScenes - 1), c.a & (base::kTracks - 1));
        return true;
    });
    r.addCommand("sampling.discard", [part](const gui::UiCommand& c) { return part->discard(c.a, c.b); });
    // The leave question's SAVE…: the take is already in Recordings/ — it stays on the track, no longer unsaved.
    r.addCommand("sampling.keep", [part](const gui::UiCommand& c) {
        const int track = c.a & (base::kTracks - 1), scene = c.b & (base::kScenes - 1);
        if (part->takeOf(scene, track) == nullptr)
            return false;
        std::erase_if(part->takes, [&](const Take& t) { return t.scene == scene && t.track == track; });
        part->sh.toast("Saved to Recordings/");
        return true;
    });
    r.addCommand("sampling.set", [part](const gui::UiCommand& c) {
        if (c.a < 0 || c.a >= gui::screens::kSamplingSettings)
            return false;
        part->settings[static_cast<std::size_t>(c.a)] = static_cast<float>(c.b);
        part->send(static_cast<SamplingSetting>(c.a));
        return true;
    });
    r.addCommand("live.screen", [part](const gui::UiCommand& c) {
        part->liveOpen = c.a != 0;
        part->control(ControlId::LiveMode, 0, part->liveOpen);
        part->monitor();
        return true;
    });
    r.addCommand("live.arm", [part](const gui::UiCommand& c) {
        if (! part->ensureHub())
            return false;
        part->control(ControlId::LiveArm, 0, false, c.a & (base::kScenes - 1), c.b & (base::kTracks - 1));
        return true;
    });
    r.addCommand("live.disarm", [part](const gui::UiCommand&) {
        part->control(ControlId::LiveDisarm, 0);
        return true;
    });
    r.addCommand("live.nudge", [part](const gui::UiCommand& c) {
        part->settings[gui::screens::kLiveNudge] = static_cast<float>(c.a);
        part->send(gui::screens::kLiveNudge);
        return true;
    });
    r.addCommand("live.unload", [part](const gui::UiCommand& c) {
        const int scene = c.a & (base::kScenes - 1), track = c.b & (base::kTracks - 1);
        part->control(ControlId::LiveUnload, 0, false, track);
        if (part->liveTrack == track && part->liveScene == scene)
            part->liveTrack = -1, part->liveUnsaved = false;
        std::erase_if(part->takes, [&](const Take& t) { return t.live && t.scene == scene && t.track == track; });
        return domain::unloadSample(part->sh.bus(), scene, track);
    });
    r.addCommand("live.save", [part](const gui::UiCommand&) {
        if (part->liveTrack < 0)
            return false;
        // The take is already in Recordings/ (SAVE TO = LIBRARY, the one choice): it is no longer unsaved.
        std::erase_if(part->takes, [&](const Take& t) {
            return t.live && t.scene == part->liveScene && t.track == part->liveTrack;
        });
        part->liveUnsaved = false;
        part->sh.toast("Saved to Recordings/");
        return true;
    });
}
} // namespace app::track
