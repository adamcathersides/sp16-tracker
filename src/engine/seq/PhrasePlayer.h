// Fork (tracker, DESIGN-v2.md appendix A2): Phrases. A note on an instrument whose phrase is on starts that phrase
// on the note's track instead of a single hit: the phrase's lines play at the phrase's own speed (LPB, lines per
// quarter note, from the PPQ the note started at), each note transposed by (triggering note − the phrase's base note)
// (key tracking: Transpose), as On events of the track carrying the instrument's INSTRUMENT lock so they play the
// instrument's sample through the track. An OFF line sends an AllOff. At the end it loops, or stops; the next On on the
// track (any source but the phrase), stop() or the transport stopping ends it.
//
// Chords (0.10.0, final review B): a run remembers which of columns 2–4 (voices 1–3) hold a note. When the run is
// replaced (start), stopped (stop / stopAll), retargeted to no image, or its image has fewer columns (COLS lowered
// while it plays), those voices get an Off each (source Sequencer, no id: the sinks end their note by (track, voice))
// at the start of the track's next process(). Column 1 (voice 0) stays the caller's business as before: the next note
// on the track ends it. A phrase that ends by itself (no loop) keeps its last chord, like its last single note, until
// one of those. A single-column phrase holds no voice > 0, so it emits exactly what it did before.
//
// The phrase data is a PhraseImage per instrument, built on the message thread from model::Phrase and installed by
// pointer (owned by the engine's table, alive ≥ 2 blocks after a swap). Real-time: fixed arrays, no allocation; one
// running phrase per track.
#pragma once

#include "core/Limits.h"
#include "engine/notes/NoteEvent.h"
#include "engine/seq/ScenePatternSwitcher.h"
#include "model/Enums.h"

#include <algorithm>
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
    static constexpr int kColumns = 4; // 0.10.0: chords — up to 4 notes per line
    int columns = 1;   // 1–4 columns that play; column 0 = the single-note phrase of before
    // [column][line]: MIDI 0–119, kNoNote, kNoteOff (fill with kNoNote) / 1–127
    std::array<std::array<std::int8_t, kMaxLines>, kColumns> note {};
    std::array<std::array<std::uint8_t, kMaxLines>, kColumns> velocity {};
    PhraseImage() noexcept
    {
        for (auto& c : note)
            c.fill(kNoNote);
        for (auto& c : velocity)
            c.fill(127);
    }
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
    // note starts SEND EARLY before its row; one whose start has passed starts at the block, whole — late, nothing
    // dropped). On the early player (lane Early) a phrase of a later row already running is not replaced (SEND
    // EARLY: rows are not sent in order). The on-time player always replaces: its rows come in order, and after the
    // song position goes back (SPP, a clock correction) the replayed rows must take over as before.
    void start(int t, const PhraseImage* image, int instrument, int triggerNote, int velocity, double startPpq,
               double songTime = -1.0) noexcept
    {
        if (t < 0 || t >= core::kTracks || image == nullptr || image->lines < 1 || image->lpb < 1)
            return;
        auto& r = run_[static_cast<std::size_t>(t)];
        if (lane_ == notes::SongLane::Early && songTime >= 0.0 && r.image != nullptr && r.songTime > songTime)
            return;
        endVoices(r, startPpq, songTime); // the replaced run's chord columns end where this one starts
        r.songTime = songTime;
        r.image = image;
        r.transpose = triggerNote - image->baseNote;
        r.velocity = velocity < 1 ? 1 : (velocity > 127 ? 127 : velocity);
        r.startPpq = startPpq;
        r.nextLine = 0;
        constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
        r.values[static_cast<std::size_t>(kInstr)] = static_cast<float>(instrument);
        r.locks.mask = std::uint64_t {1} << kInstr;
    }
    // `at` (PPQ): when its chord columns end (their Offs' frame, sent by the next process(); default: that block's
    // start). The Offs carry the song row time `at` too (a song note's row; ≤ 0 … none: the audition's default).
    void stop(int t, double at = kAtBlockStart) noexcept
    {
        if (t < 0 || t >= core::kTracks)
            return;
        auto& r = run_[static_cast<std::size_t>(t)];
        r.image = nullptr;
        endVoices(r, at, at > kAtBlockStart ? at : -1.0);
    }
    // Fork (0.10.0), SEND EARLY: stops track t's phrase if it started for a row before songTime (or for none); its
    // chord columns get their Offs (row time songTime: they end only notes of earlier rows) at `at`.
    void stopBefore(int t, double songTime, double at = kAtBlockStart) noexcept
    {
        if (t < 0 || t >= core::kTracks)
            return;
        auto& r = run_[static_cast<std::size_t>(t)];
        if (r.songTime >= songTime - 1e-9)
            return;
        r.image = nullptr;
        endVoices(r, at, songTime);
    }
    // … for a row at or after songTime (a cancelled row). Its chord columns are forgotten, not sent Offs: the caller's
    // Cancel AllOff (TrackerPlayer::collectEarly) already ended every voice of those rows on the wire, and an Off sent
    // later in the block could end the notes the replan sends again.
    void stopFrom(int t, double songTime) noexcept
    {
        if (t < 0 || t >= core::kTracks)
            return;
        auto& r = run_[static_cast<std::size_t>(t)];
        if (r.songTime < songTime - 1e-9)
            return;
        r.image = nullptr;
        r.held = 0;
    }
    // Fork (0.10.0): the lane its events carry (SongLane::Early for the song's phrases sent early).
    void setLane(notes::SongLane lane) noexcept { lane_ = lane; }
    void stopAll() noexcept
    {
        for (auto& r : run_)
        {
            r.image = nullptr;
            endVoices(r, kAtBlockStart, -1.0);
        }
    }
    // Transport STOP / a fresh start: every run ends and its chord columns are forgotten — no Offs owed (STOP's
    // chokes and the MIDI stage's STOP end every voice; owed Offs flushed after the next PLAY could end new notes).
    void reset() noexcept
    {
        for (auto& r : run_)
        {
            r.image = nullptr;
            r.held = r.pendingOff = 0;
            r.offAt = kAtBlockStart;
            r.offSong = -1.0;
        }
    }
    // Track t still holds chord columns (voices 1–3) or owes them their Offs: true after a one-shot phrase ended too.
    bool holding(int t) const noexcept
    {
        if (t < 0 || t >= core::kTracks)
            return false;
        const auto& r = run_[static_cast<std::size_t>(t)];
        return (r.held | r.pendingOff) != 0;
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
            {
                r.image = newImage;
                if (newImage == nullptr) // the phrase went: its chord columns end
                    endVoices(r, kAtBlockStart, -1.0);
            }
    }

    // The block [p0, p1) (PPQ, ppqPerFrame > 0): every line of a running phrase that starts in it goes to `sink` (a
    // NoteRouter or a test sink: bool push(const notes::NoteEvent&)), in time order per track.
    template <class Sink>
    void process(double p0, double p1, double ppqPerFrame, Sink& sink) noexcept
    {
        for (int t = 0; t < core::kTracks; ++t)
        {
            auto& r = run_[static_cast<std::size_t>(t)];
            if (r.image != nullptr && r.held != 0) // COLS lowered while it plays: the columns that went end now
            {
                const std::uint8_t gone = static_cast<std::uint8_t>(r.held & ~columnMask(*r.image));
                if (gone != 0)
                {
                    r.pendingOff = static_cast<std::uint8_t>(r.pendingOff | gone);
                    r.held = static_cast<std::uint8_t>(r.held & ~gone);
                    r.offAt = kAtBlockStart;
                }
            }
            if (r.pendingOff != 0)
                flushOffs(t, r, p0, ppqPerFrame, sink);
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
                ++r.nextLine;
                if (at < p0)
                    continue; // a line already behind (a start late in a block): skipped, not sent late
                const int cols = img.columns < 1 ? 1 : (img.columns > PhraseImage::kColumns ? PhraseImage::kColumns : img.columns);
                const double lineSong = r.songTime >= 0.0 ? r.songTime + (at - r.startPpq) : -1.0;
                for (int c = 0; c < cols; ++c)
                {
                    const std::int8_t n = img.note[static_cast<std::size_t>(c)][static_cast<std::size_t>(line)];
                    if (n == PhraseImage::kNoNote)
                        continue;
                    notes::NoteEvent e {};
                    e.track = static_cast<std::uint8_t>(t);
                    e.frame = static_cast<std::uint8_t>(frameAt(at, p0, ppqPerFrame));
                    e.source = notes::NoteSource::Sequencer;
                    e.voice = static_cast<std::uint8_t>(c);
                    e.lane = lane_;
                    e.songTime = lineSong;
                    if (n == PhraseImage::kNoteOff)
                    {
                        // One column: the track's AllOff as ever. A chord: only that column's note ends.
                        e.kind = cols == 1 ? notes::NoteKind::AllOff : notes::NoteKind::Off;
                        if (sink.push(e) && c > 0)
                            r.held = static_cast<std::uint8_t>(r.held & ~(1u << c));
                        continue;
                    }
                    const int semis = n - 60 + r.transpose; // relative to C-4 (the sample's own pitch)
                    e.kind = notes::NoteKind::On;
                    e.semitones = static_cast<std::int8_t>(semis < -96 ? -96 : (semis > 96 ? 96 : semis));
                    e.key = static_cast<std::uint8_t>(n + r.transpose < 0 ? 0 : (n + r.transpose > 127 ? 127 : n + r.transpose));
                    e.velocity = static_cast<std::uint8_t>(
                        (img.velocity[static_cast<std::size_t>(c)][static_cast<std::size_t>(line)] * r.velocity + 63) / 127);
                    if (e.velocity == 0)
                        e.velocity = 1;
                    e.ducks = true;
                    e.locks = &r.locks;
                    if (sink.push(e) && c > 0)
                        r.held = static_cast<std::uint8_t>(r.held | (1u << c));
                }
            }
        }
    }

private:
    static constexpr double kAtBlockStart = -1.0e300; // an Off time before any block: frame 0

    struct Run
    {
        const PhraseImage* image = nullptr;
        std::uint8_t held = 0;       // bit c: column c (voice c, 1–3) holds a note
        std::uint8_t pendingOff = 0; // bit c: voice c is owed an Off (sent at the next process)
        double offAt = kAtBlockStart; // when (PPQ)
        double offSong = -1.0;        // their song row time (< 0 = none: they end the voices whatever their rows)
        int transpose = 0, velocity = 127;
        double startPpq = 0.0;
        long long nextLine = 0; // lines sent since the start (line = nextLine mod lines)
        double songTime = -1.0; // fork (0.10.0): its song row's time (< 0 = none)
        std::array<float, kSlots> values {};
        notes::LockSet locks {};
    };
    std::array<Run, core::kTracks> run_ {};
    notes::SongLane lane_ = notes::SongLane::OnTime;

    // The columns of `img` that play, as voice bits (bit 0 = column 1 included).
    static std::uint8_t columnMask(const PhraseImage& img) noexcept
    {
        const int cols = img.columns < 1 ? 1 : (img.columns > PhraseImage::kColumns ? PhraseImage::kColumns : img.columns);
        return static_cast<std::uint8_t>((1u << cols) - 1u);
    }
    // The run's held chord columns are owed an Off at `at`, for the song row time songTime (several stops before a
    // flush: the latest row wins, so every owed voice is ended).
    static void endVoices(Run& r, double at, double songTime) noexcept
    {
        if (r.held == 0)
            return;
        r.offSong = r.pendingOff != 0 && (r.offSong < 0.0 || songTime < 0.0) ? -1.0 : std::max(r.offSong, songTime);
        r.pendingOff = static_cast<std::uint8_t>(r.pendingOff | r.held);
        r.held = 0;
        r.offAt = at;
    }
    // The owed Offs of track t, voices 1–3 in order; one the sink refuses (a full block) stays owed for the next block.
    // They carry the player's lane and the stopped run's row time (SEND EARLY: an early player's Offs go to the pool
    // MIDI sender only, in row order).
    template <class Sink>
    void flushOffs(int t, Run& r, double p0, double ppqPerFrame, Sink& sink) const noexcept
    {
        const int frame = frameAt(r.offAt, p0, ppqPerFrame);
        for (int v = 1; v < PhraseImage::kColumns; ++v)
        {
            if ((r.pendingOff & (1u << v)) == 0)
                continue;
            notes::NoteEvent e {};
            e.track = static_cast<std::uint8_t>(t);
            e.frame = static_cast<std::uint8_t>(frame);
            e.source = notes::NoteSource::Sequencer;
            e.kind = notes::NoteKind::Off;
            e.voice = static_cast<std::uint8_t>(v);
            e.lane = lane_;
            e.songTime = r.offSong;
            if (! sink.push(e))
                return;
            r.pendingOff = static_cast<std::uint8_t>(r.pendingOff & ~(1u << v));
        }
        r.offAt = kAtBlockStart;
        r.offSong = -1.0;
    }
};
} // namespace engine::seq
