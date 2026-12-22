#include "engine/midi_rt/LatencyProbe.h"

#include "engine/Block.h"
#include "model/Enums.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace engine::midi_rt
{
namespace
{
constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);

std::uint8_t u8(int v) noexcept { return static_cast<std::uint8_t>(v); }

int instrumentOf(const notes::NoteEvent& e) noexcept
{
    float v = 0.0f;
    if (e.locks == nullptr || e.locks->values == nullptr || ! e.locks->get(kInstr, v))
        return -1;
    return static_cast<int>(v + 0.5f);
}

// The settings a running measurement depends on (a change cancels it): where the ping goes, what it plays and
// where the reply is heard.
bool sameAddress(const voice::PoolMidi& a, const voice::PoolMidi& b) noexcept
{
    return a.on == b.on && a.portMask == b.portMask && a.hostMask == b.hostMask && a.channel == b.channel && a.transpose == b.transpose &&
           a.audioIn == b.audioIn && a.program == b.program && a.bankMsb == b.bankMsb && a.bankLsb == b.bankLsb;
}

// The LINE IN sides an AUDIO IN setting listens on: bit 0 L, bit 1 R (OFF: none).
unsigned sidesOf(std::uint8_t audioIn) noexcept
{
    switch (audioIn)
    {
        case 1: return 3u;
        case 2: return 1u;
        case 3: return 2u;
        default: return 0u;
    }
}

std::int64_t framesOf(double seconds, double rate) noexcept { return static_cast<std::int64_t>(std::lround(seconds * rate)); }
} // namespace

void LatencyProbe::prepare(double sampleRate) noexcept
{
    rate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    floorFrames_ = framesOf(kFloorS, rate_);
    noteFrames_ = framesOf(kNoteS, rate_);
    timeoutFrames_ = framesOf(kTimeoutS, rate_);
    spacingFrames_ = framesOf(kNoteS + kGapS, rate_);
    quietFrames_ = framesOf(kQuietS, rate_);
    windowFrames_ = framesOf(kFloorWindowS, rate_);
    quietWaitFrames_ = framesOf(kQuietWaitS, rate_);
    request_ = queued_ = kNoRequest;
    listening_ = false;
    // A ping's Off still owed (MidiStage::prepare ended it, refused): kept, sent by the next block (Ending reports
    // the cancel once it is out).
    state_ = onPorts_ != 0 ? State::Ending : State::Idle;
    pending_ = Result {instrument_, kCancelled, 0};
}

float LatencyProbe::level(const Block& b, int i) const noexcept
{
    auto side = [&](int c) noexcept {
        if (b.inputs == nullptr || c >= b.numInputs || b.inputs[c] == nullptr)
            return 0.0f;
        return std::fabs(b.inputs[c][i]);
    };
    switch (midi_.audioIn)
    {
        case 2: return side(0); // LEFT
        case 3: return side(1); // RIGHT
        default: return std::max(side(0), side(1)); // STEREO
    }
}

bool LatencyProbe::sendOff(std::int64_t at, OutScheduler& sched) noexcept
{
    for (std::uint32_t left = onPorts_, p = 0; left != 0; ++p, left >>= 1)
        if ((left & 1u) != 0 && sched.message(static_cast<int>(p), u8(0x80 | onChannel_), onKey_, 0, 3, at))
            onPorts_ &= ~(1u << p);
    return onPorts_ == 0;
}

void LatencyProbe::sendOn(std::int64_t at, OutScheduler& sched) noexcept
{
    onChannel_ = u8(midi_.channel & (kChannels - 1));
    onKey_ = key_;
    for (std::uint32_t left = ports_, p = 0; left != 0; ++p, left >>= 1)
        if ((left & 1u) != 0 && sched.message(static_cast<int>(p), u8(0x90 | onChannel_), onKey_, u8(kVelocity), 3, at))
            onPorts_ |= 1u << p;
}

bool LatencyProbe::cancelWanted(const Block& b) const noexcept
{
    if (b.busy || b.abort)
        return true;
    const voice::PoolMidi* m = b.lookup != nullptr ? b.lookup->get(instrument_) : nullptr;
    if (m == nullptr || ! sameAddress(*m, midi_))
        return true;
    // A live note (pads, MIDI in, the tracker's audition) on the slot — or on another MIDI slot whose note shares the
    // probe's port + channel (same key: one Off would end both) or whose return listens on a LINE IN side the probe
    // listens on (its sound would be taken as the reply).
    for (const auto& e : b.events)
    {
        if (e.kind != notes::NoteKind::On)
            continue;
        const int i = instrumentOf(e);
        if (i == instrument_)
            return true;
        const voice::PoolMidi* o = b.lookup->get(i);
        if (o == nullptr)
            continue; // a sample / plug-in slot, or none
        if ((o->channel & (kChannels - 1)) == (midi_.channel & (kChannels - 1)) && (b.portsOf(*o) & ports_) != 0)
            return true;
        if ((sidesOf(o->audioIn) & sidesOf(midi_.audioIn)) != 0)
            return true;
    }
    return false;
}

bool LatencyProbe::start(const Block& b, int instrument, PoolMidiOut& pool, OutScheduler& sched, Result& out) noexcept
{
    const voice::PoolMidi* m = b.lookup != nullptr ? b.lookup->get(instrument) : nullptr;
    const std::uint32_t ports = m != nullptr ? pool.ports(*m) : 0u;
    if (b.busy || m == nullptr || m->audioIn == 0 || ports == 0)
    {
        out = Result {instrument, kRefused, 0};
        return true;
    }
    instrument_ = instrument;
    midi_ = *m;
    ports_ = ports;
    const int key = 60 + m->transpose;
    key_ = u8(key < 0 ? 0 : (key > 127 ? 127 : key));
    programDone_ = pool.prepareProbe(midi_, b.start, sched);
    state_ = State::Floor;
    floorLeft_ = floorFrames_;
    floorPeak_ = -1.0f;
    windowLeft_ = windowFrames_;
    windowPeak_ = 0.0f;
    quiet_ = 0;
    pings_ = hits_ = 0;
    listening_ = false;
    onPorts_ = 0;
    return false;
}

void LatencyProbe::finish(Result& out) noexcept
{
    // The median of the hits (an even count: the mean of the middle two).
    std::array<std::int64_t, kPings> h = hitFrames_;
    for (int i = 1; i < hits_; ++i)
        for (int j = i; j > 0 && h[static_cast<std::size_t>(j - 1)] > h[static_cast<std::size_t>(j)]; --j)
            std::swap(h[static_cast<std::size_t>(j - 1)], h[static_cast<std::size_t>(j)]);
    double median = 0.0;
    if (hits_ > 0)
        median = hits_ % 2 != 0 ? static_cast<double>(h[static_cast<std::size_t>(hits_ / 2)])
                                : 0.5 * static_cast<double>(h[static_cast<std::size_t>(hits_ / 2 - 1)] +
                                                            h[static_cast<std::size_t>(hits_ / 2)]);
    out = Result {instrument_, hits_, static_cast<int>(std::lround(median * 10000.0 / rate_))};
    state_ = State::Idle;
}

bool LatencyProbe::process(const Block& b, PoolMidiOut& pool, OutScheduler& sched, Result& out) noexcept
{
    const std::int64_t end = b.start + kBlockFrames;
    if (state_ == State::Idle)
    {
        int want = request_ != kNoRequest ? request_ : queued_;
        request_ = queued_ = kNoRequest;
        if (want < 0)
            return false; // a cancel with nothing running
        return start(b, want, pool, sched, out);
    }
    if (state_ != State::Ending)
    {
        bool cancel = false;
        if (request_ != kNoRequest) // MEASURE again on the same slot goes on; another slot / −1 cancels
        {
            cancel = request_ != instrument_;
            if (request_ >= 0 && cancel)
                queued_ = request_; // another slot: it starts once this one has ended
            request_ = kNoRequest;
        }
        if (cancel || cancelWanted(b))
        {
            pending_ = Result {instrument_, kCancelled, 0};
            state_ = State::Ending;
            listening_ = false;
        }
    }
    if (state_ == State::Ending)
    {
        if (! sendOff(b.start, sched))
            return false; // refused (the block is full): again next block
        out = pending_;
        state_ = State::Idle;
        return true;
    }
    if (! programDone_)
        programDone_ = pool.prepareProbe(midi_, b.start, sched);

    if (state_ == State::Floor)
    {
        // The floor = the quietest 10 ms window's peak: steady noise reads as its peak, a passing sound (the tail of
        // a cancelled measurement's reply, a knock) does not raise the threshold.
        for (int i = 0; i < kBlockFrames; ++i)
            windowPeak_ = std::max(windowPeak_, level(b, i));
        windowLeft_ -= kBlockFrames;
        floorLeft_ -= kBlockFrames;
        if (windowLeft_ <= 0 || floorLeft_ <= 0)
        {
            floorPeak_ = floorPeak_ < 0.0f ? windowPeak_ : std::min(floorPeak_, windowPeak_);
            windowPeak_ = 0.0f;
            windowLeft_ = windowFrames_;
        }
        if (floorLeft_ > 0)
            return false;
        const float margin = std::pow(10.0f, kMarginDb / 20.0f), minimum = std::pow(10.0f, kMinDbfs / 20.0f);
        threshold_ = std::max(floorPeak_ * margin, minimum);
        quiet_ = 0; // the first ping waits for 20 ms under the threshold too
        state_ = State::Pinging;
        nextPing_ = end; // the first ping at the next block's start
        return false;
    }

    // Pinging. 1. The next ping, once its time has come, the Off before is out and the input is quiet.
    if (! listening_ && onPorts_ == 0 && pings_ < kPings && b.start >= nextPing_ && programDone_)
    {
        if (quiet_ >= quietFrames_)
        {
            sendOn(b.start, sched);
            if (onPorts_ != 0)
            {
                onAt_ = b.start;
                offAt_ = b.start + noteFrames_;
                listening_ = true;
                ++pings_;
                nextPing_ = b.start + spacingFrames_;
            }
        }
        else if (b.start >= nextPing_ + quietWaitFrames_)
        {
            ++pings_; // the input never went quiet: a miss, not sent
            nextPing_ = b.start;
        }
    }
    // 2. The return input: the reply, and how long it has been quiet.
    for (int i = 0; i < kBlockFrames; ++i)
    {
        const float v = level(b, i);
        if (v > threshold_)
        {
            quiet_ = 0;
            // A reply cannot come back sooner than the output lead + 1 block (b.minReplyFrames): a transient
            // there is not the synth.
            if (listening_ && b.start + i - onAt_ >= b.minReplyFrames)
            {
                hitFrames_[static_cast<std::size_t>(hits_++)] = b.start + i - onAt_;
                listening_ = false;
            }
        }
        else
            ++quiet_;
    }
    if (listening_ && end - onAt_ > timeoutFrames_)
    {
        listening_ = false; // a miss
        nextPing_ = std::max(nextPing_, end);
    }
    // 3. The ping's Off, 100 ms after its On (refused: again next block).
    if (onPorts_ != 0 && offAt_ < end)
        sendOff(std::max(offAt_, b.start), sched);
    if (pings_ >= kPings && ! listening_ && onPorts_ == 0)
    {
        finish(out);
        return true;
    }
    return false;
}

void LatencyProbe::end(std::int64_t at, OutScheduler& sched) noexcept
{
    sendOff(at, sched); // a refused port stays in onPorts_ (sounding()): the next end() / block sends it
    state_ = onPorts_ != 0 ? State::Ending : State::Idle;
    pending_ = Result {instrument_, kCancelled, 0};
    request_ = queued_ = kNoRequest;
    listening_ = false;
}
} // namespace engine::midi_rt
