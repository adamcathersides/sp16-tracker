// Project open / save budget (plan §16 P2: a full project opens in < 300 ms on the unit — measured there by HIL; this
// is the host and qemu reference). A heavy project: every parameter of every track moved, every scene pattern's mutes /
// solos / XFADER groups set, a tracker song of 64 full-length patterns with half the cells of every track filled,
// names; then the bundle's size and the time of open, full save, one-scene save, encode/decode of one scene, and the
// autosave snapshot copy.
//
//   bench_project [iterations] [folder]        (iterations 0: one quick pass, the ctest smoke)
#include "deck/os/Time.h"
#include "model/Project.h"
#include "params/Params.h"
#include "services/store/Bundle.h"
#include "services/store/Cbor.h"
#include "services/store/JsonDump.h"
#include "services/store/ModelCodec.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace services::store;

namespace
{
std::unique_ptr<model::Project> heavyProject()
{
    std::mt19937 rng(7);
    auto p = model::newProject();
    for (int s = 0; s < core::kScenes; ++s)
    {
        auto& scene = p->scenes[static_cast<std::size_t>(s)];
        scene.name = "Scene " + std::to_string(s + 1);
        scene.bpm = 90.0 + s;
        for (int t = 0; t < core::kTracks; ++t)
        {
            const auto scope = core::Scope::ofTrack(core::SceneIndex {s}, core::TrackIndex {t});
            for (const auto& spec : params::catalogue())
                if (spec.scope == params::ParamScope::Track && ! spec.has(params::kLockOnly))
                    params::set(*p, spec.id, scope,
                                spec.fromNormalised(static_cast<double>(rng() % 1000) / 999.0));
            auto& track = scene.tracks[static_cast<std::size_t>(t)];
            track.name = "Track " + std::to_string(t + 1) + " of scene " + std::to_string(s + 1);
            track.playback.sample = "sha256:" + std::string(64, static_cast<char>('a' + t % 6));
        }
        for (auto& pattern : scene.patterns)
        {
            pattern.length = 64;
            for (std::size_t t = 0; t < core::kTracks; ++t)
            {
                pattern.trackMutes[t] = rng() % 4 == 0;
                pattern.trackSolos[t] = rng() % 8 == 0;
                pattern.xfadeB[t] = rng() % 2 == 0;
            }
        }
    }
    // The tracker song: 64 patterns of 256 rows, half the cells of every track filled (sorted by track, column, row).
    auto& song = p->song;
    song.patterns.resize(64);
    for (std::size_t i = 0; i < song.patterns.size(); ++i)
    {
        auto& pattern = song.patterns[i];
        pattern.name = "Pattern " + std::to_string(i);
        pattern.rows = model::trk::kMaxRows;
        for (int t = 0; t < model::trk::kTracks; ++t)
            for (int row = 0; row < pattern.rows; ++row)
            {
                if (rng() % 2 != 0)
                    continue;
                model::TrkCell c;
                c.track = static_cast<std::uint8_t>(t);
                c.row = static_cast<std::uint16_t>(row);
                c.note = static_cast<std::int8_t>(rng() % 120);
                c.instrument = static_cast<std::int16_t>(rng() % 64);
                c.velocity = static_cast<std::int16_t>(rng() % 129);
                if (rng() % 4 == 0)
                    c.fx1 = {'W', static_cast<std::uint8_t>(rng() % 256)};
                pattern.cells.push_back(c);
            }
        song.order.push_back(static_cast<int>(i));
    }
    return p;
}

struct Timing
{
    double best = 1e300, total = 0;
    int n = 0;
    void add(double ms)
    {
        best = std::min(best, ms);
        total += ms;
        ++n;
    }
};

Timing measure(int iterations, const std::function<void()>& f)
{
    Timing t;
    for (int i = 0; i < std::max(1, iterations); ++i)
    {
        const auto t0 = base::os::monotonicNs();
        f();
        t.add(static_cast<double>(base::os::monotonicNs() - t0) / 1e6);
    }
    return t;
}

void report(const char* what, const Timing& t)
{
    std::printf("  %-28s best %9.2f ms   mean %9.2f ms   (%d)\n", what, t.best, t.total / t.n, t.n);
}

std::uintmax_t sizeOf(const fs::path& dir)
{
    std::uintmax_t n = 0;
    for (const auto& e : fs::recursive_directory_iterator(dir))
        if (e.is_regular_file())
            n += e.file_size();
    return n;
}
} // namespace

int main(int argc, char** argv)
{
    const int iterations = argc > 1 ? std::atoi(argv[1]) : 10;
    const fs::path folder = argc > 2 ? fs::path(argv[2]) : fs::temp_directory_path() / "freesp16-bench";
    fs::remove_all(folder);
    fs::create_directories(folder);
    const auto bundle = folder / "Heavy.sixteen";

    const auto build0 = base::os::monotonicNs();
    const auto project = heavyProject();
    std::printf("heavy project built in %.0f ms\n", static_cast<double>(base::os::monotonicNs() - build0) / 1e6);

    bool ok = true;
    const auto fullSave = measure(iterations, [&] { ok = saveBundle(*project, bundle).ok() && ok; });
    Dirty one = Dirty::none();
    one.scenes.set(3);
    const auto sceneSave = measure(iterations, [&] {
        ok = saveBundle(*project, bundle, {.dirty = one}).ok() && ok;
    });
    std::unique_ptr<model::Project> opened;
    const auto openOne = measure(iterations, [&] { ok = openBundle(bundle, {.threads = 1}).ok() && ok; });
    const auto open = measure(iterations, [&] {
        auto r = openBundle(bundle);
        ok = r.ok() && ok;
        if (r.ok())
            opened = std::move(r.value().project);
    });
    if (! ok)
        std::printf("a save or the open failed\n");
    else if (! opened || ! (*opened == *project))
    {
        ok = false;
        // Where the opened project differs (the first place).
        if (opened && ! (opened->settings == project->settings))
            std::printf("differs: settings\n");
        for (std::size_t s = 0; opened && s < project->scenes.size(); ++s)
        {
            const auto &a = opened->scenes[s], &b = project->scenes[s];
            for (std::size_t t = 0; t < a.tracks.size(); ++t)
                if (! (a.tracks[t] == b.tracks[t]))
                {
                    std::printf("differs: scene %zu track %zu\n", s, t);
                    if (std::getenv("BENCH_DUMP") != nullptr)
                        std::printf("%s---\n%s", dumpJson(a.tracks[t]).c_str(), dumpJson(b.tracks[t]).c_str());
                    break;
                }
            for (std::size_t i = 0; i < a.patterns.size(); ++i)
                if (! (a.patterns[i] == b.patterns[i]))
                {
                    std::printf("differs: scene %zu pattern %zu\n", s, i);
                    break;
                }
            if (! (a.name == b.name) || ! (a.bpm == b.bpm) || ! (a.routing == b.routing))
                std::printf("differs: scene %zu header\n", s);
        }
        if (opened && ! (opened->song == project->song))
            std::printf("differs: song\n");
    }

    cbor::Bytes sceneBytes;
    const auto encode = measure(iterations, [&] { sceneBytes = cbor::encode(toCbor(project->scenes[5])); });
    const auto decode = measure(iterations, [&] {
        auto v = cbor::decode(sceneBytes);
        model::Scene s;
        DecodeReport report;
        fromCbor(v.value(), s, report, "scene");
    });
    std::unique_ptr<model::Project> snapshot;
    const auto copy = measure(iterations, [&] { snapshot = std::make_unique<model::Project>(*project); });

    std::size_t cells = 0;
    for (const auto& pat : project->song.patterns)
        cells += pat.cells.size();
    std::printf("bundle %s: %.2f MB on disk (one scene %.0f kB), %zu song cells, model %zu bytes\n",
                bundle.string().c_str(), static_cast<double>(sizeOf(bundle)) / 1e6,
                static_cast<double>(sceneBytes.size()) / 1e3, cells, sizeof(model::Project));
    report("open, one thread", openOne);
    report("open, scenes in parallel", open);
    report("save, every chunk", fullSave);
    report("save, one scene dirty", sceneSave);
    report("encode one scene", encode);
    report("decode one scene", decode);
    report("snapshot (autosave copy)", copy);
    std::printf("round trip: %s\n", ok ? "exact" : "FAILED");
    fs::remove_all(folder);
    return ok ? 0 : 1;
}
