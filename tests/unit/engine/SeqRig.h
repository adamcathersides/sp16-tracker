// Helpers of the sequencer tests: the step-5/6 stages on the scene tests' drift-free clock — ScenePatternSwitcher →
// Sequencer (the tracker song, the phrase audition) → a real NoteRouter (no sinks, no mixer) — recording every event
// pushed with its absolute frame.
#pragma once

#include "SceneTestUtil.h"
#include "engine/notes/NoteRouter.h"
#include "engine/seq/ScenePatternSwitcher.h"
#include "engine/seq/Sequencer.h"

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace seqtest
{
using engine::notes::NoteEvent;
using engine::notes::NoteKind;
using engine::notes::NoteSource;

struct Hit
{
    std::int64_t frame; // absolute
    NoteEvent e;
};

struct Rig
{
    engine::seq::ScenePatternSwitcher sw;
    engine::seq::Sequencer seq;
    scenetest::Clock clock;
    engine::BlockBuffers::Timing timing {};
    scenetest::FakeTransport transport;
    scenetest::FakeMixer mixer;
    scenetest::FakeEvents switchEvents;
    engine::notes::NoteRouter router;
    std::vector<Hit> hits;
    std::int64_t lastBlockStart = 0;

    Rig()
    {
        router.prepare();
        seq.prepare(clock.sampleRate);
    }
    Rig(const Rig&) = delete;
    Rig& operator= (const Rig&) = delete;

    // One block: switcher, sequencer, live notes (pushLive before the router runs), router.
    void step(const std::vector<engine::notes::LiveNote>& live = {})
    {
        lastBlockStart = clock.block * engine::kBlockFrames;
        timing.preCount = clock.preCount;
        const auto ctx = clock.next();
        sw.process(ctx, timing, transport, mixer, switchEvents);
        seq.collect(ctx, timing, router);
        for (const auto& l : live)
            router.pushLive(l);
        for (const auto& e : router.pendingEvents()) // the sequencer's, then the live notes
            hits.push_back({lastBlockStart + e.frame, e});
        router.process();
    }
    void run(int blocks)
    {
        for (int i = 0; i < blocks; ++i)
            step();
    }
    void runUntilPpq(double ppq)
    {
        while (clock.ppqAt(clock.block) < ppq)
            step();
    }
    std::vector<Hit> of(NoteKind k, int track = -1) const
    {
        std::vector<Hit> out;
        for (const auto& h : hits)
            if (h.e.kind == k && (track < 0 || h.e.track == track))
                out.push_back(h);
        return out;
    }
};

// The frame of PPQ q from a start at PPQ 0 (the boundary contract: ⌊q / ppqPerFrame + 1e-6⌋).
inline std::int64_t frameOf(double q, double bpm = 120.0, double rate = 44100.0)
{
    return static_cast<std::int64_t>(q / (bpm / (60.0 * rate)) + 1e-6);
}
} // namespace seqtest
