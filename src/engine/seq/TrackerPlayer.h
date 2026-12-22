// Fork, tracker-first (docs/tracker/DESIGN-v2.md §4): plays the tracker song. The song arrives as a SongImage (built
// on the message thread from model::TrackerSong, installed by pointer like PatternData): the order list's patterns
// laid end to end, each a list of row events. Row r of the song sits at startPpq + r / lpb (quarter notes), moved by
// its cell's delay (1/24 row). collect() sends every event whose time is in [p0, p1) to the sink, in row order:
//   note       On, semitones = note − 60 (C-4 plays the sample as recorded), key = note, velocity from the volume
//              column (none = 127), INSTRUMENT lock = the cell's instrument (a pool instrument plays on any track);
//              an instrument with a phrase (PhraseImage) starts the phrase on that track instead
//   OFF / CUT  AllOff / Choke on the track (and its phrase stops)
// At the end of the order list the song loops. Real-time: no allocation, lock sets owned by the image.
// Fork, ARRANGER LOOP / JUMP (0.3.0): an image may name a loop range of song rows (SongImage::loopStart / loopEnd):
// once the play position reaches the range's end it goes back to its start (playing from outside the range, it plays
// on, wrapping at the song's end, until it enters it). locate() moves the play position to a song row at the next
// row tick (playing) or makes it the next start's row (stopped). The player keeps an anchor (the song row playing at
// startPpq_); rowAt() / collect() walk the rows from it, so the playhead and the events agree.
#pragma once

#include "core/Limits.h"
#include "engine/notes/NoteEvent.h"
#include "engine/seq/PhrasePlayer.h"
#include "engine/seq/ScenePatternSwitcher.h"
#include "engine/voice/PoolSettings.h"
#include "engine/voice/SliceMap.h"
#include "fx/EffectDescriptor.h"
#include "model/Enums.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace model
{
struct TrackerSong;
struct TrackerInstrument;
}

namespace engine::seq
{
struct SongEvent
{
    std::int32_t row = 0; // song row (from the start of the order list)
    std::uint8_t track = 0;
    std::int8_t note = -1;       // MIDI 0–119, −2 OFF, −3 CUT
    std::int16_t instrument = -1; // 0–127, −1 = none (the track's own sound); buildSong fills a note's empty INS with
                                  // its track's last instrument (classic tracker)
    std::uint8_t velocity = 127;
    std::int8_t delay = 0;        // 1/24 row
    std::int16_t slice = -1;      // Sxx: play from slice xx (0-based) of the instrument's table, −1 = none
    std::int8_t phrase = -1;      // Zxx (fork 0.3.0): −1 = the instrument's phrase (PHRASE screen), −2 = Z00 plain
                                  // hit, 0–15 = Z01–Z16 = that phrase of the instrument
    static constexpr std::int8_t kPhraseDefault = -1, kPhraseNone = -2;
    // Controls that hold until changed (Developer 2026-12-12); an event may carry only these (note −1):
    std::int16_t level = -1;      // VOL: the track's instrument level 0–128 (128 = unity), −1 = no change
    std::int16_t send = -1;       // Wxx: the track's SEND AMOUNT 0–127, −1 = no change
    std::uint32_t locks = 0;      // index into SongImage::lockSets (the INSTRUMENT lock), or kNoLocks
    static constexpr std::uint32_t kNoLocks = 0xFFFFFFFFu;
};

struct SongImage
{
    int lpb = 4;
    std::int32_t totalRows = 0;         // the order list's rows (0 = an empty song: silent)
    std::vector<SongEvent> events;      // sorted by row, then track
    std::vector<notes::LockSet> lockSets;
    std::vector<std::array<float, model::kLockSlotCount>> lockValues; // lockSets[i].values → lockValues[i]
    std::vector<std::int32_t> orderStart; // song row where each order entry starts (for the screen's position)
    std::int16_t livePattern = -1; // fork, P3c: the pattern this image loops (JAM's queue), −1 = the song (order list)
    // Fork, ARRANGER LOOP: song rows [loopStart, loopEnd) repeat once reached; loopEnd ≤ loopStart = no loop.
    std::int32_t loopStart = 0, loopEnd = 0;

    // Message thread: one lock set per event with an instrument (pointers fixed once the vectors are final).
    void finish()
    {
        lockSets.clear();
        lockValues.clear();
        lockSets.reserve(events.size()); // rt-ok: message thread (buildSong)
        lockValues.reserve(events.size()); // rt-ok: message thread (buildSong)
        constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
        for (auto& e : events)
        {
            if (e.instrument < 0)
            {
                e.locks = SongEvent::kNoLocks;
                continue;
            }
            lockValues.emplace_back(); // rt-ok: message thread (buildSong)
            lockValues.back().fill(0.0f);
            lockValues.back()[static_cast<std::size_t>(kInstr)] = static_cast<float>(e.instrument);
            notes::LockSet s {};
            s.mask = std::uint64_t {1} << kInstr;
            if (e.slice >= 0) // Sxx: the sample starts at that slice (a SLICE lock, as SLICE pads)
            {
                lockValues.back()[static_cast<std::size_t>(voice::kLockSlotSlice)] = static_cast<float>(e.slice);
                s.mask |= std::uint64_t {1} << voice::kLockSlotSlice;
            }
            lockSets.push_back(s); // rt-ok: message thread (buildSong)
            e.locks = static_cast<std::uint32_t>(lockSets.size() - 1);
        }
        for (std::size_t i = 0; i < lockSets.size(); ++i)
            lockSets[i].values = lockValues[i].data();
    }
};

// Message thread: the song as the player's image (the order list's patterns end to end; null when it has none).
std::unique_ptr<SongImage> buildSong(const model::TrackerSong& song);
// Fork: how an instrument's sample plays, as the engine reads it (InstallKind::PoolSettings); `slices` = its slice
// table built for its loaded sample (domain::slice::buildTable; null = none yet, the default grid plays).
// `insertTypes` = the FX bank's insert type list (FxSlotBank::types(Insert)): converts its FX1 / FX2 (empty: Off).
voice::PoolSettings poolSettings(const model::TrackerInstrument& instrument,
                                 const voice::SliceMap* slices = nullptr,
                                 std::span<const ::fx::EffectDescriptor* const> insertTypes = {}) noexcept;

class TrackerPlayer
{
public:
    // The song to play (null = nothing); a new image keeps the position (row) of the old one. Fork (ARRANGER LOOP):
    // while playing, the row playing now becomes the anchor, so a changed loop range or LPB goes on from there.
    void install(const SongImage* image) noexcept
    {
        if (running_ && image != nullptr && image != image_ && valid(image_))
        {
            const double rowQ = 1.0 / static_cast<double>(image_->lpb);
            const auto k = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor((lastP_ - startPpq_) / rowQ + 1e-9)));
            const std::int32_t row = rowOf(*image_, k);
            startPpq_ += static_cast<double>(k) * rowQ;
            startRow_ = row < image->totalRows ? row : 0;
        }
        image_ = image;
    }
    const SongImage* image() const noexcept { return image_; }
    // Fork, P3c (JAM): `next` starts where the current image's pass ends (row 0 there); swaps() counts the starts so
    // the owner can retire the old image. Null = nothing queued.
    void queue(const SongImage* next) noexcept { next_ = next; }
    const SongImage* queued() const noexcept { return next_; }
    void swapNow() noexcept // stopped: the queued image is the song from now (row 0 at the next start)
    {
        if (next_ == nullptr)
            return;
        image_ = next_;
        next_ = nullptr;
        ++swaps_;
    }
    std::uint32_t swaps() const noexcept { return swaps_; }
    // Where song row 0 is (PPQ): the transport's start (fork: the row locate() set while stopped, else row 0; it stays
    // the start point until the next locate() while stopped — Developer 2026-12-12).
    void start(double startPpq) noexcept
    {
        startPpq_ = startPpq;
        startRow_ = cue_ >= 0 && image_ != nullptr && cue_ < image_->totalRows ? cue_ : 0;
        jump_ = -1;
        running_ = true;
        lastP_ = startPpq;
        phrases_.stopAll();
        resetControls();
    }
    void stop() noexcept
    {
        running_ = false;
        jump_ = -1;
        phrases_.stopAll();
        resetControls();
    }
    // Fork, ARRANGER JUMP: playing, song row `row` starts at the next row tick (the start point stays); stopped, every
    // start plays from it until the next locate() while stopped (row 0 = the top again). Past the song's end = row 0.
    void locate(std::int32_t row) noexcept
    {
        if (running_)
            jump_ = std::max(0, row);
        else
            cue_ = std::max(0, row);
    }
    std::int32_t cued() const noexcept { return cue_; } // the start point's row, −1 = none (row 0)
    // The song's held controls per track (VOL, Wxx): −1 = none (unity level; the mixer's send amount).
    int level(int track) const noexcept { return level_[static_cast<std::size_t>(track & (core::kTracks - 1))]; }
    int send(int track) const noexcept { return send_[static_cast<std::size_t>(track & (core::kTracks - 1))]; }
    // The phrases of the instruments (the sequencer's table: Sequencer::phrase(i)).
    void setPhraseTable(const PhraseImage* const* table, int size) noexcept { phraseTable_ = table, phraseSize_ = size; }
    // Fork 0.3.0: every phrase of every instrument (Zxx), kPhraseAll entries: instrument × 16 + phrase.
    void setPhraseAll(const PhraseImage* const* table) noexcept { phraseAll_ = table; }
    PhrasePlayer& phrases() noexcept { return phrases_; }
    // The song row playing at `ppq` (looped), −1 when there is no song.
    std::int32_t rowAt(double ppq) const noexcept
    {
        if (image_ == nullptr || image_->totalRows <= 0)
            return -1;
        const auto r = static_cast<std::int64_t>(std::floor((ppq - startPpq_) * std::max(1, image_->lpb) + 1e-9));
        return rowOf(*image_, std::max<std::int64_t>(0, r));
    }

    template <class Sink>
    void collect(double p0, double p1, double ppqPerFrame, Sink& sink) noexcept
    {
        lastP_ = p1;
        double from = p0; // fork, ARRANGER JUMP: [p0, from) already collected
        if (jump_ >= 0) // at the next row tick (inside this block: split there)
        {
            if (! valid(image_))
                jump_ = -1;
            else
            {
                const double rowQ = 1.0 / static_cast<double>(image_->lpb);
                const double tick = startPpq_ + std::max(0.0, std::ceil((p0 - startPpq_) / rowQ - 1e-9)) * rowQ;
                if (tick < p1)
                {
                    collectRange(p0, tick, p0, ppqPerFrame, sink);
                    startPpq_ = tick;
                    startRow_ = jump_ < image_->totalRows ? jump_ : 0;
                    jump_ = -1;
                    from = tick;
                }
            }
        }
        // Fork, P3c: a queued image takes over where the current pass ends (inside this block: split there).
        if (next_ != nullptr)
        {
            const SongImage* img = image_;
            if (! valid(img))
            {
                image_ = next_, next_ = nullptr, startPpq_ = from, startRow_ = 0, ++swaps_;
            }
            else
            {
                const double rowQ = 1.0 / static_cast<double>(img->lpb);
                // (right after a jump the pass has begun: not "just started", so not now)
                const double k = (from - startPpq_) / rowQ + (from > p0 ? 1e-6 : 0.0);
                const double boundary = startPpq_ + nextWrap(*img, k) * rowQ;
                if (boundary < p1)
                {
                    collectRange(from, boundary, p0, ppqPerFrame, sink);
                    image_ = next_, next_ = nullptr, startPpq_ = boundary, startRow_ = 0, ++swaps_;
                    collectRange(boundary, p1, p0, ppqPerFrame, sink);
                    phrases_.process(p0, p1, ppqPerFrame, sink);
                    return;
                }
            }
        }
        collectRange(from, p1, p0, ppqPerFrame, sink);
        phrases_.process(p0, p1, ppqPerFrame, sink);
    }

private:
    // The events of [p0, p1) of the current image (frames counted from the block start b0).
    template <class Sink>
    void collectRange(double p0, double p1, double b0, double ppqPerFrame, Sink& sink) noexcept
    {
        const SongImage* img = image_;
        if (! valid(img) || p1 <= p0)
            return;
        // Fork, ARRANGER LOOP: the rows from the anchor are runs of consecutive song rows (Path); the block touches
        // rows k in [kLo, kHi] counted from the anchor (a delay moves a row by < 1 row either way).
        const double rowQ = 1.0 / static_cast<double>(img->lpb);
        const double kLo = (p0 - startPpq_) / rowQ - 1.0, kHi = (p1 - startPpq_) / rowQ + 1.0;
        const Path path = pathOf(*img);
        collectRun(*img, 0, path.anchor, path.first, kLo, kHi, p0, p1, b0, ppqPerFrame, sink);
        if (path.middle > 0)
            collectRun(*img, path.first, 0, path.middle, kLo, kHi, p0, p1, b0, ppqPerFrame, sink);
        const std::int64_t rep = path.first + path.middle;
        const auto per = static_cast<double>(path.period);
        const auto j0 = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor((kLo - static_cast<double>(rep)) / per)));
        const auto j1 = static_cast<std::int64_t>(std::floor((kHi - static_cast<double>(rep)) / per));
        for (auto j = j0; j <= j1; ++j)
            collectRun(*img, rep + j * path.period, path.repeat, path.period, kLo, kHi, p0, p1, b0, ppqPerFrame, sink);
    }

    // Fork, ARRANGER LOOP: from the anchor (song row `anchor`) the song plays `first` rows on from it, then `middle`
    // rows from row 0 (when the anchor lies past the loop range, the song wraps before it reaches the range), then
    // `period` rows from row `repeat`, over and over (the loop range, or the whole song).
    struct Path
    {
        std::int32_t anchor = 0;
        std::int64_t first = 0, middle = 0;
        std::int32_t repeat = 0;
        std::int64_t period = 1;
    };
    static bool valid(const SongImage* img) noexcept { return img != nullptr && img->totalRows > 0 && img->lpb > 0; }
    Path pathOf(const SongImage& img) const noexcept
    {
        const std::int32_t n = img.totalRows;
        const std::int32_t s = std::clamp(startRow_, 0, n - 1);
        const std::int32_t ls = img.loopStart, le = img.loopEnd;
        if (ls >= 0 && le > ls && le <= n)
            return s < le ? Path {s, le - s, 0, ls, le - ls} : Path {s, n - s, le, ls, le - ls};
        return {s, n - s, 0, 0, n};
    }
    // The song row k rows after the anchor (k ≥ 0).
    std::int32_t rowOf(const SongImage& img, std::int64_t k) const noexcept
    {
        const Path p = pathOf(img);
        if (k < p.first)
            return static_cast<std::int32_t>(p.anchor + k);
        if (k < p.first + p.middle)
            return static_cast<std::int32_t>(k - p.first);
        return static_cast<std::int32_t>(p.repeat + (k - p.first - p.middle) % p.period);
    }
    // P3c: where the playing pass ends, in rows after the anchor (≥ k): the end of a run (the song's end or the loop
    // range's); right at the anchor (just started) = now.
    double nextWrap(const SongImage& img, double k) const noexcept
    {
        const Path p = pathOf(img);
        if (k <= 1e-9)
            return 0.0;
        if (k <= static_cast<double>(p.first) + 1e-9)
            return static_cast<double>(p.first);
        const auto rep = static_cast<double>(p.first + p.middle);
        if (p.middle > 0 && k <= rep + 1e-9)
            return rep;
        const auto per = static_cast<double>(p.period);
        return rep + std::ceil((k - rep) / per - 1e-9) * per;
    }
    // One run: song rows [r0, r0 + len) from k = kA rows after the anchor; its events that land in [p0, p1).
    template <class Sink>
    void collectRun(const SongImage& img, std::int64_t kA, std::int32_t r0, std::int64_t len, double kLo, double kHi,
                    double p0, double p1, double b0, double ppqPerFrame, Sink& sink) noexcept
    {
        const auto ka = static_cast<double>(kA);
        if (ka + static_cast<double>(len) < kLo || ka > kHi)
            return;
        const double rowQ = 1.0 / static_cast<double>(img.lpb);
        const double base = startPpq_ + ka * rowQ;
        const double lo = std::max(static_cast<double>(r0), static_cast<double>(r0) + kLo - ka);
        const double hi = static_cast<double>(r0) + kHi - ka;
        const std::int64_t end = r0 + len;
        const auto first = std::lower_bound(img.events.begin(), img.events.end(), lo,
                                            [](const SongEvent& e, double r) { return e.row < r; });
        for (auto it = first; it != img.events.end(); ++it)
        {
            const auto& e = *it;
            if (e.row >= end || e.row > hi)
                break;
            const double at = base + (static_cast<double>(e.row - r0) + e.delay / 24.0) * rowQ;
            if (at < p0 || at >= p1)
                continue;
            emit(img, e, at, frameAt(at, b0, ppqPerFrame), sink);
        }
    }


private:
    template <class Sink>
    void emit(const SongImage& img, const SongEvent& e, double at, int frame, Sink& sink) noexcept
    {
        if (e.level >= 0) // held from this event on (block rate; the level stage ramps)
            level_[e.track & (core::kTracks - 1)] = e.level;
        if (e.send >= 0)
            send_[e.track & (core::kTracks - 1)] = e.send;
        if (e.note == -1)
            return; // controls only
        notes::NoteEvent n {};
        n.track = e.track;
        n.frame = static_cast<std::uint8_t>(frame);
        n.source = notes::NoteSource::Sequencer;
        if (e.note < 0)
        {
            n.kind = e.note == -3 ? notes::NoteKind::Choke : notes::NoteKind::AllOff;
            phrases_.stop(e.track, at);
            sink.push(n);
            return;
        }
        const PhraseImage* phrase = nullptr;
        if (e.instrument >= 0 && e.phrase == SongEvent::kPhraseDefault)
            phrase = e.instrument < phraseSize_ && phraseTable_ != nullptr ? phraseTable_[e.instrument] : nullptr;
        else if (e.instrument >= 0 && e.phrase >= 0 && e.instrument < kPhraseInstruments && phraseAll_ != nullptr)
            phrase = phraseAll_[e.instrument * kPhrasesPerInstrument + (e.phrase & (kPhrasesPerInstrument - 1))];
        if (phrase != nullptr)
        {
            phrases_.start(e.track, phrase, e.instrument, e.note, e.velocity, at);
            return;
        }
        phrases_.stop(e.track, at); // a phrase's chord columns end with it (PhrasePlayer: the next process)
        n.kind = notes::NoteKind::On;
        n.semitones = static_cast<std::int8_t>(e.note - 60);
        n.key = static_cast<std::uint8_t>(e.note);
        n.velocity = e.velocity;
        n.ducks = true;
        n.locks = e.locks != SongEvent::kNoLocks ? &img.lockSets[e.locks] : nullptr;
        sink.push(n);
    }

    void resetControls() noexcept
    {
        level_.fill(-1);
        send_.fill(-1);
    }

    const SongImage* image_ = nullptr;
    const SongImage* next_ = nullptr; // fork, P3c: queued
    std::array<std::int16_t, core::kTracks> level_ = [] {
        std::array<std::int16_t, core::kTracks> a {};
        a.fill(-1);
        return a;
    }();
    std::array<std::int16_t, core::kTracks> send_ = level_;
    std::uint32_t swaps_ = 0;
    double startPpq_ = 0.0;
    // Fork, ARRANGER LOOP / JUMP: the song row playing at startPpq_ (the anchor), a pending jump / next start row
    // (−1 = none), playing (start … stop), the end of the last block collected.
    std::int32_t startRow_ = 0, jump_ = -1, cue_ = -1;
    bool running_ = false;
    double lastP_ = 0.0;
    const PhraseImage* const* phraseTable_ = nullptr;
    int phraseSize_ = 0;
    const PhraseImage* const* phraseAll_ = nullptr;
    PhrasePlayer phrases_ {};
};
} // namespace engine::seq
