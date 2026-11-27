#include "engine/sources/SourceBank.h"

namespace engine::sources
{
SourceBank::SourceBank() noexcept = default;
SourceBank::~SourceBank() = default;

void SourceBank::prepare(double sampleRate, int maxBlock)
{
    envelopes_.prepare(sampleRate);
    for (int t = 0; t < kTracks; ++t)
    {
        auto& s = sample_[idx(t)];
        s.attach(&envelopes_, t);
        s.prepare(sampleRate, maxBlock);
        thru_[idx(t)].setActive(types_[idx(t)] == notes::TrackType::Thru);
        thru_[idx(t)].prepare(sampleRate);
    }
}

void SourceBank::push(const notes::NoteEvent& e) noexcept
{
    const int t = e.track;
    switch (types_[idx(t)])
    {
        case notes::TrackType::Sample: sample_[idx(t)].push(e); return;
        case notes::TrackType::Thru: return; // no notes: the input plays
        case notes::TrackType::Midi:
        case notes::TrackType::As1:
        case notes::TrackType::Plugin:
            if (auto* sink = noteSinks_[idx(t)]; sink != nullptr)
                sink->push(e);
            return;
    }
}

void SourceBank::setType(int track, notes::TrackType type) noexcept
{
    auto& current = types_[idx(track)];
    if (type == current)
        return;
    if (current == notes::TrackType::Sample)
        sample_[idx(track)].stop();
    else if (notes::isNoteTrack(current))
        if (auto* sink = noteSinks_[idx(track)]; sink != nullptr)
            sink->allNotesOff(0);
    current = type;
    thru_[idx(track)].setActive(type == notes::TrackType::Thru);
}

void SourceBank::setInput(int track, int inputCode) noexcept { thru_[idx(track)].setInput(inputCode); }

bool SourceBank::render(int track, const float* const* in, int numIn, float* l, float* r) noexcept
{
    bool wrote = sample_[idx(track)].render(l, r); // a SAMPLE note keeps fading after a type change
    if (thru_[idx(track)].render(in, numIn, l, r, wrote))
        wrote = true;
    return wrote;
}
} // namespace engine::sources
