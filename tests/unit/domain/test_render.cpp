// domain::render: the offline render on a private engine plays the tracker song as playback does — SONG = the order
// list once (no ARRANGER loop, no wrap; an empty order list = the edited pattern once), PATTERN = the edited pattern ×
// repeats, at the song's rows / LPB and the tempo; a stem with only its track audible; the pool instrument's sample
// (its region, phrase) through the song's notes; the REMAINDER modes, the WAV encoding, the file names and TO POOL;
// the same job twice gives the same samples.
#include "domain/Render.h"

#include "domain/TrackerSong.h"
#include "dsp/SampleBuffer.h"
#include "edit/CommandBus.h"
#include "model/Project.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

using namespace domain::render;
namespace fs = std::filesystem;

namespace
{
// A burst of `frames` at 0.5 (mono).
struct Burst
{
    explicit Burst(std::int64_t frames)
    {
        buffer = dsp::allocateSampleBuffer(frames, 1, 44100.0);
        float* c = dsp::writableChannel(buffer, 0);
        for (std::int64_t i = 0; i < frames; ++i)
            c[i] = 0.5f;
    }
    ~Burst() { dsp::freeSampleBuffer(buffer); }
    Burst(const Burst&) = delete;
    Burst& operator= (const Burst&) = delete;
    dsp::SampleBuffer* buffer = nullptr;
};

void note(model::TrkPattern& pat, int track, int row, int instrument = 0)
{
    model::TrkCell c;
    c.track = static_cast<std::uint8_t>(track);
    c.row = static_cast<std::uint16_t>(row);
    c.note = 60; // C-4: the sample as recorded
    c.instrument = static_cast<std::int16_t>(instrument);
    REQUIRE(domain::trk::setCell(pat, c));
}

// 120 BPM, LPB 4; instrument 01 = the burst; pattern 00 = 16 rows (one bar) with a note on track 1 every beat,
// pattern 01 = 8 rows with one note at row 0; the order list 00 01.
std::unique_ptr<model::Project> project()
{
    auto p = model::newProject();
    p->settings.tempo = 120.0;
    p->samples.push_back(model::SampleRef {"sha256:burst", "$Lib/burst.wav", "burst", {}});
    p->instruments.resize(1);
    p->instruments[0].playback.sample = "sha256:burst";
    auto& song = p->song;
    song.lpb = 4;
    song.patterns.resize(2);
    song.patterns[0].rows = 16;
    for (int r = 0; r < 16; r += 4)
        note(song.patterns[0], 0, r);
    song.patterns[1].rows = 8;
    note(song.patterns[1], 0, 0);
    song.order = {0, 1};
    return p;
}

Rendered run(const model::Project& p, const Job& job, const Burst& b)
{
    OfflineRender r(p, job, [&](int i) { return i == 0 ? b.buffer : nullptr; });
    int guard = 0;
    while (r.step(256) && ++guard < 100000)
    {
    }
    REQUIRE(r.done());
    return r.take();
}

float peak(const std::vector<float>& v, std::size_t from, std::size_t to)
{
    float m = 0;
    for (std::size_t i = from; i < std::min(to, v.size()); ++i)
        m = std::max(m, std::fabs(v[i]));
    return m;
}
} // namespace

TEST_CASE("render: SONG plays the order list once, deterministic; no ARRANGER loop")
{
    Burst b(2000);
    auto p = project();
    p->song.loopStart = p->song.loopEnd = 0; // the ARRANGER LOOP on position 0: not in a render
    Job job;
    const auto r = run(*p, job, b);
    CHECK(r.nominalFrames == 132300); // 16 + 8 rows at LPB 4, 120 BPM = 3 s
    CHECK(r.left.size() == static_cast<std::size_t>(r.nominalFrames));
    CHECK(r.sixteenths == 24);
    CHECK(r.bpm == Catch::Approx(120.0));
    CHECK(peak(r.left, 0, 3000) > 0.05f);           // row 0
    CHECK(peak(r.left, 6000, 21000) < 1e-4f);        // between the hits
    CHECK(peak(r.left, 22050, 25000) > 0.05f);       // row 4
    CHECK(peak(r.left, 88200, 91000) > 0.05f);       // position 1, pattern 01
    CHECK(peak(r.left, 95000, 132300) < 1e-4f);      // its rows 1–7: nothing (no wrap, no loop back)
    const auto again = run(*p, job, b);
    CHECK(again.left == r.left);
    CHECK(OfflineRender(*p, job, {}).fraction() == 0.0f);
}

TEST_CASE("render: PATTERN plays the edited pattern × repeats; the scene's tempo")
{
    Burst b(2000);
    auto p = project();
    Job job;
    job.span = Span::Pattern;
    job.pattern = 1;
    job.repeats = 2;
    const auto r = run(*p, job, b);
    CHECK(r.nominalFrames == 88200); // 2 × 8 rows
    CHECK(r.sixteenths == 16);
    CHECK(peak(r.left, 0, 3000) > 0.05f);
    CHECK(peak(r.left, 6000, 44000) < 1e-4f);
    CHECK(peak(r.left, 44100, 47000) > 0.05f); // the second pass

    p->scenes[0].bpm = 60.0;
    job.repeats = 1;
    CHECK(run(*p, job, b).nominalFrames == 88200); // 8 rows at 60 BPM
}

TEST_CASE("render: an empty order list renders the edited pattern once")
{
    Burst b(2000);
    auto p = project();
    p->song.order.clear();
    Job job; // SONG
    job.pattern = 0;
    const auto r = run(*p, job, b);
    CHECK(r.nominalFrames == 88200);
    CHECK(peak(r.left, 66150, 69000) > 0.05f); // row 12
    job.pattern = 7; // not created yet: 64 empty rows, silent
    const auto empty = run(*p, job, b);
    CHECK(empty.nominalFrames == 8 * 44100);
    CHECK(peak(empty.left, 0, empty.left.size()) < 1e-6f);
}

TEST_CASE("render: a stem hears only its track")
{
    Burst b(2000);
    auto p = project();
    note(p->song.patterns[0], 2, 2);
    p->scenes[0].tracks[0].mute = true; // a muted track still renders as its stem
    Job job;
    job.source = Source::Track;
    job.track = 0;
    const auto t1 = run(*p, job, b);
    CHECK(peak(t1.left, 0, 3000) > 0.05f);
    CHECK(peak(t1.left, 11025, 14000) < 1e-6f); // track 3's row 2
    job.track = 2;
    const auto t3 = run(*p, job, b);
    CHECK(peak(t3.left, 0, 3000) < 1e-6f);
    CHECK(peak(t3.left, 11025, 14000) > 0.05f);
    job.track = 1;
    CHECK(peak(run(*p, job, b).left, 0, 132300) < 1e-6f);
}

TEST_CASE("render: a phrase plays as in the song")
{
    Burst b(2000);
    auto p = project();
    auto& inst = p->instruments[0];
    model::Phrase ph;
    ph.lines = 4;
    ph.lpb = 4;
    ph.rows.assign(4, model::PhraseRow {});
    ph.rows[0].note = 60;
    ph.rows[2].note = 60; // half a beat into the note
    inst.phrases.push_back(ph);
    inst.phrase = 0;
    p->song.order = {1};
    Job job;
    const auto r = run(*p, job, b);
    CHECK(r.nominalFrames == 44100);
    CHECK(peak(r.left, 0, 3000) > 0.05f);
    CHECK(peak(r.left, 11025, 14000) > 0.05f); // the phrase's line 2 (a sixteenth = 5512 frames per line)
}

TEST_CASE("render: REMAINDER CUT / LEAVE / WRAP")
{
    Burst b(20000); // longer than a row: the last hit rings past the end (the end's OFF: its release)
    auto p = project();
    p->instruments[0].ampEnv.release = 0.4;
    note(p->song.patterns[0], 0, 15);
    p->song.order = {0};
    Job job;
    const auto cut = run(*p, job, b);
    job.remainder = Remainder::Leave;
    const auto leave = run(*p, job, b);
    CHECK(leave.nominalFrames == 88200);
    CHECK(leave.left.size() > cut.left.size() + 5000);
    CHECK(leave.left.size() < cut.left.size() + 44100);
    job.remainder = Remainder::Wrap;
    const auto wrap = run(*p, job, b);
    CHECK(wrap.left.size() == cut.left.size());
    CHECK(peak(wrap.left, 3000, 5000) > peak(cut.left, 3000, 5000) + 0.05f); // the tail lands on the start
}

TEST_CASE("render: WAV encoding and file names")
{
    Rendered r;
    r.left = {0.5f, -0.25f};
    r.right = {0.0f, 1.0f};
    double peakDb = 0;
    auto wav = encodeWav(r, 16, false, peakDb);
    REQUIRE(wav.size() == 44 + 2 * 2 * 2);
    CHECK(std::memcmp(wav.data(), "RIFF", 4) == 0);
    CHECK(std::memcmp(wav.data() + 8, "WAVE", 4) == 0);
    const auto s16 = [&](std::size_t at) {
        return static_cast<std::int16_t>(static_cast<unsigned>(wav[at]) | static_cast<unsigned>(wav[at + 1]) << 8);
    };
    CHECK(s16(44) == 16384);  // 0.5
    CHECK(s16(46) == 0);
    CHECK(s16(50) == 32767);  // 1.0
    CHECK(peakDb == Catch::Approx(0.0).margin(1e-6));
    CHECK(encodeWav(r, 24, false, peakDb).size() == 44 + 2 * 2 * 3);
    CHECK(encodeWav(r, 32, false, peakDb).size() == 44 + 2 * 2 * 4);
    encodeWav(r, 24, true, peakDb);
    CHECK(peakDb == Catch::Approx(-1.0).margin(1e-6));

    const auto dir = fs::path(APP_ARTIFACT_DIR) / "domain" / "render-files";
    fs::remove_all(dir);
    Job job;
    const auto f = fileFor(dir, "My Song", job);
    CHECK(f.filename() == "My Song_SONG_1.wav");
    REQUIRE(writeWav(f, r, 16, false, peakDb));
    CHECK(fs::file_size(f) == 52);
    CHECK(fileFor(dir, "My Song", job).filename() == "My Song_SONG_2.wav");
    job.span = Span::Pattern;
    job.pattern = 3;
    CHECK(fileFor(dir, "My Song", job).filename() == "My Song_PAT03_1.wav");
    job.source = Source::Track;
    job.track = 4;
    CHECK(fileFor(dir, "My Song", job).filename() == "My Song_PAT03_T05_1.wav");
    job.span = Span::Song;
    CHECK(fileFor(dir, "My Song", job).filename() == "My Song_SONG_T05_1.wav");
}

TEST_CASE("render: TO POOL loads the files into the empty pool slots, one undo step")
{
    auto p = model::newProject();
    p->samples.push_back(model::SampleRef {"sha256:kick", "$Lib/Samples/kick.wav", "kick", {}});
    p->instruments.resize(2);
    p->instruments[0].playback.sample = "sha256:kick";
    p->instruments[1].plugin.id = "test.synth";
    edit::CommandBus bus(std::move(p));
    const auto original = bus.project();

    const auto free = freeSlots(bus.project());
    REQUIRE(free.size() == 62u);
    CHECK(free.front() == 2);
    CHECK(free.back() == 63);

    const std::vector<model::SampleRef> refs {
        {"sha256:mix", "$Lib/RenderedAudio/a_1.wav", "a_1", {}},
        {"sha256:kick", "$Lib/RenderedAudio/a_T01_1.wav", "a_T01_1", {}}, // the same bytes as a pool sample
    };
    CHECK_FALSE(placeInPool(bus, {}));
    REQUIRE(placeInPool(bus, refs));
    const auto& list = bus.project().instruments;
    REQUIRE(list.size() >= 4u);
    CHECK(list[2].sample() == "sha256:mix");
    CHECK(list[2].name == "a_1");
    CHECK(list[3].sample() == "sha256:kick");
    CHECK(bus.project().samples.size() == 2); // the known id is reused
    REQUIRE(bus.project().sample("sha256:mix") != nullptr);
    CHECK(bus.project().sample("sha256:mix")->path == "$Lib/RenderedAudio/a_1.wav");
    REQUIRE(bus.undo());
    CHECK(bus.project() == original);

    // Not enough free slots: refused, nothing changed.
    std::vector<model::SampleRef> many(free.size() + 1, refs[0]);
    CHECK_FALSE(placeInPool(bus, many));
    CHECK(bus.project() == original);
}
