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
// Fork (0.10.0), SEND EARLY (design §6.3): a MIDI slot's song notes (and the phrases they start) leave its SEND EARLY
// (setEarly, 0.1 ms) before their row, on the row path the player will play (loop wrap, a pending JUMP, the queued
// image). Each such note goes out twice: SongLane::Early at row − early (only the pool MIDI sender sees it) and a
// Shadow at the row (the track's sample cut, phrase stop, ducking — as any note). The note the track held before
// ends early by its own SEND EARLY (an Early Off at row − held's early; OFF / CUT likewise). At PLAY, and when the
// path changes (JUMP, queue, a new image, a new SEND EARLY: replan), notes whose early time has passed go out late,
// not dropped (a track's group of them from the block's start, spacing kept: Late) and notes sent early whose rows
// will not play get a Cancel at once; a ring of the notes sent early (kSent) tells them apart — it also makes each
// note go out once while the tempo moves (the send time follows each block's rate). Every song event carries its
// row's time (NoteEvent::songTime): the pool MIDI sender ends notes in row order. With no SEND EARLY nothing changes.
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
    // Fork (0.10.0), SEND EARLY: the instrument the track holds before this event (song order; before the track's
    // first event, the one it holds at the song's end, as the song loops; −1 = none, after an OFF / CUT): a MIDI slot
    // held there ends SEND EARLY before this row, as it started.
    std::int16_t held = -1;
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
    TrackerPlayer() noexcept { earlyPhrases_.setLane(notes::SongLane::Early); }
    TrackerPlayer(const TrackerPlayer&) = delete;
    TrackerPlayer& operator= (const TrackerPlayer&) = delete;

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
        if (running_ && image != image_)
            replan_ = true; // SEND EARLY: notes sent early for rows of the old image
        image_ = image;
    }
    const SongImage* image() const noexcept { return image_; }
    // Fork, P3c (JAM): `next` starts where the current image's pass ends (row 0 there); swaps() counts the starts so
    // the owner can retire the old image. Null = nothing queued.
    void queue(const SongImage* next) noexcept
    {
        if (running_ && next != next_)
            replan_ = true;
        next_ = next;
    }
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
        resetEarly();
        startEarly_ = true; // SEND EARLY: notes due before the start go out at it
    }
    void stop() noexcept
    {
        running_ = false;
        jump_ = -1;
        phrases_.reset(); // (STOP's chokes end every voice: no chord Offs owed into the next PLAY)
        resetControls();
        resetEarly(); // (STOP ends every pool MIDI note: MidiStage)
    }
    // Fork, ARRANGER JUMP: playing, song row `row` starts at the next row tick (the start point stays); stopped, every
    // start plays from it until the next locate() while stopped (row 0 = the top again). Past the song's end = row 0.
    void locate(std::int32_t row) noexcept
    {
        if (running_)
        {
            jump_ = std::max(0, row);
            replan_ = true;
        }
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
    PhrasePlayer& earlyPhrases() noexcept { return earlyPhrases_; } // fork (0.10.0): phrases of notes sent early

    // Fork (0.10.0), SEND EARLY: instrument i's notes leave `tenthsMs` × 0.1 ms (0–1000) before their row (0 = on
    // time; the engine sets a MIDI slot's SEND EARLY, every other slot 0). The sample rate converts it to PPQ.
    static constexpr int kMaxEarly = 1000;
    void setEarly(int instrument, int tenthsMs) noexcept
    {
        if (instrument < 0 || instrument >= kPhraseInstruments)
            return;
        const auto v = static_cast<std::uint16_t>(std::clamp(tenthsMs, 0, kMaxEarly));
        auto& slot = early_[static_cast<std::size_t>(instrument)];
        if (slot == v)
            return;
        slot = v;
        maxEarly_ = 0;
        for (const auto e : early_)
            maxEarly_ = std::max<int>(maxEarly_, e);
        if (running_)
            replan_ = true;
    }
    int early(int instrument) const noexcept
    {
        return instrument >= 0 && instrument < kPhraseInstruments ? early_[static_cast<std::size_t>(instrument)] : 0;
    }
    void setSampleRate(double sampleRate) noexcept { sampleRate_ = sampleRate > 0.0 ? sampleRate : core::kEngineRate; }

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
        // SEND EARLY: the song position went back while playing (a locate under external sync, no restart) — the notes
        // sent early cannot be told apart by their row time any more: every track's song notes end, and what is due
        // now goes out again (a catch-up).
        const bool wentBack = running_ && p0 < lastP_ - 1e-9;
        if (maxEarly_ > 0 || replan_ || sentCount() > 0)
            collectEarly(p0, p1, ppqPerFrame, wentBack, sink); // first: it reads the plan (anchor, jump, queue) as it stands
        else
        {
            startEarly_ = replan_ = false;
            earlyPhrases_.stopAll(); // (no SEND EARLY: nothing runs early)
            earlyPhrases_.process(p0, p1, ppqPerFrame, sink); // (… and a chord it ended gets its Offs)
        }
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
        walk(*img, startPpq_, startRow_, p0, p1,
             [&](const SongEvent& e, double at) { emit(*img, e, at, frameAt(at, b0, ppqPerFrame), sink); });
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
    Path pathOf(const SongImage& img) const noexcept { return pathOf(img, startRow_); }
    static Path pathOf(const SongImage& img, std::int32_t startRow) noexcept
    {
        const std::int32_t n = img.totalRows;
        const std::int32_t s = std::clamp(startRow, 0, n - 1);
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
    double nextWrap(const SongImage& img, double k) const noexcept { return nextWrap(img, startRow_, k); }
    static double nextWrap(const SongImage& img, std::int32_t startRow, double k) noexcept
    {
        const Path p = pathOf(img, startRow);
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
    // Every event of `img` played from the anchor (song row anchorRow at anchorPpq) whose time is in [p0, p1), in
    // row order: fn(event, time).
    template <class Fn>
    static void walk(const SongImage& img, double anchorPpq, std::int32_t anchorRow, double p0, double p1, Fn&& fn) noexcept
    {
        // Fork, ARRANGER LOOP: the rows from the anchor are runs of consecutive song rows (Path); the block touches
        // rows k in [kLo, kHi] counted from the anchor (a delay moves a row by < 1 row either way).
        const double rowQ = 1.0 / static_cast<double>(img.lpb);
        const double kLo = (p0 - anchorPpq) / rowQ - 1.0, kHi = (p1 - anchorPpq) / rowQ + 1.0;
        const Path path = pathOf(img, anchorRow);
        walkRun(img, anchorPpq, 0, path.anchor, path.first, kLo, kHi, p0, p1, fn);
        if (path.middle > 0)
            walkRun(img, anchorPpq, path.first, 0, path.middle, kLo, kHi, p0, p1, fn);
        const std::int64_t rep = path.first + path.middle;
        const auto per = static_cast<double>(path.period);
        const auto j0 = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor((kLo - static_cast<double>(rep)) / per)));
        const auto j1 = static_cast<std::int64_t>(std::floor((kHi - static_cast<double>(rep)) / per));
        for (auto j = j0; j <= j1; ++j)
            walkRun(img, anchorPpq, rep + j * path.period, path.repeat, path.period, kLo, kHi, p0, p1, fn);
    }
    // One run: song rows [r0, r0 + len) from k = kA rows after the anchor; its events that land in [p0, p1).
    template <class Fn>
    static void walkRun(const SongImage& img, double anchorPpq, std::int64_t kA, std::int32_t r0, std::int64_t len,
                        double kLo, double kHi, double p0, double p1, Fn& fn) noexcept
    {
        const auto ka = static_cast<double>(kA);
        if (ka + static_cast<double>(len) < kLo || ka > kHi)
            return;
        const double rowQ = 1.0 / static_cast<double>(img.lpb);
        const double base = anchorPpq + ka * rowQ;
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
            fn(e, at);
        }
    }

    // ---- SEND EARLY (fork 0.10.0) ----
    // A stretch of the planned row path: `img` from its anchor (anchorRow at anchorPpq), for times in [from, to).
    struct Segment
    {
        const SongImage* img = nullptr;
        double anchorPpq = 0.0;
        std::int32_t anchorRow = 0;
        double from = 0.0, to = 0.0;
    };
    // The path the player will play from p0: the current image, then (a pending JUMP) its jump row at the next row
    // tick, then (a queued image) the queued one where that pass ends — as collect() will play them.
    int plan(double p0, std::array<Segment, 3>& seg) const noexcept
    {
        constexpr double kNever = 1e300;
        int n = 0;
        if (! valid(image_))
        {
            if (valid(next_))
                seg[static_cast<std::size_t>(n++)] = {next_, p0, 0, -kNever, kNever};
            return n;
        }
        seg[static_cast<std::size_t>(n++)] = {image_, startPpq_, startRow_, -kNever, kNever};
        double from = p0;
        bool jumped = false;
        if (jump_ >= 0)
        {
            const double rowQ = 1.0 / static_cast<double>(image_->lpb);
            const double tick = startPpq_ + std::max(0.0, std::ceil((p0 - startPpq_) / rowQ - 1e-9)) * rowQ;
            seg[0].to = tick;
            seg[static_cast<std::size_t>(n++)] = {image_, tick, jump_ < image_->totalRows ? jump_ : 0, tick, kNever};
            from = tick;
            jumped = true;
        }
        if (next_ != nullptr)
        {
            auto& last = seg[static_cast<std::size_t>(n - 1)];
            const double rowQ = 1.0 / static_cast<double>(last.img->lpb);
            const double k = (from - last.anchorPpq) / rowQ + (jumped ? 1e-6 : 0.0);
            const double boundary = last.anchorPpq + nextWrap(*last.img, last.anchorRow, k) * rowQ;
            last.to = boundary;
            if (valid(next_))
                seg[static_cast<std::size_t>(n++)] = {next_, boundary, 0, boundary, kNever};
        }
        return n;
    }
    template <class Fn>
    void walkPlan(const std::array<Segment, 3>& seg, int n, double lo, double hi, Fn&& fn) const noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const auto& s = seg[static_cast<std::size_t>(i)];
            const double a = std::max(lo, s.from), b = std::min(hi, s.to);
            if (a < b)
                walk(*s.img, s.anchorPpq, s.anchorRow, a, b, [&](const SongEvent& e, double at) { fn(*s.img, e, at); });
        }
    }

    // The notes sent early whose rows have not come yet (a ring; an entry ends when its row is reached).
    struct Sent
    {
        bool used = false, keep = false;
        std::uint8_t track = 0;
        std::int8_t note = 0;
        std::int16_t instrument = -1;
        double at = 0.0;
    };
    // Sized for the worst case, per track: the rows of the longest SEND EARLY window (100 ms) at the fastest tempo
    // the transport takes (999 BPM, the clock follower's limit) and the largest LPB (32), + 1 for a row's delay and
    // + 1 for the window's edge. A track's notes sent early whose rows are still to come never exceed it.
    static constexpr double kMaxTempo = 999.0;
    static constexpr int kMaxLpb = 32;
    static constexpr int kSentPerTrack =
        static_cast<int>(kMaxEarly / 10000.0 * kMaxTempo / 60.0 * kMaxLpb) + 1 + 2; // 53.28 rows → 56
    static constexpr int kSent = core::kTracks * kSentPerTrack;
    static_assert(kSentPerTrack == 56 && kSent <= 1024, "the SEND EARLY ring's bound");
    int sentCount() const noexcept { return sentUsed_; }
    Sent* findSent(int track, double at, int instrument, int note) noexcept
    {
        for (auto& s : trackSent(track))
            if (s.used && std::abs(s.at - at) < 1e-9 && s.instrument == instrument && s.note == note)
                return &s;
        return nullptr;
    }
    std::span<Sent> trackSent(int track) noexcept
    {
        return {sent_.data() + static_cast<std::size_t>(track & (core::kTracks - 1)) * kSentPerTrack,
                static_cast<std::size_t>(kSentPerTrack)};
    }
    void remember(int track, double at, int instrument, int note) noexcept
    {
        static_assert(kSentPerTrack > 0);
        const auto all = trackSent(track);
        Sent* slot = all.data(); // a free one, else (never, by its size) the one whose row is nearest; never null
        for (auto& s : all)
            if (! s.used)
            {
                slot = &s;
                break;
            }
            else if (s.at < slot->at)
                slot = &s;
        if (! slot->used)
            ++sentUsed_;
        *slot = Sent {true, true, static_cast<std::uint8_t>(track), static_cast<std::int8_t>(note),
                      static_cast<std::int16_t>(instrument), at};
    }
    void forget(Sent& s) noexcept
    {
        if (s.used)
            --sentUsed_;
        s = Sent {};
    }
    void resetEarly() noexcept
    {
        for (auto& s : sent_)
            s = Sent {};
        sentUsed_ = 0;
        earlyPhrases_.reset(); // (STOP / PLAY / a backward locate end every early note: owed chord Offs dropped)
        replan_ = startEarly_ = false;
        late_.fill(Late {});
    }

    // Catch-up spacing (final review A, minor 3): at PLAY / after a path change, a track's early notes whose send time
    // has passed go out late as a group, keeping their spacing — the first at the catch-up block's start (p0), the
    // others shifted by the same amount (s + p0 − first). Where that would carry the group past the track's next
    // early note (its send time `next`), the group is spread over [p0, next) instead, spacing kept in ratio. Never
    // later than its own row. Applies to the group's rows (≤ lastAt) until they pass.
    struct Late
    {
        bool on = false;
        double p0 = 0.0, first = 0.0, f = 1.0, lastAt = 0.0;
    };
    double sendAt(int track, double s, double at) const noexcept
    {
        const Late& l = late_[static_cast<std::size_t>(track & (core::kTracks - 1))];
        if (! l.on || at > l.lastAt + 1e-9)
            return s;
        return std::min(at, std::max(l.p0, l.p0 + (s - l.first) * l.f));
    }
    template <class EmitTime, class IsEarly>
    void planLate(const std::array<Segment, 3>& seg, int n, double p0, double hi, EmitTime&& emitTime,
                  IsEarly&& isEarly) noexcept
    {
        constexpr double kNone = 1e300;
        std::array<double, core::kTracks> first {}, lastS {}, lastAt {}, next {};
        std::array<int, core::kTracks> count {};
        first.fill(kNone);
        next.fill(kNone);
        lastS.fill(-kNone);
        lastAt.fill(-kNone);
        walkPlan(seg, n, p0, hi, [&](const SongImage&, const SongEvent& e, double at) {
            if (! isEarly(e))
                return;
            const auto t = static_cast<std::size_t>(e.track & (core::kTracks - 1));
            const double s = emitTime(e.instrument, at);
            if (s >= p0)
                next[t] = std::min(next[t], s);
            else if (findSent(e.track, at, e.instrument, e.note) == nullptr)
            {
                first[t] = std::min(first[t], s);
                lastS[t] = std::max(lastS[t], s);
                lastAt[t] = std::max(lastAt[t], at);
                ++count[t];
            }
        });
        for (std::size_t t = 0; t < late_.size(); ++t)
        {
            late_[t] = Late {};
            if (count[t] < 2) // one overdue note goes out at p0 anyway
                continue;
            const double shift = p0 - first[t];
            const double f =
                next[t] >= kNone || lastS[t] + shift < next[t] ? 1.0 : (next[t] - p0) / (next[t] - first[t]);
            late_[t] = Late {true, p0, first[t], f, lastAt[t]};
        }
    }

    // The block [p0, p1): the early notes (and the ends of early notes) whose send time falls in it, on the planned
    // path; at PLAY / after a path change, those already due go out at frame 0, and early notes whose rows will not
    // play are cancelled.
    template <class Sink>
    void collectEarly(double p0, double p1, double ppqPerFrame, bool wentBack, Sink& sink) noexcept
    {
        if (wentBack)
        {
            for (int t = 0; t < core::kTracks; ++t)
            {
                notes::NoteEvent c {}; // no songTime: ends the track's song notes whatever their rows
                c.track = static_cast<std::uint8_t>(t);
                c.kind = notes::NoteKind::AllOff;
                c.source = notes::NoteSource::Sequencer;
                c.lane = notes::SongLane::Cancel;
                sink.push(c);
            }
            resetEarly();
            startEarly_ = true;
        }
        const bool catchUp = startEarly_ || replan_;
        const bool replan = replan_;
        startEarly_ = replan_ = false;
        for (auto& s : sent_) // their rows came: they are notes playing now
            if (s.used && s.at < p0 - 1e-9)
                forget(s);
        for (auto& l : late_) // a catch-up group's rows have passed
            if (l.on && l.lastAt < p0 - 1e-9)
                l = Late {};
        const double perTenth = sampleRate_ / 10000.0 * ppqPerFrame; // PPQ per 0.1 ms
        const double maxE = static_cast<double>(maxEarly_) * perTenth;
        std::array<Segment, 3> seg {};
        const int n = plan(p0, seg);
        const double hi = p1 + maxE;
        const auto emitTime = [&](int instrument, double at) { return at - static_cast<double>(early(instrument)) * perTenth; };
        const auto isEarly = [&](const SongEvent& e) { return e.note >= 0 && early(e.instrument) > 0; };
        if (replan) // which notes sent early the new path still plays (same track, row time, instrument, note)
        {
            for (auto& s : sent_)
                s.keep = false;
            walkPlan(seg, n, p0, hi, [&](const SongImage&, const SongEvent& e, double at) {
                if (isEarly(e))
                    if (Sent* s = findSent(e.track, at, e.instrument, e.note))
                        s->keep = true;
            });
            // A track's first note that will not play is cancelled with every note sent after it (sent again below).
            std::array<double, core::kTracks> cancelFrom {};
            cancelFrom.fill(1e300);
            for (const auto& s : sent_)
                if (s.used && ! s.keep)
                    cancelFrom[s.track] = std::min(cancelFrom[s.track], s.at);
            for (int t = 0; t < core::kTracks; ++t)
            {
                const double from = cancelFrom[static_cast<std::size_t>(t)];
                if (from >= 1e300)
                    continue;
                notes::NoteEvent c {};
                c.track = static_cast<std::uint8_t>(t);
                c.kind = notes::NoteKind::AllOff;
                c.source = notes::NoteSource::Sequencer;
                c.lane = notes::SongLane::Cancel;
                c.songTime = from;
                sink.push(c);
                earlyPhrases_.stopFrom(t, from);
                for (auto& s : sent_)
                    if (s.used && s.track == t && s.at >= from - 1e-9)
                        forget(s);
            }
        }
        if (catchUp) // (rows up to 2 × the largest SEND EARLY ahead: any next note that could come before the group)
            planLate(seg, n, p0, p1 + 2.0 * maxE, emitTime, isEarly);
        // Final review A: the send times follow the block's own rate, which moves (a BPM change; the clock follower
        // steers it by up to ±5 % each block). So an early event is not sent by its block window: a note goes out once
        // its send time is before p1 and it is not in the ring yet (its row has not passed, or the walk would not see
        // it); an end goes out when due now and it was not due by the last block's end at the last block's rate.
        const double prevTenth = lastPerTenth_;
        lastPerTenth_ = perTenth;
        walkPlan(seg, n, p0, hi, [&](const SongImage& img, const SongEvent& e, double at) {
            if (e.note == -1)
                return; // controls only
            // The end of the note the track held, as early as that note started (its next note sent early by the
            // same amount ends it itself).
            const int heldEarly = early(e.held);
            if (heldEarly > 0 && ! (isEarly(e) && early(e.instrument) == heldEarly))
            {
                const double m = sendAt(e.track, at - static_cast<double>(heldEarly) * perTenth, at);
                const bool dueBefore =
                    ! catchUp && sendAt(e.track, at - static_cast<double>(heldEarly) * prevTenth, at) < lastP_ - 1e-12;
                if (m < p1 && ! dueBefore)
                {
                    notes::NoteEvent off {}; // every voice of the track's held note (a chord too)
                    off.track = e.track;
                    off.kind = notes::NoteKind::AllOff;
                    off.source = notes::NoteSource::Sequencer;
                    off.frame = static_cast<std::uint8_t>(m < p0 ? 0 : frameAt(m, p0, ppqPerFrame));
                    off.lane = notes::SongLane::Early;
                    off.songTime = at;
                    earlyPhrases_.stopBefore(e.track, at, std::max(m, p0));
                    sink.push(off);
                }
            }
            if (! isEarly(e))
                return;
            const double s = sendAt(e.track, emitTime(e.instrument, at), at);
            if (s >= p1)
                return;
            if (findSent(e.track, at, e.instrument, e.note) != nullptr)
                return; // sent already (an earlier block, or a replan keeps it)
            emitEarly(img, e, at, std::max(s, p0), s < p0 ? 0 : frameAt(s, p0, ppqPerFrame), sink);
        });
        earlyPhrases_.process(p0, p1, ppqPerFrame, sink);
    }
    // A MIDI slot's song note sent early (at `s`, its row at `at`): its On, or the phrase it starts from s. A catch-up
    // passes s = the block's start: the whole phrase starts late there — every line sent, none dropped (§6.3).
    template <class Sink>
    void emitEarly(const SongImage& img, const SongEvent& e, double at, double s, int frame, Sink& sink) noexcept
    {
        remember(e.track, at, e.instrument, e.note);
        if (const PhraseImage* phrase = phraseOf(e))
        {
            earlyPhrases_.start(e.track, phrase, e.instrument, e.note, e.velocity, s, at);
            return;
        }
        earlyPhrases_.stopBefore(e.track, at, s);
        notes::NoteEvent n = noteOn(img, e, frame);
        n.lane = notes::SongLane::Early;
        n.songTime = at;
        sink.push(n);
    }

    const PhraseImage* phraseOf(const SongEvent& e) const noexcept
    {
        if (e.instrument >= 0 && e.phrase == SongEvent::kPhraseDefault)
            return e.instrument < phraseSize_ && phraseTable_ != nullptr ? phraseTable_[e.instrument] : nullptr;
        if (e.instrument >= 0 && e.phrase >= 0 && e.instrument < kPhraseInstruments && phraseAll_ != nullptr)
            return phraseAll_[e.instrument * kPhrasesPerInstrument + (e.phrase & (kPhrasesPerInstrument - 1))];
        return nullptr;
    }
    static notes::NoteEvent noteOn(const SongImage& img, const SongEvent& e, int frame) noexcept
    {
        notes::NoteEvent n {};
        n.track = e.track;
        n.frame = static_cast<std::uint8_t>(frame);
        n.source = notes::NoteSource::Sequencer;
        n.kind = notes::NoteKind::On;
        n.semitones = static_cast<std::int8_t>(e.note - 60);
        n.key = static_cast<std::uint8_t>(e.note);
        n.velocity = e.velocity;
        n.ducks = true;
        n.locks = e.locks != SongEvent::kNoLocks ? &img.lockSets[e.locks] : nullptr;
        return n;
    }

    template <class Sink>
    void emit(const SongImage& img, const SongEvent& e, double at, int frame, Sink& sink) noexcept
    {
        if (e.level >= 0) // held from this event on (block rate; the level stage ramps)
            level_[e.track & (core::kTracks - 1)] = e.level;
        if (e.send >= 0)
            send_[e.track & (core::kTracks - 1)] = e.send;
        if (e.note == -1)
            return; // controls only
        earlyPhrases_.stopBefore(e.track, at, at); // (SEND EARLY: an early phrase of an earlier row, should its end be late)
        notes::NoteEvent n {};
        n.track = e.track;
        n.frame = static_cast<std::uint8_t>(frame);
        n.source = notes::NoteSource::Sequencer;
        n.songTime = at;
        if (e.note < 0)
        {
            n.kind = e.note == -3 ? notes::NoteKind::Choke : notes::NoteKind::AllOff;
            phrases_.stop(e.track, at);
            sink.push(n);
            return;
        }
        if (maxEarly_ > 0 && early(e.instrument) > 0) // SEND EARLY: it went out early; here its Shadow
        {
            phrases_.stop(e.track, at);
            n = noteOn(img, e, frame);
            n.songTime = at;
            n.lane = notes::SongLane::Shadow;
            sink.push(n);
            return;
        }
        if (const PhraseImage* phrase = phraseOf(e))
        {
            phrases_.start(e.track, phrase, e.instrument, e.note, e.velocity, at, at);
            return;
        }
        phrases_.stop(e.track, at); // a phrase's chord columns end with it (PhrasePlayer: the next process)
        n = noteOn(img, e, frame);
        n.songTime = at;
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
    // Fork (0.10.0), SEND EARLY.
    PhrasePlayer earlyPhrases_ {};
    std::array<std::uint16_t, kPhraseInstruments> early_ {};
    int maxEarly_ = 0;
    double sampleRate_ = core::kEngineRate;
    bool startEarly_ = false, replan_ = false;
    double lastPerTenth_ = 0.0; // the last early pass's PPQ per 0.1 ms (its rate)
    std::array<Late, core::kTracks> late_ {};
    std::array<Sent, kSent> sent_ {};
    int sentUsed_ = 0;
};
} // namespace engine::seq
