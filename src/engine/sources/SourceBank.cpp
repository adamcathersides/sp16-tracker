#include "engine/sources/SourceBank.h"

#include "model/Enums.h"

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

void SourceBank::setPoolPlugin(int slot, InstrumentSource* inst) noexcept
{
    if (slot < 0 || slot >= kPoolPlugins)
        return;
    auto& cur = poolPlugins_[static_cast<std::size_t>(slot)];
    if (cur == inst)
        return;
    cur = inst;
    for (auto& voices : poolHeld_) // its notes are gone with it
        for (auto& h : voices)
            if (h.slot == slot)
                h = {};
    for (auto& live : poolLive_)
        for (auto& n : live)
            if (n.slot == slot)
                n = {};
}

void SourceBank::setPoolOutput(int slot, int track) noexcept
{
    if (slot >= 0 && slot < kPoolPlugins)
        poolOut_[static_cast<std::size_t>(slot)] = static_cast<std::int8_t>(track >= 0 && track < kTracks ? track : -1);
}

void SourceBank::endPoolNote(int track, int frame, notes::NoteKind kind, int voice) noexcept
{
    for (int v = 0; v < kVoices; ++v)
    {
        if (voice >= 0 && v != voice)
            continue;
        auto& h = poolHeld_[idx(track)][static_cast<std::size_t>(v)];
        if (h.slot < 0)
            continue;
        if (auto* p = poolPlugin(h.slot); p != nullptr)
        {
            notes::NoteEvent off;
            off.track = static_cast<std::uint8_t>(track);
            off.kind = kind;
            off.frame = static_cast<std::uint8_t>(frame);
            off.noteId = h.noteId;
            off.semitones = h.semitones;
            off.voice = h.voice;
            off.source = notes::NoteSource::Sequencer;
            p->push(off);
        }
        h = {};
    }
}

bool SourceBank::routePool(const notes::NoteEvent& e) noexcept
{
    using notes::NoteKind;
    const int t = e.track & (kTracks - 1);
    const bool sequenced = e.source == notes::NoteSource::Sequencer; // the tracker's notes (the router gave them ids): one note per (track, voice)
    switch (e.kind)
    {
    case NoteKind::On:
    case NoteKind::Half:
    {
        int slot = -1;
        float v = 0.0f;
        constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
        if (e.locks != nullptr && e.locks->values != nullptr && e.locks->get(kInstr, v))
            slot = static_cast<int>(v);
        InstrumentSource* p = poolPlugin(slot);
        const int voice = e.voice < kVoices ? e.voice : 0;
        if (sequenced && e.kind == NoteKind::On)
            endPoolNote(t, e.frame, NoteKind::Off, voice); // this column's last plug-in note ends (a sample note too)
        if (p == nullptr)
            return false;
        notes::NoteEvent n = e;
        if (sequenced)
        {
            if (e.kind == NoteKind::On && voice == 0)
            {
                notes::NoteEvent stop; // the track's sample voice ends: the plug-in has the channel now
                stop.track = static_cast<std::uint8_t>(t);
                stop.kind = NoteKind::Choke;
                stop.frame = e.frame;
                sample_[idx(t)].push(stop);
            }
            n.noteId = nextPoolNoteId_++;
            if (nextPoolNoteId_ <= 0x40000000)
                nextPoolNoteId_ = 0x40000000;
            poolHeld_[idx(t)][static_cast<std::size_t>(voice)] = {static_cast<std::int16_t>(slot), n.noteId, n.semitones,
                                                                  static_cast<std::uint8_t>(voice)};
        }
        else
        {
            auto& live = poolLive_[idx(t)];
            auto* free = &live[0];
            bool found = false;
            for (auto& l : live)
                if (l.slot < 0)
                {
                    free = &l;
                    found = true;
                    break;
                }
            if (! found && free->slot >= 0) // full: the evicted note ends now, not silently
            {
                if (auto* q = poolPlugin(free->slot); q != nullptr)
                {
                    notes::NoteEvent off;
                    off.track = static_cast<std::uint8_t>(t);
                    off.kind = NoteKind::Off;
                    off.frame = e.frame;
                    off.noteId = free->noteId;
                    off.semitones = free->semitones;
                    off.voice = free->voice;
                    q->push(off);
                }
            }
            *free = {static_cast<std::int16_t>(slot), n.noteId, n.semitones, static_cast<std::uint8_t>(voice)};
        }
        p->push(n);
        return true;
    }
    case NoteKind::Off:
        if (sequenced) // a chord column's OFF: no id, only the voice; the sample / other sinks still see it too
        {
            endPoolNote(t, e.frame, NoteKind::Off, e.voice < kVoices ? e.voice : 0);
            return e.voice > 0; // a voice > 0 has no sample voice to end
        }
        if (! sequenced)
            for (auto& l : poolLive_[idx(t)])
                if (l.slot >= 0 && l.noteId == e.noteId)
                {
                    if (auto* p = poolPlugin(l.slot); p != nullptr)
                    {
                        notes::NoteEvent off = e;
                        off.semitones = l.semitones;
                        p->push(off);
                    }
                    l = {};
                    return true;
                }
        return false;
    case NoteKind::Choke:
    case NoteKind::AllOff:
        endPoolNote(t, e.frame, e.kind == NoteKind::Choke ? NoteKind::Choke : NoteKind::Off);
        for (auto& l : poolLive_[idx(t)])
            if (l.slot >= 0)
            {
                if (auto* p = poolPlugin(l.slot); p != nullptr)
                {
                    notes::NoteEvent off = e;
                    off.kind = e.kind == NoteKind::Choke ? NoteKind::Choke : NoteKind::Off;
                    off.noteId = l.noteId;
                    off.semitones = l.semitones;
                    p->push(off);
                }
                l = {};
            }
        return false; // the track's own source ends its notes too
    default:
        return false;
    }
}

void SourceBank::push(const notes::NoteEvent& e) noexcept
{
    const int t = e.track;
    if (routePool(e))
        return;
    switch (types_[idx(t)])
    {
        case notes::TrackType::Sample: sample_[idx(t)].push(e); return;
        case notes::TrackType::Thru: return; // no notes: the input plays
        case notes::TrackType::Midi:
        case notes::TrackType::As1:
        case notes::TrackType::Plugin:
            if (auto* inst = instruments_[idx(t)]; inst != nullptr)
            {
                inst->push(e);
                return;
            }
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
    else if (current == notes::TrackType::Plugin && instruments_[idx(track)] != nullptr)
        instruments_[idx(track)]->allNotesOff(0); // its release tail still renders (render: sounding)
    else if (notes::isNoteTrack(current))
        if (auto* sink = noteSinks_[idx(track)]; sink != nullptr)
            sink->allNotesOff(0);
    current = type;
    thru_[idx(track)].setActive(type == notes::TrackType::Thru);
}

void SourceBank::setInput(int track, int inputCode) noexcept { thru_[idx(track)].setInput(inputCode); }

void SourceBank::setInstrument(int track, InstrumentSource* inst, bool fade) noexcept
{
    auto& cur = instruments_[idx(track)];
    if (cur == inst)
        return;
    forget(inst); // an instrument coming back while it fades takes over from where it is
    if (cur != nullptr && fade)
    {
        cur->allNotesOff(0);
        auto& f = fading_[idx(track)];
        if (auto* oldest = f[kFading - 1]; oldest != nullptr && ctx_ != nullptr)
            oldest->drop(*ctx_);              // it is never rendered again: it lets go now, not when it is torn down
        for (int i = kFading - 1; i > 0; --i) // the oldest fade is dropped
            f[static_cast<std::size_t>(i)] = f[static_cast<std::size_t>(i - 1)];
        f[0] = cur;
    }
    cur = inst;
}

void SourceBank::forget(const InstrumentSource* inst) noexcept
{
    if (inst == nullptr)
        return;
    for (auto& f : fading_)
        for (auto& p : f)
            if (p == inst)
                p = nullptr;
}

int SourceBank::fadingInstruments(int track) const noexcept
{
    int n = 0;
    for (const auto* p : fading_[idx(track)])
        n += p != nullptr ? 1 : 0;
    return n;
}

bool SourceBank::sounding(int track) const noexcept
{
    const auto t = idx(track);
    if (sample_[t].sounding() || thru_[t].sounding())
        return true;
    if (instruments_[t] != nullptr && instruments_[t]->sounding())
        return true;
    for (int s = 0; s < kPoolPlugins; ++s) // fork: a pool plug-in playing on this track
        if (poolOut_[static_cast<std::size_t>(s)] == static_cast<int>(t) && poolPlugins_[static_cast<std::size_t>(s)] != nullptr &&
            poolPlugins_[static_cast<std::size_t>(s)]->sounding())
            return true;
    return fadingInstruments(track) > 0;
}

namespace
{
// Renders `inst` and writes (wrote = false) or adds its block into l/r. True = something was written.
bool renderInstrument(InstrumentSource& inst, const BlockContext& ctx, float* l, float* r, bool wrote) noexcept
{
    if (! wrote)
        return inst.render(ctx, l, r);
    alignas(16) float il[kBlockFrames];
    alignas(16) float ir[kBlockFrames];
    if (! inst.render(ctx, il, ir))
        return false;
    for (int i = 0; i < kBlockFrames; ++i)
    {
        l[i] += il[i];
        r[i] += ir[i];
    }
    return true;
}
} // namespace

bool SourceBank::render(int track, const float* const* in, int numIn, float* l, float* r) noexcept
{
    const auto t = idx(track);
    bool wrote = sample_[t].render(l, r); // a SAMPLE note keeps fading after a type change
    if (thru_[t].render(in, numIn, l, r, wrote))
        wrote = true;
    static const BlockContext kIdle {};
    const BlockContext& ctx = ctx_ != nullptr ? *ctx_ : kIdle;
    if (auto* inst = instruments_[t];
        inst != nullptr && (types_[t] == notes::TrackType::Plugin || inst->sounding()))
        wrote = renderInstrument(*inst, ctx, l, r, wrote) || wrote;
    for (auto& f : fading_[t])
    {
        if (f == nullptr)
            continue;
        wrote = renderInstrument(*f, ctx, l, r, wrote) || wrote;
        if (! f->sounding())
            f = nullptr;
    }
    // Fork, tracker-first M3: the pool's plug-ins whose OUTPUT TRACK this is (rendered every block, as a PLUGIN
    // track's instrument: a plug-in may need its blocks to answer edits, and its tails ring).
    for (int s = 0; s < kPoolPlugins; ++s)
        if (auto* p = poolPlugins_[static_cast<std::size_t>(s)]; p != nullptr && poolOut_[static_cast<std::size_t>(s)] == static_cast<int>(t))
            wrote = renderInstrument(*p, ctx, l, r, wrote) || wrote;
    return wrote;
}
} // namespace engine::sources
