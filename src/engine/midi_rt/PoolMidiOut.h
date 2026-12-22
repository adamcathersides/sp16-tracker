// Fork (0.10.0): the pool MIDI sender (design §6.2, §6.2a). A note whose INSTRUMENT lock names a MIDI pool slot
// starts no sample voice (SampleInstrument); the MIDI stage hands the block's routed events here and this turns them
// into wire messages on the slot's ports / channel. Audio thread only, no allocation.
//
//   held table  one entry per sounding note on the wire: (hub port, channel, key) → owner, voice, instrument, the
//               note id of its On. Fixed capacity (kMaxHeld); a full table ends its oldest note (Note Off) to make
//               room — never forgets one silently.
//   owners      sequencer / phrase notes belong to their track (owner = track): POLY = one note per (track, voice),
//               the next note of the track ends the previous one (classic tracker) — whatever slot the next note
//               plays (a sample or plug-in note ends the track's MIDI note too, §6.2). Live notes (pads, MIDI in) get
//               owner kLiveOwner + track: each holds until the Off with its note id (a chord on the pads).
//   MONO        a MONO slot's On first ends every held note on its port / channel (whichever slot played it: a
//               shared channel is one voice, §5) except the other columns of the same chord-phrase line (same
//               owner, another voice, the same row time — or the same frame without one): a MONO slot holds one
//               chord (§7.2). A sequencer Off of any of its voices ends the whole chord (released together). Off
//               before On at the same frame.
//   voices      sequencer notes are keyed (owner, voice): voice = a chord phrase's column 0–3 (NoteEvent.voice).
//   same key    a key already held on that port / channel gets its Note Off before it is sent again.
//   program     a slot with PROGRAM ≥ 0 sends BANK MSB / LSB (when ≥ 0) + PROGRAM just before its note when the last
//               program sent on that port / channel differs; playStarted() sends every slot's program (PLAY start).
//   ends        Off / Half (by note id, else the owner's notes), Choke / AllOff (every note of the track, live pad
//               notes included: a song OFF / CUT on the track also ends what its pads hold), a muted
//               track (its Ons dropped, its held notes ended), allOff() (STOP, project load), slotChanged() (port /
//               channel changed or the slot removed: Offs at the OLD address, as stored), portReset() (reconnect).
//   no lost Off an Off the scheduler refuses (its block is full) stays in the table, marked, and is sent again at the
//               start of the next block.
//   held back   an On whose same-key / MONO Off or whose PROGRAM was refused waits in the table (onPending) and goes
//               out at the next block's start after them — the wire order stays Off, PROGRAM, On. Ended before it
//               went out, it is dropped (nothing to switch off).
//   SEND EARLY  song notes carry their row's song time; a track's song notes end in row order (an earlier row's
//               event never ends a later row's note sent early). SongLane Early: sent / ended early (only notes sent
//               early end that way); Shadow: the on-time copy of an early note (ends, sends nothing); Cancel: a note
//               sent early whose row will not play ends at once (NoteEvent.h).
#pragma once

#include "core/Limits.h"
#include "engine/midi_rt/OutScheduler.h"
#include "engine/notes/NoteEvent.h"
#include "engine/voice/PoolSettings.h"

#include <array>
#include <cstdint>
#include <span>

namespace engine::midi_rt
{
// The pool's installed settings (Engine::poolSettings): the MIDI settings of slot i, null when it is not a MIDI slot.
struct PoolMidiLookup
{
    const voice::PoolSettings* table = nullptr;
    int size = 0;
    bool anyMidi = true; // false: no slot of the table is MIDI (Engine::anyPoolMidi) — the sender has nothing to send
    const voice::PoolMidi* get(int i) const noexcept
    {
        if (table == nullptr || i < 0 || i >= size)
            return nullptr;
        const auto& m = table[i].midi;
        return m.on ? &m : nullptr;
    }
};

class PoolMidiOut
{
public:
    static constexpr int kMaxHeld = 128;
    static constexpr int kLiveOwner = core::kTracks; // owner of a live (pad / MIDI in) note = kLiveOwner + track

    // The hub ports of "DIN" and "USB" (portMask bit 0 / bit 1; MidiStage::setSyncPorts).
    void setPorts(std::uint32_t din, std::uint32_t usb) noexcept
    {
        din_ = din;
        usb_ = usb;
    }

    // The block's routed events (NoteRouter::blockEvents, frame order). mutedTracks bit t = track t is not heard.
    void process(std::span<const notes::NoteEvent> events, const PoolMidiLookup& lookup, std::uint16_t mutedTracks,
                 std::int64_t blockStart, OutScheduler& out) noexcept;
    void allOff(std::int64_t at, OutScheduler& out) noexcept;                    // STOP, project load
    void slotChanged(int instrument, std::int64_t at, OutScheduler& out) noexcept; // its notes end (old address)
    void portReset(int port, std::int64_t at, OutScheduler& out) noexcept;       // reconnect: its notes, its programs
    void playStarted(const PoolMidiLookup& lookup, std::int64_t at, OutScheduler& out) noexcept;
    void forgetPrograms() noexcept; // the next note of each slot sends its program again
    // MEASURE (LatencyProbe): before its pings, every held note on the slot's ports / channel ends (a pad held while
    // stopped) and the slot's PROGRAM goes out where the last one sent differs. False = something was refused (the
    // block is full): call again next block.
    bool prepareProbe(const voice::PoolMidi& m, std::int64_t at, OutScheduler& out) noexcept;
    std::uint32_t ports(const voice::PoolMidi& m) const noexcept; // the hub ports of its portMask + its hostMask

    int heldCount() const noexcept { return used_; }

private:
    struct Program
    {
        std::int16_t program = -1, msb = -1, lsb = -1;
        bool operator== (const Program&) const = default;
    };
    struct Held
    {
        bool used = false, offPending = false; // offPending: its Off was refused, sent again next block
        bool onPending = false, mono = false;  // onPending: its On is held back (not on the wire yet)
        std::uint8_t port = 0, channel = 0, key = 0, owner = 0, voice = 0, velocity = 0;
        std::int16_t instrument = -1;
        std::int32_t noteId = notes::kNoNote;
        std::uint32_t seq = 0; // age: the lowest is the oldest
        double songTime = -1.0; // SEND EARLY: its row's song time (NoteEvent::songTime), < 0 = none
        std::int64_t onAt = 0;  // when its On was asked for (a MONO chord's columns share it)
        bool early = false;     // sent early (SongLane::Early)
        Program program {};    // the slot's program to send before the On (program −1 = none)
    };

    void on(const notes::NoteEvent& e, int instrument, const voice::PoolMidi& m, std::int64_t at,
            OutScheduler& out) noexcept;
    bool sendProgram(int port, int channel, const Program& p, std::int64_t at, OutScheduler& out) noexcept;
    bool end(Held& h, std::int64_t at, OutScheduler& out) noexcept; // Note Off; the entry frees once it is queued
    bool trySend(Held& h, std::int64_t at, OutScheduler& out) noexcept; // a held-back On: Offs first, program, On
    Held* freeEntry(std::int64_t at, OutScheduler& out) noexcept;     // evicts the oldest when full
    // MONO: h is another column of the chord line `e` starts (owner, voice: e's).
    static bool chordMate(const Held& h, const notes::NoteEvent& e, int owner, int voice, std::int64_t at) noexcept
    {
        if (h.owner != owner || h.voice == voice || owner >= kLiveOwner)
            return false;
        if (h.songTime >= 0.0 && e.songTime >= 0.0)
            return h.songTime > e.songTime - 1e-9 && h.songTime < e.songTime + 1e-9;
        return h.onAt == at;
    }

    std::array<Held, kMaxHeld> held_ {};
    std::array<std::array<Program, kChannels>, kMaxPorts> programs_ {}; // the last program sent (−1 = unknown)
    std::uint32_t din_ = 1u << 0, usb_ = 1u << 1;
    std::uint32_t seq_ = 0;
    int used_ = 0; // held_ entries in use (process() returns at once with none and no MIDI slot)
};
} // namespace engine::midi_rt
