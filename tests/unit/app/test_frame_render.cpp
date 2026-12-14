// RENDER AUDIO through the router: the "render" view's host renders the tracker song (SONG: the order list once;
// PATTERN: TRACKER's pattern) and a stem on offline engines in the frame hook and writes the WAV files into
// RenderedAudio; the pool instrument's sample, loaded by the app's SampleHost, is what the song's notes play;
// render.* preferences are router values; refusals report why; TO POOL loads the files into empty pool slots, one
// undo step.
#include "app/Document.h"
#include "app/EngineHost.h"
#include "app/SampleHost.h"
#include "app/SettingsValues.h"
#include "app/UiRouter.h"
#include "app/views/Areas.h"

#include "deck/base/threads/ThreadMap.h"
#include "domain/Render.h"
#include "domain/TrackerSong.h"
#include "edit/CommandBus.h"

#include "gui/screens/render/RenderHost.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace fs = std::filesystem;

namespace
{
void note(model::TrkPattern& pat, int track, int row)
{
    model::TrkCell c;
    c.track = static_cast<std::uint8_t>(track);
    c.row = static_cast<std::uint16_t>(row);
    c.note = 60;
    c.instrument = 0;
    REQUIRE(domain::trk::setCell(pat, c));
}

// "$Lib/hit.wav" in `lib`: 2000 frames at 0.5, 16-bit stereo.
void writeHit(const fs::path& lib)
{
    domain::render::Rendered hit;
    hit.left.assign(2000, 0.5f);
    hit.right.assign(2000, 0.5f);
    double peakDb = 0;
    REQUIRE(domain::render::writeWav(lib / "hit.wav", hit, 16, false, peakDb));
}

// 120 BPM; instrument 01 = hit.wav; pattern 00 = 16 rows, a note on track 3 every beat; pattern 01 = 8 rows, one note
// at row 4; the order list 00 01 00 (40 rows = 5 s).
std::unique_ptr<model::Project> song()
{
    auto p = model::newProject();
    p->settings.tempo = 120.0;
    p->samples.push_back(model::SampleRef {"sha256:hit", "$Lib/hit.wav", "hit", {}});
    p->instruments.resize(1);
    p->instruments[0].playback.sample = "sha256:hit";
    auto& s = p->song;
    s.patterns.resize(2);
    s.patterns[0].rows = 16;
    for (int r = 0; r < 16; r += 4)
        note(s.patterns[0], 2, r);
    s.patterns[1].rows = 8;
    note(s.patterns[1], 2, 4);
    s.order = {0, 1, 0};
    return p;
}

// A 16-bit stereo WAV's left channel.
std::vector<float> leftOf(const fs::path& f)
{
    std::ifstream in(f, std::ios::binary);
    std::vector<unsigned char> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<float> out;
    for (std::size_t i = 44; i + 3 < b.size(); i += 4)
        out.push_back(static_cast<float>(static_cast<std::int16_t>(b[i] | b[i + 1] << 8)) / 32768.0f);
    return out;
}

float peak(const std::vector<float>& v, std::size_t from, std::size_t to)
{
    float m = 0;
    for (std::size_t i = from; i < std::min(to, v.size()); ++i)
        m = std::max(m, std::fabs(v[i]));
    return m;
}

// The app's side: a library with hit.wav, SampleHost on an engine, the project's samples loaded, the router.
struct Rig
{
    fs::path lib;
    app::SampleHost samples;
    app::EngineHost engine;
    edit::CommandBus bus;
    app::SettingsValues settings;
    app::AppContext context;
    app::UiRouter router;

    explicit Rig(const std::string& name)
        : lib(fs::path(APP_ARTIFACT_DIR) / "app" / name),
          samples(base::threads::ThreadMap {}, (fs::remove_all(lib), fs::create_directories(lib), lib),
                  [] { return fs::path {}; })
    {
        writeHit(lib);
        samples.attach(engine);
        bus.setApplyHook([this](const edit::ChangeSet& c, const model::Project& p) { engine.sync().apply(c, p); });
        bus.replaceProject(song());
        context.bus = &bus;
        context.samples = &samples;
        context.settings = &settings;
        app::registerFrameArea(router, context);
        REQUIRE(loaded(0));
    }
    ~Rig()
    {
        bus.setApplyHook({});
        samples.detach();
    }
    bool loaded(int instrument)
    {
        for (int i = 0; i < 2000; ++i)
        {
            samples.workers().drain();
            samples.frame();
            if (samples.instruments().current(core::SceneIndex {instrument / core::kTracks},
                                              core::TrackIndex {instrument % core::kTracks}) != nullptr)
                return true;
        }
        return false;
    }
    gui::screens::RenderHost& host()
    {
        return *static_cast<const gui::screens::RenderView*>(router.view("render"))->host;
    }
    void run()
    {
        for (int frame = 0; frame < 20000 && host().status().busy; ++frame)
            router.frame(frame);
        REQUIRE_FALSE(host().status().busy);
    }
};
} // namespace

TEST_CASE("Frame area: RENDER AUDIO renders the tracker song with its pool instrument")
{
    Rig rig("frame-render-song");
    auto& host = rig.host();
    const auto* view = static_cast<const gui::screens::RenderView*>(rig.router.view("render"));
    CHECK(view->tracks == 1u << 2); // only track 3 holds notes
    CHECK(view->freeSlots == 63);
    auto& values = rig.router.values();
    REQUIRE(values.spec("render.bitDepth") != nullptr);
    CHECK(values.get("render.bitDepth", 0) == 1.0f); // 24-bit
    values.set("render.bitDepth", 0, 0.0f);         // 16-bit
    const auto out = rig.lib / "RenderedAudio";

    gui::screens::RenderRequest req;
    CHECK_FALSE(host.start(req));
    CHECK_FALSE(host.status().error.empty());
    req.mix = true;
    req.destination = 1;
    CHECK_FALSE(host.start(req)); // no external location
    req.destination = 0;

    SECTION("SONG: the order list once, MIX and a stem")
    {
        req.tracks = 1u << 2 | 1u << 0; // + tracks 3 and 1 (1 has no notes: silent)
        REQUIRE(host.start(req));
        CHECK(host.status().busy);
        CHECK(host.status().count == 3);
        CHECK_FALSE(host.start(req)); // busy
        rig.run();
        const auto& s = host.status();
        CHECK_FALSE(s.failed);
        CHECK(s.written == 3);
        CHECK(s.finished == 1);
        const auto mix = out / "Untitled_SONG_1.wav";
        REQUIRE(fs::exists(mix));
        REQUIRE(fs::exists(out / "Untitled_SONG_T03_1.wav"));
        REQUIRE(fs::exists(out / "Untitled_SONG_T01_1.wav"));
        CHECK(fs::file_size(mix) == 44 + 5 * 44100 * 4); // 40 rows at LPB 4, 120 BPM: 5 s, 16-bit stereo
        const auto l = leftOf(mix);
        CHECK(peak(l, 0, 3000) > 0.05f);              // pattern 00 row 0
        CHECK(peak(l, 6000, 21000) < 1e-3f);           // between the hits
        CHECK(peak(l, 66150, 69000) > 0.05f);          // row 12
        CHECK(peak(l, 88200, 109000) < 1e-3f);         // pattern 01 rows 0–3
        CHECK(peak(l, 110250, 113000) > 0.05f);        // its row 4
        CHECK(peak(l, 132300, 135000) > 0.05f);        // pattern 00 again
        CHECK(peak(leftOf(out / "Untitled_SONG_T03_1.wav"), 0, 3000) > 0.05f);
        CHECK(peak(leftOf(out / "Untitled_SONG_T01_1.wav"), 0, 220500) < 1e-6f);
        CHECK(s.bars == 2.5);
        CHECK(s.bpm == Catch::Approx(120.0));
        CHECK(s.lastFile.find("T03") != std::string::npos);

        // Cancel stops the batch.
        REQUIRE(host.start(req));
        host.cancel();
        rig.router.frame(0);
        CHECK_FALSE(host.status().busy);
        CHECK(host.status().cancelled);
        CHECK(host.status().finished == 2);
    }
    SECTION("PATTERN: TRACKER's pattern × repeats")
    {
        rig.settings.set("tracker.pattern", 0, 1.0f);
        req.song = false;
        req.repeats = 2;
        REQUIRE(host.start(req));
        rig.run();
        REQUIRE_FALSE(host.status().failed);
        const auto f = out / "Untitled_PAT01_1.wav";
        REQUIRE(fs::exists(f));
        CHECK(fs::file_size(f) == 44 + 2 * 44100 * 4); // 2 × 8 rows = 2 s
        const auto l = leftOf(f);
        CHECK(peak(l, 0, 20000) < 1e-3f);
        CHECK(peak(l, 22050, 25000) > 0.05f); // row 4
        CHECK(peak(l, 66150, 69000) > 0.05f); // the second pass's row 4
        CHECK(host.status().bars == 1.0);
    }
    SECTION("an empty order list: SONG renders TRACKER's pattern once")
    {
        auto p = std::make_unique<model::Project>(rig.bus.project());
        p->song.order.clear();
        rig.bus.replaceProject(std::move(p));
        REQUIRE(rig.loaded(0));
        REQUIRE(host.start(req));
        rig.run();
        REQUIRE_FALSE(host.status().failed);
        const auto f = out / "Untitled_SONG_1.wav";
        CHECK(fs::file_size(f) == 44 + 2 * 44100 * 4); // pattern 00: 16 rows = 2 s
        CHECK(peak(leftOf(f), 0, 3000) > 0.05f);
    }
}

TEST_CASE("Frame area: RENDER AUDIO TO POOL")
{
    Rig rig("frame-render-to-pool");
    const auto original = rig.bus.project();
    auto& host = rig.host();
    gui::screens::RenderRequest req;
    req.mix = true;
    req.destination = 2;
    REQUIRE(host.start(req));
    rig.run();
    REQUIRE_FALSE(host.status().failed);
    CHECK(host.status().written == 1);
    const auto& list = rig.bus.project().instruments;
    REQUIRE(list.size() >= 2u); // slot 01 is taken: the file goes to 02
    const auto* ref = rig.bus.project().sample(list[1].sample());
    REQUIRE(ref != nullptr);
    CHECK(ref->path == "$Lib/RenderedAudio/Untitled_SONG_1.wav");
    CHECK(ref->id.rfind("sha256:", 0) == 0);
    CHECK(rig.loaded(1));
    REQUIRE(rig.bus.undo());
    CHECK(rig.bus.project() == original);

    // Every slot 01–64 taken: refused before rendering.
    auto full = std::make_unique<model::Project>(rig.bus.project());
    full->instruments.resize(64);
    for (auto& i : full->instruments)
        i.playback.sample = "sha256:hit";
    rig.bus.replaceProject(std::move(full));
    CHECK_FALSE(host.start(req));
    CHECK(host.status().error == "Not enough empty pool slots");
}
