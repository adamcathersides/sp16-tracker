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
    const auto resolved = locks_.resolve(base_, 0, nullptr, nullptr); // held locks stay on the sounding note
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

bool SampleInstrument::applySlice(voice::PlaybackParams& p, int slice) const noexcept
{
    if (slice < 0)
        return true;
    voice::SliceRegion r;
    if (! voice::sliceRegion(sliceMap_, voice_.sample() != nullptr ? voice_.sample()->frames : 0, slice, r))
        return false;
    p.region.start = r.start;
    p.region.loopStart = r.start; // the loop runs inside the slice (SLC-004), from the slice start (our choice)
    p.region.length = r.end - r.start;
    return true;
}

voice::PlaybackParams SampleInstrument::withNoteSlice(voice::PlaybackParams p) const noexcept
{
    if (noteSlice_ >= 0 && voice_.mainActive())
        applySlice(p, noteSlice_);
    return p;
}

const notes::LockSet* SampleInstrument::instrumentEnvelope(const voice::PoolSettings& ps, const notes::LockSet* in) noexcept
{
    if (ps.volume >= 127 && ! ps.envelope)
        return in;
    // The note's own locks first (a step's lock wins), then the instrument's level and envelope where it has none.
    envLocks_ = in != nullptr ? *in : notes::LockSet {};
    if (in != nullptr && in->values != nullptr)
        std::copy(in->values, in->values + model::kLockSlotCount, envValues_.begin());
    else
        envValues_.fill(0.0f);
    auto set = [&](model::LockSlot slot, int value) {
        const int s = static_cast<int>(slot);
        if (((envLocks_.mask >> s) & 1u) != 0)
            return;
        envLocks_.mask |= std::uint64_t {1} << s;
        envValues_[static_cast<std::size_t>(s)] = static_cast<float>(value);
    };
    if (ps.volume < 127)
        set(model::LockSlot::Velocity, ps.volume);
    if (ps.envelope)
    {
        set(model::LockSlot::Attack, ps.attack);
        set(model::LockSlot::Hold, ps.hold);
        set(model::LockSlot::Release, ps.release);
    }
    envLocks_.values = envValues_.data();
    return &envLocks_;
}

void SampleInstrument::push(const notes::NoteEvent& e) noexcept
{
    if (bank_ == nullptr)
        return;
    const int frame = clampFrame(e.frame);
    const std::uint64_t mask = e.locks != nullptr ? e.locks->mask : 0;
    const float* values = e.locks != nullptr ? e.locks->values : nullptr;
    const std::uint8_t* change = e.locks != nullptr ? e.locks->change : nullptr;
    switch (e.kind)
    {
        case NoteKind::On:
        {
            voice::PlaybackParams params = locks_.resolve(base_, mask, values, change);
            basePitch_ = params.pitchCents;
            // Fork (tracker): the step's pool instrument plays its buffer with the instrument's own settings
            // (tracker-first M2: region, loop, reverse, pitch offset, gain; no slice, no stretch).
            const voice::SampleBuffer* own = nullptr;
            const voice::PoolSettings* ps = nullptr;
            constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
            if (pool_ != nullptr && values != nullptr && ((mask >> kInstr) & 1u) != 0)
            {
                const int i = static_cast<int>(values[kInstr] + 0.5f);
                own = i >= 0 && i < poolSize_ ? pool_[i] : nullptr;
                ps = own != nullptr && poolSettings_ != nullptr ? &poolSettings_[i] : nullptr;
            }
            const int slice = own != nullptr ? -1 : resolveSlice(e, mask, values, change);
            notes::NoteEvent hit = e;
            if (own != nullptr)
            {
                params.region = ps != nullptr ? ps->region : voice::Region {};
                params.stretch = voice::StretchMode::Off;
                if (ps != nullptr && ps->slices >= 2) // M2.3: the note picks a slice, untransposed
                {
                    const int n = e.semitones;
                    if (n < 0 || n >= ps->slices)
                        return; // no such slice: silent
                    const auto r = params.region.clamp(own->frames);
                    const std::int64_t each = r.length / ps->slices;
                    if (each < 1)
                        return;
                    params.region.start = r.start + each * n;
                    params.region.length = n == ps->slices - 1 ? r.end() - params.region.start : each;
                    params.region.loopStart = params.region.start;
                    hit.semitones = 0;
                }
                if (ps != nullptr)
                {
                    params.pitchCents += ps->pitchCents;
                    hit.locks = instrumentEnvelope(*ps, e.locks); // M2.2: its volume and envelope as envelope locks
                }
            }
            else if (! applySlice(params, slice))
                return; // the slice does not exist on this grid: no note
            bank_->trigger(hit, hit.gate);
            if (numStarts_ == kMaxStarts)
                --numStarts_; // the last one is replaced (TrackVoice keeps 8 events per block too)
            Start& s = starts_[static_cast<std::size_t>(numStarts_++)];
            s.frame = static_cast<std::uint8_t>(frame);
            s.cents = static_cast<float>(hit.semitones) * voice::kPitchCentsPerUnit;
            s.params = params;
            s.slice = static_cast<std::int8_t>(slice);
            s.sample = own;
            return;
        }
        case NoteKind::Half: // SEQ-011: the envelope restarts on the sounding voice, the sample continues
            if (! voice_.mainActive() && numStarts_ == 0)
                return;
            bank_->trigger(e, e.gate);
            if (mask != 0)
            {
                const auto resolved = locks_.resolve(base_, mask, values, change);
                basePitch_ = resolved.pitchCents;
                voice_.update(withNoteSlice(resolved));
            }
            return;
        case NoteKind::LockOnly:
            bank_->trigger(e, false);
            if (mask != 0)
            {
                const auto resolved = locks_.resolve(base_, mask, values, change);
                basePitch_ = resolved.pitchCents;
                voice_.update(withNoteSlice(resolved));
            }
            return;
        case NoteKind::Off:
        case NoteKind::AllOff: bank_->trigger(e, false); return; // ignored unless that note was started gated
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
