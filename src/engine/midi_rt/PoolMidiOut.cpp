#include "engine/midi_rt/PoolMidiOut.h"

#include "core/Limits.h"
#include "model/Enums.h"

namespace engine::midi_rt
{
namespace
{
using notes::NoteKind;
using notes::NoteSource;

constexpr int kInstr = static_cast<int>(model::LockSlot::Instrument);
constexpr int kTrackMask = core::kTracks - 1;

std::uint8_t u8(int v) noexcept { return static_cast<std::uint8_t>(v); }

// The pool instrument an event's INSTRUMENT lock names (−1 = none).
int instrumentOf(const notes::NoteEvent& e) noexcept
{
    float v = 0.0f;
    if (e.locks == nullptr || e.locks->values == nullptr || ! e.locks->get(kInstr, v))
        return -1;
    return static_cast<int>(v + 0.5f);
}

bool isLive(const notes::NoteEvent& e) noexcept { return e.source == NoteSource::Pad || e.source == NoteSource::Midi; }
int ownerOf(const notes::NoteEvent& e) noexcept
{
    return isLive(e) ? PoolMidiOut::kLiveOwner + (e.track & kTrackMask) : (e.track & kTrackMask);
}
// The event's voice: a chord phrase's column (NoteEvent.voice, 0–3); 0 for everything else.
int voiceOf(const notes::NoteEvent& e) noexcept { return e.voice & 3; }
} // namespace

std::uint32_t PoolMidiOut::ports(const voice::PoolMidi& m) const noexcept
{
    std::uint32_t p = 0;
    if (m.portMask & 1u)
        p |= din_;
    if (m.portMask & 2u)
        p |= usb_;
    p |= m.hostMask; // A7b: a USB host / desktop port's hub slot
    return p & ((1u << kMaxPorts) - 1u);
}

bool PoolMidiOut::prepareProbe(const voice::PoolMidi& m, std::int64_t at, OutScheduler& out) noexcept
{
    const std::uint32_t mask = ports(m);
    const int ch = m.channel & (kChannels - 1);
    bool done = true;
    for (auto& h : held_)
        if (h.used && (mask >> h.port & 1u) != 0 && h.channel == ch)
            done = end(h, at, out) && done;
    if (m.program < 0)
        return done;
    const Program p {m.program, m.bankMsb, m.bankLsb};
    for (std::uint32_t left = mask, port = 0; left != 0; ++port, left >>= 1)
        if ((left & 1u) != 0 && ! (programs_[port][static_cast<std::size_t>(ch)] == p))
            done = sendProgram(static_cast<int>(port), ch, p, at, out) && done;
    return done;
}

bool PoolMidiOut::end(Held& h, std::int64_t at, OutScheduler& out) noexcept
{
    if (! h.used)
        return true;
    if (h.onPending || out.message(h.port, u8(0x80 | h.channel), h.key, 0, 3, at))
    {
        h = Held {}; // a held-back On never reached the wire: nothing to switch off
        --used_;
        return true;
    }
    h.offPending = true; // the block is full: sent again at the next block's start (never lost)
    return false;
}

bool PoolMidiOut::trySend(Held& h, std::int64_t at, OutScheduler& out) noexcept
{
    for (const auto& o : held_) // an Off it must follow is still waiting
        if (&o != &h && o.used && o.offPending && o.port == h.port && o.channel == h.channel &&
            (o.key == h.key || h.mono))
            return false;
    if (h.program.program >= 0 &&
        ! (programs_[h.port][h.channel] == h.program) && ! sendProgram(h.port, h.channel, h.program, at, out))
        return false;
    if (! out.message(h.port, u8(0x90 | h.channel), h.key, h.velocity, 3, at))
        return false;
    h.onPending = false;
    return true;
}

PoolMidiOut::Held* PoolMidiOut::freeEntry(std::int64_t at, OutScheduler& out) noexcept
{
    static_assert(std::tuple_size_v<decltype(held_)> > 0);
    Held* oldest = held_.data(); // never null (GCC -O3 -Werror=null-dereference cannot see that otherwise)
    for (auto& h : held_)
    {
        if (! h.used)
            return &h;
        if (h.seq - oldest->seq > (1u << 31)) // wrap-safe "older than"
            oldest = &h;
    }
    end(*oldest, at, out);
    return oldest->used ? nullptr : oldest; // its Off refused: no room this block
}

bool PoolMidiOut::sendProgram(int port, int ch, const Program& p, std::int64_t at, OutScheduler& out) noexcept
{
    bool sent = true;
    if (p.msb >= 0)
        sent = out.message(port, u8(0xB0 | ch), 0, u8(p.msb & 127), 3, at);
    if (sent && p.lsb >= 0)
        sent = out.message(port, u8(0xB0 | ch), 32, u8(p.lsb & 127), 3, at); // lint-ok: CC 32 = bank select LSB
    sent = sent && out.message(port, u8(0xC0 | ch), u8(p.program & 127), 0, 2, at);
    programs_[static_cast<std::size_t>(port)][static_cast<std::size_t>(ch)] = sent ? p : Program {};
    return sent;
}

void PoolMidiOut::on(const notes::NoteEvent& e, int instrument, const voice::PoolMidi& m, std::int64_t at,
                     OutScheduler& out) noexcept
{
    const std::uint32_t mask = ports(m);
    if (mask == 0)
        return;
    const int owner = ownerOf(e), voice = voiceOf(e), ch = m.channel & (kChannels - 1);
    int key = 60 + e.semitones + m.transpose;
    key = key < 0 ? 0 : (key > 127 ? 127 : key);
    const int vel = e.velocity < 1 ? 1 : (e.velocity > 127 ? 127 : e.velocity);
    // (POLY: the track's previous note was ended by process(), whatever slot this note plays.)
    for (std::uint32_t left = mask, p = 0; left != 0; ++p, left >>= 1)
    {
        if (! (left & 1u))
            continue;
        const int port = static_cast<int>(p);
        if (m.mono) // one voice per port / channel — one chord: the other columns of this line stay (§7.2)
            for (auto& h : held_)
                if (h.used && h.port == port && h.channel == ch && ! chordMate(h, e, owner, voice, at))
                    end(h, at, out);
        for (auto& h : held_) // no double Note On
            if (h.used && h.port == port && h.channel == ch && h.key == key)
                end(h, at, out);
        Held* slot = freeEntry(at, out);
        if (slot == nullptr)
            continue; // nowhere to remember it: not sent (it could not be ended)
        *slot = Held {};
        slot->used = slot->onPending = true;
        ++used_;
        slot->mono = m.mono;
        slot->port = u8(port);
        slot->channel = u8(ch);
        slot->key = u8(key);
        slot->owner = u8(owner);
        slot->voice = u8(voice);
        slot->velocity = u8(vel);
        slot->instrument = static_cast<std::int16_t>(instrument);
        slot->noteId = e.noteId;
        slot->seq = ++seq_;
        slot->songTime = e.songTime;
        slot->onAt = at;
        slot->early = e.lane == notes::SongLane::Early;
        slot->program = Program {m.program, m.bankMsb, m.bankLsb};
        trySend(*slot, at, out); // refused (an Off before it, its program, the On): held back to the next block
    }
}

// Fork (0.10.0), SEND EARLY (design §6.3): row order (songTime) counts only where early sending is involved — on-time
// events reach the sender in row order anyway. An on-time event ends an on-time held note whatever its time (a song
// position that goes back, e.g. a locate under external sync, must not leave it held); it ends a note sent early only
// if that note's row came before (a later row's note may have been sent already). An Early event (a MIDI slot's note
// or the end of one) ends only notes sent early, of earlier rows; a Cancel those of its row and later. An event
// without a songTime ends them all, as before. (The song player cancels its early notes when the position goes back.)
namespace
{
bool endsHeld(const notes::NoteEvent& e, double heldTime, bool heldEarly) noexcept
{
    if (e.songTime < 0.0 || heldTime < 0.0)
        return true;
    if (e.lane == notes::SongLane::Cancel)
        return heldEarly && heldTime >= e.songTime - 1e-9;
    if (e.lane == notes::SongLane::Early)
        return heldEarly && heldTime < e.songTime - 1e-9;
    return ! heldEarly || heldTime < e.songTime - 1e-9;
}
} // namespace

void PoolMidiOut::process(std::span<const notes::NoteEvent> events, const PoolMidiLookup& lookup,
                          std::uint16_t mutedTracks, std::int64_t blockStart, OutScheduler& out) noexcept
{
    if (used_ == 0 && ! lookup.anyMidi)
        return; // no MIDI slot and nothing held: no event can send or end anything
    for (auto& h : held_) // Offs refused last block; the notes of muted tracks
        if (h.used && (h.offPending || (mutedTracks >> (h.owner & kTrackMask) & 1u) != 0))
            end(h, blockStart, out);
    for (auto& h : held_) // Ons held back last block, now after their Offs / program
        if (h.used && h.onPending)
            trySend(h, blockStart, out);
    for (const auto& e : events)
    {
        const std::int64_t at = blockStart + e.frame;
        const int t = e.track & kTrackMask;
        const bool early = e.lane != notes::SongLane::OnTime && e.lane != notes::SongLane::Shadow;
        if (early) // SEND EARLY: song notes of the track (owner t) sent early, ended in row order
        {
            // AllOff (the track's held note, a cancel): every voice. Off (a chord column's end): its voice — on a
            // MONO slot the whole chord (released together, §7.2). On: its voice.
            const bool allVoices = e.kind == NoteKind::AllOff || e.kind == NoteKind::Choke;
            const bool chord = e.kind == NoteKind::Off || e.kind == NoteKind::Half;
            for (auto& h : held_)
                if (h.used && h.owner == t && (allVoices || h.voice == voiceOf(e) || (chord && h.mono)) &&
                    endsHeld(e, h.songTime, h.early))
                    end(h, at, out);
            const int i = instrumentOf(e);
            const voice::PoolMidi* m = lookup.get(i);
            if (e.kind == NoteKind::On && e.lane == notes::SongLane::Early && m != nullptr && (mutedTracks >> t & 1u) == 0)
                on(e, i, *m, at, out);
            continue;
        }
        switch (e.kind)
        {
            case NoteKind::On:
            {
                // §6.2 "the next note on the same track": a sequencer / phrase note ends the track's held MIDI note
                // of its voice, whatever slot it plays (a sample, a plug-in, another MIDI slot) — of earlier rows.
                if (! isLive(e))
                    for (auto& h : held_)
                        if (h.used && h.owner == t && h.voice == voiceOf(e) && endsHeld(e, h.songTime, h.early))
                            end(h, at, out);
                if (e.lane == notes::SongLane::Shadow)
                    break; // its On went out early
                const int i = instrumentOf(e);
                const voice::PoolMidi* m = lookup.get(i);
                if (m != nullptr && (mutedTracks >> t & 1u) == 0)
                    on(e, i, *m, at, out);
                break;
            }
            case NoteKind::Off:
            case NoteKind::Half:
            {
                const int owner = ownerOf(e);
                for (auto& h : held_)
                    if (h.used && (h.owner & kTrackMask) == t &&
                        (e.noteId != notes::kNoNote ? h.noteId == e.noteId
                                                    : (h.owner == owner && (h.voice == voiceOf(e) || h.mono) &&
                                                       endsHeld(e, h.songTime, h.early))))
                        end(h, at, out);
                break;
            }
            case NoteKind::Choke:
            case NoteKind::AllOff:
                for (auto& h : held_)
                    if (h.used && (h.owner & kTrackMask) == t && (h.owner != t || endsHeld(e, h.songTime, h.early)))
                        end(h, at, out);
                break;
            default: break;
        }
    }
}

void PoolMidiOut::allOff(std::int64_t at, OutScheduler& out) noexcept
{
    for (auto& h : held_)
        end(h, at, out);
}

void PoolMidiOut::slotChanged(int instrument, std::int64_t at, OutScheduler& out) noexcept
{
    for (auto& h : held_)
        if (h.used && h.instrument == instrument)
            end(h, at, out);
}

void PoolMidiOut::portReset(int port, std::int64_t at, OutScheduler& out) noexcept
{
    for (auto& h : held_)
        if (h.used && h.port == port)
            end(h, at, out);
    programs_[static_cast<std::size_t>(port & (kMaxPorts - 1))].fill(Program {});
}

void PoolMidiOut::forgetPrograms() noexcept
{
    for (auto& p : programs_)
        p.fill(Program {});
}

void PoolMidiOut::playStarted(const PoolMidiLookup& lookup, std::int64_t at, OutScheduler& out) noexcept
{
    if (! lookup.anyMidi)
        return;
    for (int i = 0; i < lookup.size; ++i)
    {
        const voice::PoolMidi* m = lookup.get(i);
        if (m == nullptr || m->program < 0)
            continue;
        for (std::uint32_t left = ports(*m), p = 0; left != 0; ++p, left >>= 1)
            if (left & 1u)
                sendProgram(static_cast<int>(p), m->channel & (kChannels - 1), Program {m->program, m->bankMsb, m->bankLsb},
                            at, out);
    }
}
} // namespace engine::midi_rt
