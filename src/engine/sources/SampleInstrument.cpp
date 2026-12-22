#include "engine/sources/SampleInstrument.h"

#include "dsp/BlockOps.h"
#include "model/Enums.h"

#include <algorithm>
#include <cstring>

namespace engine::sources
{
namespace
{
using notes::NoteKind;
using notes::NoteSource;
constexpr float kFadeMs = voice::TrackVoice::kFadeMs; // TRK-002 / TRK-020: 2 ms

std::uint8_t clampFrame(int f) noexcept
{
    return static_cast<std::uint8_t>(f < 0 ? 0 : (f > kBlockFrames - 1 ? kBlockFrames - 1 : f));
}
} // namespace

SampleInstrument::SampleInstrument() noexcept = default;
SampleInstrument::~SampleInstrument() = default;

void SampleInstrument::prepare(double sampleRate, int maxBlock)
{
    voice_.prepare(sampleRate, maxBlock);
    locks_.reset();
    numStarts_ = 0;
}

void SampleInstrument::attach(mod::AmpEnvelopeBank* bank, int lane) noexcept
{
    bank_ = bank;
    lane_ = lane;
}

void SampleInstrument::stop() noexcept
{
    voice_.stop(0, kFadeMs); // the sounding note fades out (the envelope keeps applying while it does)
    numStarts_ = 0;
}

void SampleInstrument::setPlayback(const voice::PlaybackParams& p) noexcept
{
    base_ = p;
    if (poolNote() >= 0)
        return; // the sounding note plays its instrument's settings, not the track's
    const auto resolved = locks_.resolve(base_, 0, nullptr, nullptr); // held locks stay on the sounding note
    basePitch_ = resolved.pitchCents;
    voice_.update(withNoteSlice(resolved));
}

const voice::PlaybackParams& SampleInstrument::noteBase() const noexcept
{
    const int i = poolNote();
    return i >= 0 ? poolSettings_[i].playback : base_;
}

const voice::SliceMap* SampleInstrument::noteMap() const noexcept
{
    const int i = poolNote();
    return i >= 0 ? &poolSettings_[i].slices : sliceMap_;
}

std::int64_t SampleInstrument::noteFrames() const noexcept
{
    const int i = poolNote();
    const voice::SampleBuffer* b = i >= 0 ? pool_[i] : voice_.sample();
    return b != nullptr ? b->frames : 0;
}

void SampleInstrument::usePoolEnvelope(const voice::PoolSettings* ps) noexcept
{
    if (ps != nullptr)
    {
        if (! laneHasPoolEnv_)
            trackEnv_ = bank_->params(lane_);
        laneHasPoolEnv_ = true;
        bank_->setLaneParams(lane_, ps->env);
    }
    else if (laneHasPoolEnv_)
    {
        laneHasPoolEnv_ = false;
        bank_->setLaneParams(lane_, trackEnv_);
    }
}

void SampleInstrument::poolChanged(int index) noexcept
{
    if (index < 0 || index != poolNote() || bank_ == nullptr)
        return;
    usePoolEnvelope(&poolSettings_[index]); // from its next segment (AmpEnvelopeBank)
    const auto resolved = locks_.resolve(noteBase(), 0, nullptr, nullptr);
    basePitch_ = resolved.pitchCents;
    voice_.update(withNoteSlice(resolved));
}

// The slice an On plays (−1 = the track's region). A slice lock with change Hold / Glide stays for the following
// notes (SEQ-021); a REPEAT hit replays the last pad's slice (REPEAT in SLICE pad mode; our choice).
int SampleInstrument::resolveSlice(const notes::NoteEvent& e, std::uint64_t mask, const float* values,
                                   const std::uint8_t* change) noexcept
{
    constexpr std::uint64_t bit = std::uint64_t {1} << voice::kLockSlotSlice;
    int slice = heldSlice_;
    if (values != nullptr && (mask & bit) != 0)
    {
        const float v = values[voice::kLockSlotSlice];
        slice = v < 0.0f ? -1 : static_cast<int>(v + 0.5f);
        const bool hold = change != nullptr && change[voice::kLockSlotSlice] != 0;
        heldSlice_ = hold ? slice : -1;
    }
    if (e.source == NoteSource::Pad)
        liveSlice_ = (mask & bit) != 0 ? slice : -1;
    else if (e.source == NoteSource::Repeat && (mask & bit) == 0)
        slice = liveSlice_;
    return slice;
}

bool SampleInstrument::applySlice(voice::PlaybackParams& p, int slice, const voice::SliceMap* map,
                                  std::int64_t frames) const noexcept
{
    if (slice < 0)
        return true;
    voice::SliceRegion r;
    if (! voice::sliceRegion(map, frames, slice, r))
        return false;
    p.region.start = r.start;
    p.region.loopStart = r.start; // the loop runs inside the slice (SLC-004), from the slice start (our choice)
    p.region.length = r.end - r.start;
    return true;
}

voice::PlaybackParams SampleInstrument::withNoteSlice(voice::PlaybackParams p) const noexcept
{
    if (noteSlice_ >= 0 && voice_.mainActive())
        applySlice(p, noteSlice_, noteMap(), noteFrames());
    return p;
}

void SampleInstrument::push(const notes::NoteEvent& e) noexcept
{
    if (bank_ == nullptr || e.voice != 0)
        return; // a chord phrase's columns 2–4 (voice > 0) are for plug-ins / MIDI; the sample plays column 0
    const int frame = clampFrame(e.frame);
    const std::uint64_t mask = e.locks != nullptr ? e.locks->mask : 0;
    const float* values = e.locks != nullptr ? e.locks->values : nullptr;
    const std::uint8_t* change = e.locks != nullptr ? e.locks->change : nullptr;
    switch (e.kind)
    {
        case NoteKind::On:
        {
            // Fork (tracker): the step's pool instrument plays its buffer with the instrument's whole sound (P1 one
            // pool): its playback settings with the note's locks on top, its slice table, its envelope on this lane.
            const voice::SampleBuffer* own = nullptr;
            const voice::PoolSettings* ps = nullptr;
            int pool = -1;
            constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
            if (pool_ != nullptr && values != nullptr && ((mask >> kInstr) & 1u) != 0)
            {
                const int i = static_cast<int>(values[kInstr] + 0.5f);
                if (i >= 0 && i < poolSize_ && poolSettings_[i].midi.on)
                {
                    // fork (0.10.0): a MIDI slot's note goes out as MIDI (pool MIDI sender), no sample voice; like
                    // any new note on the track it cuts the track's sounding sample (one voice per track).
                    choke(frame);
                    return;
                }
                own = i >= 0 && i < poolSize_ ? pool_[i] : nullptr;
                if (own != nullptr)
                    ps = &poolSettings_[i], pool = i;
            }
            voice::PlaybackParams params = locks_.resolve(ps != nullptr ? ps->playback : base_, mask, values, change);
            basePitch_ = params.pitchCents;
            int slice = resolveSlice(e, mask, values, change);
            notes::NoteEvent hit = e;
            if (ps != nullptr && slice < 0 && ps->sliceNotes) // SLICED: the note picks the slice, untransposed
            {
                slice = e.semitones;
                if (slice < 0)
                    return; // below C-4: no slice
                hit.semitones = 0;
            }
            if (! applySlice(params, slice, ps != nullptr ? &ps->slices : sliceMap_,
                             ps != nullptr ? own->frames : (voice_.sample() != nullptr ? voice_.sample()->frames : 0)))
                return; // the slice does not exist on this grid: no note
            usePoolEnvelope(ps);
            bank_->trigger(hit, hit.gate);
            if (numStarts_ == kMaxStarts)
                --numStarts_; // the last one is replaced (TrackVoice keeps 8 events per block too)
            Start& s = starts_[static_cast<std::size_t>(numStarts_++)];
            s.frame = static_cast<std::uint8_t>(frame);
            s.cents = static_cast<float>(hit.semitones) * voice::kPitchCentsPerUnit;
            s.params = params;
            s.slice = static_cast<std::int8_t>(slice);
            s.sample = own;
            s.pool = static_cast<std::int16_t>(pool);
            return;
        }
        case NoteKind::Half: // SEQ-011: the envelope restarts on the sounding voice, the sample continues
            if (! voice_.mainActive() && numStarts_ == 0)
                return;
            bank_->trigger(e, e.gate);
            if (mask != 0)
            {
                const auto resolved = locks_.resolve(noteBase(), mask, values, change);
                basePitch_ = resolved.pitchCents;
                voice_.update(withNoteSlice(resolved));
            }
            return;
        case NoteKind::LockOnly:
            bank_->trigger(e, false);
            if (mask != 0)
            {
                const auto resolved = locks_.resolve(noteBase(), mask, values, change);
                basePitch_ = resolved.pitchCents;
                voice_.update(withNoteSlice(resolved));
            }
            return;
        case NoteKind::Off:
        case NoteKind::AllOff: bank_->trigger(e, false); return; // ignored unless gated — but the song's OFF (sequencer) always releases
        case NoteKind::Choke: choke(frame); return;
        case NoteKind::Bend:
        case NoteKind::Pressure:
        case NoteKind::Cc:
        case NoteKind::Expr: return; // the sample voice has no per-note expression
    }
}

void SampleInstrument::allNotesOff(int frame) noexcept
{
    if (bank_ != nullptr)
        bank_->release(lane_, clampFrame(frame));
}

void SampleInstrument::choke(int frame) noexcept
{
    const int f = clampFrame(frame);
    int kept = 0; // starts at or before the choke frame never sound; later ones (a re-hit) still do
    for (int i = 0; i < numStarts_; ++i)
        if (starts_[static_cast<std::size_t>(i)].frame > f)
            starts_[static_cast<std::size_t>(kept++)] = starts_[static_cast<std::size_t>(i)];
    numStarts_ = kept;
    if (voice_.active() || kept != 0)
        voice_.stop(f, kFadeMs);
}

int SampleInstrument::masterTempoStarts() const noexcept
{
    int n = voice_.masterTempoStarts();
    if (! voice_.hasSampleForStarts())
        return n;
    for (int i = 0; i < numStarts_; ++i)
    {
        const auto& p = starts_[static_cast<std::size_t>(i)].params;
        if (! p.bypass && p.stretch == voice::StretchMode::MasterTempo)
            ++n;
    }
    return n;
}

bool SampleInstrument::render(float* l, float* r) noexcept
{
    if (numStarts_ != 0 && voice_.sample() == nullptr && ! voice_.active())
    {
        // Nothing to play (no sample): the track stays silent (and inactive) this block — unless a start brings its
        // own buffer (fork: a pool instrument plays on a track without a sample of its own).
        bool own = false;
        for (int i = 0; i < numStarts_; ++i)
            own = own || starts_[static_cast<std::size_t>(i)].sample != nullptr;
        if (! own)
            numStarts_ = 0;
    }
    // A deferred MASTER TEMPO start (the priming budget was spent) plays at frame 0 of this block: the track is voiced.
    const bool voiced = voice_.active() || voice_.deferred() || numStarts_ != 0;
    if (! voiced || bank_ == nullptr)
    {
        if (bank_ != nullptr && ! bank_->finished(lane_))
            bank_->reset(lane_); // events for a silent track (a release, a lock) must not reach the next note
        return false;
    }
    std::memset(tailL_, 0, sizeof(tailL_));
    std::memset(tailR_, 0, sizeof(tailR_));
    if (numStarts_ != 0)
    {
        // The envelope first: the gain just before each start frame is the old note's tail gain (PLY-042).
        const float before = bank_->currentGain(lane_);
        bank_->renderGain(lane_, gain_);
        for (int i = 0; i < numStarts_; ++i)
        {
            const Start& s = starts_[static_cast<std::size_t>(i)];
            voice_.start(s.params, s.cents, s.frame, s.frame > 0 ? gain_[s.frame - 1] : before, s.sample);
            noteSlice_ = s.slice; // later knob changes keep the sounding slice's region
            poolNote_ = s.pool;
        }
        numStarts_ = 0;
        voice_.render(l, r, tailL_, tailR_);
        dsp::multiply(l, gain_, kBlockFrames);
        dsp::multiply(r, gain_, kBlockFrames);
    }
    else
    {
        voice_.render(l, r, tailL_, tailR_);
        bank_->process(lane_, l, r);
    }
    dsp::add(l, tailL_, kBlockFrames);
    dsp::add(r, tailR_, kBlockFrames);
    if (! voice_.active() && ! voice_.deferred())
        bank_->reset(lane_); // the note is over (sample end, choke, stop, no sample): nothing left to shape
    else if (voice_.mainActive() && bank_->finished(lane_))
        voice_.stop(0, 0.1f); // the envelope ended (silent from here): free the voice next block
    return true;
}
} // namespace engine::sources
