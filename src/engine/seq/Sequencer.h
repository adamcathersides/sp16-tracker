// Step 6 of the engine block (plan §5.1): the tracker. It plays the installed song (seq::TrackerPlayer: the order
// list or a live loop, phrases started by its notes, the song's held VOL / Wxx), the tracker's phrase audition (a
// PhrasePlayer on its own clock at the tempo, plays while stopped too), and on STOP a choke on every track (a one-shot
// sample ignores an Off and would ring to its end; FX tails still ring out).
//
// The old step sequencer (patterns of 64 steps, swing, track offsets, gates, live recording into steps, ERASE) was
// removed in the 0.8.x clean-up (docs/tracker/CLEANUP.md); with no song installed nothing plays.
//
// Real-time: index arithmetic only, no search, no allocation.
#pragma once

#include "engine/BlockBuffers.h"
#include "engine/BlockContext.h"
#include "engine/notes/NoteRouter.h"
#include "engine/seq/PhrasePlayer.h"
#include "engine/seq/TrackerPlayer.h"

#include <array>
#include <cstdint>

namespace engine::seq
{
class Sequencer final
{
public:
    Sequencer() noexcept;
    Sequencer(const Sequencer&) = delete;
    Sequencer& operator= (const Sequencer&) = delete;

    // ---- message thread (set-up) ----
    void prepare(double sampleRate) noexcept;

    // ---- audio thread ----
    // Instrument i's phrase (null = its phrases are off). A song note of an instrument with a phrase starts that
    // phrase (TrackerPlayer) instead of its own hit; a running one follows the swap.
    static constexpr int kPhraseInstruments = seq::kPhraseInstruments;
    void installPhrase(int instrument, const PhraseImage* image) noexcept
    {
        if (instrument < 0 || instrument >= kPhraseInstruments)
            return;
        auto& slot = phrases_[static_cast<std::size_t>(instrument)];
        auditionPlayer_.retarget(slot, image);
        tracker_.phrases().retarget(slot, image);
        slot = image;
    }
    // Fork 0.3.0 (Zxx): phrase k of instrument i, index i × 16 + k (null = none).
    void installPhraseAll(int index, const PhraseImage* image) noexcept
    {
        if (index < 0 || index >= seq::kPhraseAll)
            return;
        auto& slot = phraseAll_[static_cast<std::size_t>(index)];
        auditionPlayer_.retarget(slot, image);
        tracker_.phrases().retarget(slot, image);
        slot = image;
    }
    // Fork 0.3.0: the tracker's audition of a phrase (live, transport running or not; its own clock at the tempo).
    // True = the phrase started on n.track (the note itself is not played); false = no such phrase.
    bool auditionPhrase(const notes::LiveNote& n) noexcept
    {
        if (n.instrument < 0 || n.instrument >= kPhraseInstruments || n.phrase == notes::LiveNote::kNoPhrase)
            return false;
        const PhraseImage* img = n.phrase == notes::LiveNote::kInstrumentPhrase
                                     ? phrases_[static_cast<std::size_t>(n.instrument)]
                                     : phraseAll_[static_cast<std::size_t>(n.instrument * kPhrasesPerInstrument +
                                                                           (n.phrase & (kPhrasesPerInstrument - 1)))];
        if (img == nullptr)
            return false;
        auditionPlayer_.start(n.track & (kTracks - 1), img, n.instrument, n.key, n.velocity, auditionPpq_);
        return true;
    }
    // Ends the audition phrase on track t (its last note released at the next block). A one-shot phrase that already
    // ended still holds its last chord (final review B): the release ends that too.
    void auditionStop(int t) noexcept
    {
        t &= kTracks - 1;
        if (! auditionPlayer_.running(t) && ! auditionPlayer_.holding(t))
            return;
        auditionPlayer_.stop(t);
        auditionOff_ |= 1u << t;
    }
    bool auditioning(int t) const noexcept
    {
        return auditionPlayer_.running(t & (kTracks - 1)) || auditionPlayer_.holding(t & (kTracks - 1));
    }
    const PhraseImage* phrase(int instrument) const noexcept
    {
        return instrument >= 0 && instrument < kPhraseInstruments ? phrases_[static_cast<std::size_t>(instrument)] : nullptr;
    }
    // The song (null = nothing plays).
    void installSong(const SongImage* song) noexcept
    {
        if (song != nullptr && tracker_.image() == nullptr)
            trackerStart_ = true; // the song starts from row 0 at the next playing block
        tracker_.install(song);
    }
    bool trackerMode() const noexcept { return tracker_.image() != nullptr; }
    // Fork, P3c: a song image that starts where the playing one's pass ends (stopped: at once). songSwaps() counts the
    // queued images that started (the bridge retires the one before).
    void queueSong(const SongImage* next) noexcept
    {
        tracker_.queue(next);
        if (! playing_ || tracker_.image() == nullptr)
            tracker_.swapNow();
    }
    std::uint32_t songSwaps() const noexcept { return tracker_.swaps(); }
    // Fork, ARRANGER JUMP: playing, song row `row` plays from the next row tick; stopped, the next start begins there.
    void songLocate(int row) noexcept { tracker_.locate(row); }
    // Fork (0.10.0), SEND EARLY: pool slot i's notes leave tenthsMs × 0.1 ms before their row (a MIDI slot's SEND
    // EARLY; 0 = on time). TrackerPlayer::setEarly.
    void setEarly(int instrument, int tenthsMs) noexcept { tracker_.setEarly(instrument, tenthsMs); }
    int songCued() const noexcept { return tracker_.cued(); }
    const SongImage* song() const noexcept { return tracker_.image(); }
    const SongImage* queuedSong() const noexcept { return tracker_.queued(); }
    int trackerRow() const noexcept { return trackerRow_; } // the playing song row, −1 = none
    // The song's held controls (VOL, Wxx) of a track, −1 = none (TrackerPlayer::level / send).
    int songLevel(int track) const noexcept { return trackerMode() ? tracker_.level(track) : -1; }
    int songSend(int track) const noexcept { return trackerMode() ? tracker_.send(track) : -1; }

    // The song's events whose time ∈ [p0, p1) (playing), the audition phrases (always); STOP's chokes.
    void collect(const BlockContext&, const BlockBuffers::Timing& timing, notes::NoteRouter&) noexcept;

    // ---- state (audio thread; tests after the block) ----
    int eventsThisBlock() const noexcept { return pushed_; }
    std::uint64_t routerDropped() const noexcept { return routerDropped_; }

private:
    std::array<const PhraseImage*, kPhraseInstruments> phrases_ {};
    std::array<const PhraseImage*, seq::kPhraseAll> phraseAll_ {}; // fork 0.3.0
    PhrasePlayer auditionPlayer_ {}; // fork 0.3.0: the tracker's phrase audition
    double auditionPpq_ = 0.0;       // its free-running clock
    std::uint32_t auditionOff_ = 0;  // tracks whose audition phrase stopped: an AllOff next block
    TrackerPlayer tracker_ {};
    bool trackerStart_ = true;
    std::uint32_t stopChoke_ = 0; // tracks STOP still has to choke (pushStopChokes)
    int trackerRow_ = -1;
    bool playing_ = false; // the last block played (queueSong: stopped = the queued song starts at once)

    void pushStopChokes(notes::NoteRouter& router) noexcept;

    double sampleRate_ = core::kEngineRate;
    int pushed_ = 0;
    std::uint64_t routerDropped_ = 0;
};
} // namespace engine::seq
