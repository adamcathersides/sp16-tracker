// Fork (tracker, DESIGN-v2.md appendix A2): Phrases. A note on an instrument whose phrase is on starts that phrase
// on the note's track instead of a single hit: the phrase's lines play at the phrase's own speed (LPB, lines per
// quarter note, from the PPQ the note started at), each note transposed by (triggering note − the phrase's base note)
// (key tracking: Transpose), as On events of the track carrying the instrument's INSTRUMENT lock so they play the
// instrument's sample through the track. An OFF line sends an AllOff. At the end it loops, or stops; the next On on the
// track (any source but the phrase), stop() or the transport stopping ends it.
//
// The phrase data is a PhraseImage per instrument, built on the message thread from model::Phrase and installed by
// pointer (owned by the engine's table, alive ≥ 2 blocks after a swap). Real-time: fixed arrays, no allocation; one
// running phrase per track.
#pragma once

#include "core/Limits.h"
#include "engine/notes/NoteEvent.h"
#include "engine/seq/ScenePatternSwitcher.h"
#include "model/Enums.h"

#include <array>
#include <cmath>
#include <cstdint>

namespace engine::seq
{
inline constexpr int kPhraseInstruments = 128; // instruments that can hold a phrase (INSTR 00–7F)
inline constexpr int kPhrasesPerInstrument = 16; // fork 0.3.0: every phrase of an instrument (Zxx picks one)
inline constexpr int kPhraseAll = kPhraseInstruments * kPhrasesPerInstrument; // the all-phrases table: i × 16 + k

struct PhraseImage
{
    static constexpr int kMaxLines = 64;
    static constexpr std::int8_t kNoNote = -1, kNoteOff = -2;
    int lines = 16;    // 1–64
    int lpb = 4;       // lines per quarter note, 1–16
    bool loop = true;
    int baseNote = 60; // the note that plays the phrase as written
    std::array<std::int8_t, kMaxLines> note {};      // MIDI 0–119, kNoNote, kNoteOff (fill with kNoNote)
    std::array<std::uint8_t, kMaxLines> velocity {}; // 1–127
    PhraseImage() noexcept { note.fill(kNoNote), velocity.fill(127); }
};

class PhrasePlayer
{
public:
    static constexpr int kSlots = model::kLockSlotCount;

    PhrasePlayer() noexcept
    {
        for (auto& r : run_)
        {
            r.values.fill(0.0f);
            r.locks.mask = 0;
        }
        for (int t = 0; t < core::kTracks; ++t)
        {
            auto& r = run_[static_cast<std::size_t>(t)];
            r.locks.values = r.values.data();
        }
    }
    PhrasePlayer(const PhrasePlayer&) = delete;
    PhrasePlayer& operator= (const PhrasePlayer&) = delete;

    // Track t plays `image` from `startPpq`, its notes transposed by (triggerNote − image->baseNote) and scaled by
    // velocity / 127, each carrying INSTRUMENT = instrument. Replaces a phrase running on t.
    // Fork (0.10.0), the song's phrases: songTime = the song row's time (PPQ; < 0 = none, the audition) — a line's
    // event carries songTime + its offset from startPpq, i.e. its own time without SEND EARLY (the phrase of an early
    // note starts SEND EARLY before its row). A phrase of a later row already running is not replaced (SEND EARLY: rows are not sent
    // in order). lateFirst: its first line, if behind the block (a start inside SEND EARLY's window), goes out at the
    // block's start instead of being skipped.
    void start(int t, const PhraseImage* image, int instrument, int triggerNote, int velocity, double startPpq,
               double songTime = -1.0, bool lateFirst = false) noexcept
    {
        if (t < 0 || t >= core::kTracks || image == nullptr || image->lines < 1 || image->lpb < 1)
            return;
        auto& r = run_[static_cast<std::size_t>(t)];
        if (songTime >= 0.0 && r.image != nullptr && r.songTime > songTime)
            return;
        r.songTime = songTime;
        r.lateFirst = lateFirst;
        r.image = image;
        r.transpose = triggerNote - image->baseNote;
        r.velocity = velocity < 1 ? 1 : (velocity > 127 ? 127 : velocity);
        r.startPpq = startPpq;
        r.nextLine = 0;
        constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
        r.values[static_cast<std::size_t>(kInstr)] = static_cast<float>(instrument);
        r.locks.mask = std::uint64_t {1} << kInstr;
    }
    void stop(int t) noexcept
    {
        if (t >= 0 && t < core::kTracks)
            run_[static_cast<std::size_t>(t)].image = nullptr;
    }
    // Fork (0.10.0), SEND EARLY: stops track t's phrase if it started for a row before songTime (or for none) /
    // for a row at or after it (a cancelled row).
    void stopBefore(int t, double songTime) noexcept
    {
        if (t >= 0 && t < core::kTracks && run_[static_cast<std::size_t>(t)].songTime < songTime - 1e-9)
            run_[static_cast<std::size_t>(t)].image = nullptr;
    }
    void stopFrom(int t, double songTime) noexcept
    {
        if (t >= 0 && t < core::kTracks && run_[static_cast<std::size_t>(t)].songTime >= songTime - 1e-9)
            run_[static_cast<std::size_t>(t)].image = nullptr;
    }
    // Fork (0.10.0): the lane its events carry (SongLane::Early for the song's phrases sent early).
    void setLane(notes::SongLane lane) noexcept { lane_ = lane; }
    void stopAll() noexcept
    {
        for (auto& r : run_)
            r.image = nullptr;
    }
    bool running(int t) const noexcept { return t >= 0 && t < core::kTracks && run_[static_cast<std::size_t>(t)].image != nullptr; }
    // An image is being replaced (a phrase edit): a run that plays it continues on the new one from its line.
    // A slot that held nothing has no runs: an idle run's image is null too, and must stay idle (0.9.0 fix: a new
    // phrase started on every idle track).
    void retarget(const PhraseImage* oldImage, const PhraseImage* newImage) noexcept
    {
        if (oldImage == nullptr)
            return;
        for (auto& r : run_)
            if (r.image == oldImage)
                r.image = newImage;
    }

    // The block [p0, p1) (PPQ, ppqPerFrame > 0): every line of a running phrase that starts in it goes to `sink` (a
    // NoteRouter or a test sink: bool push(const notes::NoteEvent&)), in time order per track.
    template <class Sink>
    void process(double p0, double p1, double ppqPerFrame, Sink& sink) noexcept
    {
        for (int t = 0; t < core::kTracks; ++t)
        {
            auto& r = run_[static_cast<std::size_t>(t)];
            for (int guard = 0; r.image != nullptr && guard < PhraseImage::kMaxLines; ++guard)
            {
                const PhraseImage& img = *r.image;
                const double lineQ = 1.0 / static_cast<double>(img.lpb);
                const double at = r.startPpq + static_cast<double>(r.nextLine) * lineQ;
                if (at >= p1)
                    break;
                const int line = static_cast<int>(r.nextLine % img.lines);
                if (r.nextLine > 0 && line == 0 && ! img.loop)
                {
                    r.image = nullptr; // played once: done
                    break;
                }
                const bool first = r.nextLine == 0;
                ++r.nextLine;
                if (at < p0 && ! (first && r.lateFirst))
                    continue; // a line already behind (a start late in a block): skipped, not sent late
                const std::int8_t n = img.note[static_cast<std::size_t>(line)];
                if (n == PhraseImage::kNoNote)
                    continue;
                notes::NoteEvent e {};
                e.track = static_cast<std::uint8_t>(t);
                e.frame = static_cast<std::uint8_t>(at < p0 ? 0 : frameAt(at, p0, ppqPerFrame));
                e.source = notes::NoteSource::Sequencer;
                e.lane = lane_;
                e.songTime = r.songTime >= 0.0 ? r.songTime + (at - r.startPpq) : -1.0;
                if (n == PhraseImage::kNoteOff)
                {
                    e.kind = notes::NoteKind::AllOff;
                    sink.push(e);
                    continue;
                }
                const int semis = n - 60 + r.transpose; // relative to C-4 (the sample's own pitch)
                e.kind = notes::NoteKind::On;
                e.semitones = static_cast<std::int8_t>(semis < -96 ? -96 : (semis > 96 ? 96 : semis));
                e.key = static_cast<std::uint8_t>(n + r.transpose < 0 ? 0 : (n + r.transpose > 127 ? 127 : n + r.transpose));
                e.velocity = static_cast<std::uint8_t>((img.velocity[static_cast<std::size_t>(line)] * r.velocity + 63) / 127);
                if (e.velocity == 0)
                    e.velocity = 1;
                e.ducks = true;
                e.locks = &r.locks;
                sink.push(e);
            }
        }
    }

private:
    struct Run
    {
        const PhraseImage* image = nullptr;
        int transpose = 0, velocity = 127;
        double startPpq = 0.0;
        long long nextLine = 0; // lines sent since the start (line = nextLine mod lines)
        double songTime = -1.0; // fork (0.10.0): its song row's time (< 0 = none)
        bool lateFirst = false;
        std::array<float, kSlots> values {};
        notes::LockSet locks {};
    };
    std::array<Run, core::kTracks> run_ {};
    notes::SongLane lane_ = notes::SongLane::OnTime;
};
} // namespace engine::seq
