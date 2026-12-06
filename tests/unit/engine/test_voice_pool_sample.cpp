// Fork (tracker, B2): a note can carry its own buffer (a step's pool instrument). It plays that buffer whole, the next
// note without one goes back to the track's sample, and every reference taken is given back.
#include "VoiceHarness.h"

#include <catch_amalgamated.hpp>

using namespace voicetest;
using engine::voice::TrackVoice;

TEST_CASE("voice.pool: a note with its own buffer plays it; the next plain note plays the track's", "[voice][tracker]")
{
    TestBuffer track(std::vector<float>(2000, 0.25f));
    TestBuffer pool(std::vector<float>(2000, 0.75f));
    {
        TrackVoice v;
        v.prepare(kRate, 64);
        v.setSample(track.get());
        const auto out = run(v, 6, [&](int block) {
            if (block == 0)
                v.start(playback(), 0.0f, 0, 1.0f, pool.get());
            if (block == 3)
                v.start(playback(), 0.0f, 0, 1.0f);
        });
        CHECK(out.mainL[10] == 0.75f);       // the pool instrument
        CHECK(out.mainL[64 * 2 + 10] == 0.75f);
        CHECK(out.mainL[64 * 3 + 10] == 0.25f); // the track's own sample again
        CHECK(pool.refs() == 0);  // the pool note's head (and its 2 ms tail) let go once replaced
        CHECK(track.refs() == 2); // the track slot + the sounding note
    }
    CHECK(pool.refs() == 0); // a TestBuffer starts at 0: every reference taken was given back
    CHECK(track.refs() == 0);
}

TEST_CASE("voice.pool: without a track sample a pool note still sounds", "[voice][tracker]")
{
    TestBuffer pool(std::vector<float>(500, 0.5f));
    TrackVoice v;
    v.prepare(kRate, 64);
    const auto out = run(v, 2, [&](int block) {
        if (block == 0)
            v.start(playback(), 0.0f, 5, 1.0f, pool.get());
    });
    CHECK(out.mainL[4] == 0.0f);
    CHECK(out.mainL[5] == 0.5f);
}
