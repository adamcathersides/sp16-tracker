// The 16 tracks' audio sources and the note sinks the NoteRouter drives (plan §5.2–5.3): per track a SampleInstrument
// (on the shared AmpEnvelopeBank lane of the track) and a ThruSource, and the track type that picks which one takes
// the notes. A type change fades the old source out and the new one in over 2 ms (TRK-002); note tracks (MIDI, AS-1,
// plugin) send their notes to the sink set with setNoteSink (none: dropped) and render no audio here.
#pragma once

#include "engine/Block.h"
#include "engine/BlockContext.h"
#include "engine/mod/AmpEnvelopeBank.h"
#include "engine/notes/NoteRouter.h"
#include "engine/sources/InstrumentSource.h"
#include "engine/sources/SampleInstrument.h"
#include "engine/sources/ThruSource.h"

#include <array>

namespace engine::sources
{
class SourceBank final : public notes::TrackSinks
{
public:
    SourceBank() noexcept;
    ~SourceBank() override;
    SourceBank(const SourceBank&) = delete;
    SourceBank& operator= (const SourceBank&) = delete;

    // ---- message thread ----
    void prepare(double sampleRate, int maxBlock);
    void setContext(const BlockContext* ctx) noexcept { ctx_ = ctx; } // the engine's block context (render reads it)

    // ---- audio thread ----
    void push(const notes::NoteEvent&) noexcept override;
    void setType(int track, notes::TrackType) noexcept override;
    void setInput(int track, int inputCode) noexcept override;
    void setNoteSink(int track, notes::NoteSink* sink) noexcept { noteSinks_[idx(track)] = sink; }
    // The PLUGIN track's instrument (null = none). fade: the old one fades out (scene switch); else it is dropped
    // at once (it is being retired). The engine calls forget() for an object it no longer holds anywhere.
    void setInstrument(int track, InstrumentSource* inst, bool fade) noexcept;
    void forget(const InstrumentSource* inst) noexcept;
    // Fork, tracker-first M3: the instrument pool's PLUGIN instruments (DESIGN-v2 §2). Pool slot `slot` holds a hosted
    // plug-in (null = none) whose audio plays on its OUTPUT TRACK (−1 = not heard), through that track's strip and FX.
    // A note on ANY track whose INSTRUMENT lock names the slot goes to the plug-in instead of the track's own source;
    // each track stays one channel: a sequencer note (no noteId) releases the plug-in note the track held before and
    // stops its sample voice, OFF / CUT end it. Live notes (pads, MIDI: paired by noteId) keep their own Off.
    // A replaced plug-in is forgotten at once (its host detached it before; the bridge retires it).
    static constexpr int kPoolPlugins = 128;
    void setPoolPlugin(int slot, InstrumentSource* inst) noexcept;
    void setPoolOutput(int slot, int track) noexcept;
    InstrumentSource* poolPlugin(int slot) const noexcept
    {
        return slot >= 0 && slot < kPoolPlugins ? poolPlugins_[static_cast<std::size_t>(slot)] : nullptr;
    }
    InstrumentSource* instrument(int track) const noexcept { return instruments_[idx(track)]; }
    int fadingInstruments(int track) const noexcept;
    // One block of track t into l/r (overwritten); in[0 … numIn) the engine's input channels. false = silent.
    bool render(int track, const float* const* in, int numIn, float* l, float* r) noexcept;

    notes::TrackType type(int track) const noexcept { return types_[idx(track)]; }
    bool sounding(int track) const noexcept;
    SampleInstrument& sample(int track) noexcept { return sample_[idx(track)]; }
    const SampleInstrument& sample(int track) const noexcept { return sample_[idx(track)]; }
    ThruSource& thru(int track) noexcept { return thru_[idx(track)]; }
    mod::AmpEnvelopeBank& envelopes() noexcept { return envelopes_; }

    static constexpr int kFading = 2; // instruments fading out per track (an older one is dropped: drop())

private:
    static std::size_t idx(int track) noexcept { return static_cast<std::size_t>(track & (kTracks - 1)); }

    bool routePool(const notes::NoteEvent& e) noexcept; // true: a pool plug-in took it
    void endPoolNote(int track, int frame, notes::NoteKind kind, int voice = -1) noexcept; // voice −1 = every voice

    mod::AmpEnvelopeBank envelopes_;
    std::array<SampleInstrument, kTracks> sample_;
    std::array<ThruSource, kTracks> thru_ {};
    std::array<notes::TrackType, kTracks> types_ {};
    std::array<notes::NoteSink*, kTracks> noteSinks_ {};
    std::array<InstrumentSource*, kTracks> instruments_ {};
    std::array<std::array<InstrumentSource*, kFading>, kTracks> fading_ {};
    // Fork, tracker-first M3: the pool's plug-ins, their output tracks, and per track the sequencer note a plug-in holds
    // (one channel per track) and the live notes routed to plug-ins (their Off follows them).
    std::array<InstrumentSource*, kPoolPlugins> poolPlugins_ {};
    std::array<std::int8_t, kPoolPlugins> poolOut_ {}; // track 1 until its settings say (a plug-in always renders)
    struct PoolNote
    {
        std::int16_t slot = -1;
        std::int32_t noteId = notes::kNoNote;
        std::int8_t semitones = 0;
        std::uint8_t voice = 0;  // the chord column (0.10.0)
        bool sequenced = false;  // from the song / a phrase (its Off names no id, only the voice)
    };
    static constexpr int kLivePoolNotes = 8;
    static constexpr int kVoices = 4; // chord columns
    std::array<std::array<PoolNote, kVoices>, kTracks> poolHeld_ {};
    std::array<std::array<PoolNote, kLivePoolNotes>, kTracks> poolLive_ {};
    std::int32_t nextPoolNoteId_ = 0x40000000; // ids of sequencer notes sent to plug-ins (far from the pads' own)
    const BlockContext* ctx_ = nullptr;
};
} // namespace engine::sources
