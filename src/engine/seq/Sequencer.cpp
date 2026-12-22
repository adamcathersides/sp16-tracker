#include "engine/seq/Sequencer.h"

namespace engine::seq
{
Sequencer::Sequencer() noexcept = default;

void Sequencer::prepare(double sampleRate) noexcept
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : core::kEngineRate;
    tracker_.setSampleRate(sampleRate_);
}

// The chokes STOP sends, one per track (stopChoke_ keeps the ones a full router refused for the next block).
void Sequencer::pushStopChokes(notes::NoteRouter& router) noexcept
{
    for (int t = 0; t < kTracks && stopChoke_ != 0; ++t)
    {
        if ((stopChoke_ & (1u << t)) == 0)
            continue;
        notes::NoteEvent e {};
        e.track = static_cast<std::uint8_t>(t);
        e.kind = notes::NoteKind::Choke;
        e.source = notes::NoteSource::Sequencer;
        if (! router.push(e))
            return;
        ++pushed_;
        stopChoke_ &= ~(1u << t);
    }
}

void Sequencer::collect(const BlockContext& ctx, const BlockBuffers::Timing& timing, notes::NoteRouter& router) noexcept
{
    pushed_ = 0;
    const int frames = ctx.frames > 0 ? ctx.frames : kBlockFrames;
    { // Fork 0.3.0: the tracker's phrase audition, on its own clock at the tempo (plays while stopped too).
        const double appf = ctx.bpm / (60.0 * sampleRate_);
        const double a0 = auditionPpq_, a1 = a0 + frames * appf;
        for (int t = 0; t < kTracks && auditionOff_ != 0; ++t)
            if ((auditionOff_ & (1u << t)) != 0)
            {
                notes::NoteEvent off {};
                off.track = static_cast<std::uint8_t>(t);
                off.kind = notes::NoteKind::AllOff;
                off.source = notes::NoteSource::Sequencer;
                if (router.push(off))
                    auditionOff_ &= ~(1u << t);
                else
                    break;
            }
        auditionPlayer_.process(a0, a1, appf, router);
        auditionPpq_ = a1;
    }

    const double p0 = ctx.ppqStart, p1 = ctx.ppqEnd;
    playing_ = ctx.playing && p1 > p0;
    if (! playing_)
    {
        tracker_.stop();
        if (! trackerStart_) // Developer 2026-12-08: STOP silences every track (a one-shot sample ignores an Off and
            stopChoke_ = (1u << kTracks) - 1; // would ring to its end); FX tails still ring out
        trackerStart_ = true;
        trackerRow_ = -1;
        pushStopChokes(router);
        return;
    }
    if (timing.preCount || ! trackerMode())
        return; // the transport plays the count-in; no song: nothing plays

    if (trackerStart_ || ctx.startedThisBlock)
    {
        tracker_.setPhraseTable(phrases_.data(), kPhraseInstruments);
        tracker_.setPhraseAll(phraseAll_.data());
        tracker_.start(p0);
        trackerStart_ = false;
        stopChoke_ = 0; // playing again: a STOP choke the router refused is dropped
    }
    tracker_.collect(p0, p1, (p1 - p0) / frames, router);
    trackerRow_ = tracker_.rowAt(p0);
}
} // namespace engine::seq
