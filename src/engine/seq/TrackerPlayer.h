// Fork, tracker-first (docs/tracker/DESIGN-v2.md §4): plays the tracker song. The song arrives as a SongImage (built
// on the message thread from model::TrackerSong, installed by pointer like PatternData): the order list's patterns
// laid end to end, each a list of row events. Row r of the song sits at startPpq + r / lpb (quarter notes), moved by
// its cell's delay (1/24 row). collect() sends every event whose time is in [p0, p1) to the sink, in row order:
//   note       On, semitones = note − 60 (C-4 plays the sample as recorded), key = note, velocity from the volume
//              column (none = 127), INSTRUMENT lock = the cell's instrument (a pool instrument plays on any track);
//              an instrument with a phrase (PhraseImage) starts the phrase on that track instead
//   OFF / CUT  AllOff / Choke on the track (and its phrase stops)
// At the end of the order list the song loops. Real-time: no allocation, lock sets owned by the image.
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
    // The song to play (null = nothing); a new image keeps the position (row) of the old one.
    void install(const SongImage* image) noexcept { image_ = image; }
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
    // Where song row 0 is (PPQ): the transport's start.
    void start(double startPpq) noexcept
    {
        startPpq_ = startPpq;
        phrases_.stopAll();
        resetControls();
    }
    void stop() noexcept
    {
        phrases_.stopAll();
        resetControls();
    }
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
        const auto r = static_cast<std::int64_t>(std::floor((ppq - startPpq_) * image_->lpb + 1e-9));
        const auto n = static_cast<std::int64_t>(image_->totalRows);
        return static_cast<std::int32_t>(((r % n) + n) % n);
    }

    template <class Sink>
    void collect(double p0, double p1, double ppqPerFrame, Sink& sink) noexcept
    {
        // Fork, P3c: a queued image takes over where the current pass ends (inside this block: split there).
        if (next_ != nullptr)
        {
            const SongImage* img = image_;
            if (img == nullptr || img->totalRows <= 0 || img->lpb <= 0)
            {
                image_ = next_, next_ = nullptr, startPpq_ = p0, ++swaps_;
            }
            else
            {
                const double loopQ = static_cast<double>(img->totalRows) / static_cast<double>(img->lpb);
                const double passes = std::ceil((p0 - startPpq_) / loopQ - 1e-9);
                const double boundary = startPpq_ + std::max(0.0, passes) * loopQ;
                if (boundary < p1)
                {
                    collectRange(p0, boundary, p0, ppqPerFrame, sink);
                    image_ = next_, next_ = nullptr, startPpq_ = boundary, ++swaps_;
                    collectRange(boundary, p1, p0, ppqPerFrame, sink);
                    phrases_.process(p0, p1, ppqPerFrame, sink);
                    return;
                }
            }
        }
        collectRange(p0, p1, p0, ppqPerFrame, sink);
        phrases_.process(p0, p1, ppqPerFrame, sink);
    }

private:
    // The events of [p0, p1) of the current image (frames counted from the block start b0).
    template <class Sink>
    void collectRange(double p0, double p1, double b0, double ppqPerFrame, Sink& sink) noexcept
    {
        const SongImage* img = image_;
        if (img != nullptr && img->totalRows > 0 && img->lpb > 0 && p1 > p0)
        {
            const double rowQ = 1.0 / static_cast<double>(img->lpb);
            const double loopQ = static_cast<double>(img->totalRows) * rowQ;
            // The song pass(es) the block touches: events at startPpq + pass × loopQ + (row + delay/24) × rowQ.
            const auto firstPass = static_cast<std::int64_t>(std::floor((p0 - startPpq_ - rowQ) / loopQ));
            const auto lastPass = static_cast<std::int64_t>(std::floor((p1 - startPpq_ + rowQ) / loopQ));
            for (auto pass = firstPass < 0 ? 0 : firstPass; pass <= lastPass; ++pass)
            {
                const double base = startPpq_ + static_cast<double>(pass) * loopQ;
                // Rows that can land in [p0, p1) (a delay moves a row by < 1 row either way).
                const double lo = (p0 - base) / rowQ - 1.0, hi = (p1 - base) / rowQ + 1.0;
                const auto first = std::lower_bound(img->events.begin(), img->events.end(), lo,
                                                    [](const SongEvent& e, double r) { return e.row < r; });
                for (auto it = first; it != img->events.end(); ++it)
                {
                    const auto& e = *it;
                    if (e.row > hi)
                        break;
                    const double at = base + (static_cast<double>(e.row) + e.delay / 24.0) * rowQ;
                    if (at < p0 || at >= p1)
                        continue;
                    emit(*img, e, at, frameAt(at, b0, ppqPerFrame), sink);
                }
            }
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
            phrases_.stop(e.track);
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
        phrases_.stop(e.track);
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
    const PhraseImage* const* phraseTable_ = nullptr;
    int phraseSize_ = 0;
    const PhraseImage* const* phraseAll_ = nullptr;
    PhrasePlayer phrases_ {};
};
} // namespace engine::seq
