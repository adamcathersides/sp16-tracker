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
// TODO(I1): read the event's voice (NoteEvent.voice, 0–3, chord phrases) once the chords branch is merged.
int voiceOf(const notes::NoteEvent&) noexcept { return 0; }
} // namespace

std::uint32_t PoolMidiOut::ports(const voice::PoolMidi& m) const noexcept
{
    std::uint32_t p = 0;
    if (m.portMask & 1u)
        p |= din_;
    if (m.portMask & 2u)
        p |= usb_;
    return p & ((1u << kMaxPorts) - 1u);
}

int PoolMidiOut::heldCount() const noexcept
{
    int n = 0;
    for (const auto& h : held_)
        n += h.used ? 1 : 0;
    return n;
}

void PoolMidiOut::end(Held& h, std::int64_t at, OutScheduler& out) noexcept
{
    if (! h.used)
        return;
    if (out.message(h.port, u8(0x80 | h.channel), h.key, 0, 3, at))
        h = Held {};
    else
        h.offPending = true; // the block is full: sent again at the next block's start (never lost)
}

PoolMidiOut::Held* PoolMidiOut::find(int port, int channel, int key) noexcept
{
    for (auto& h : held_)
        if (h.used && h.port == port && h.channel == channel && h.key == key)
            return &h;
    return nullptr;
}

PoolMidiOut::Held* PoolMidiOut::freeEntry(std::int64_t at, OutScheduler& out) noexcept
{
    Held* oldest = nullptr;
    for (auto& h : held_)
    {
        if (! h.used)
            return &h;
        if (oldest == nullptr || h.seq - oldest->seq > (1u << 31)) // wrap-safe "older than"
            oldest = &h;
    }
    end(*oldest, at, out);
    return oldest->used ? nullptr : oldest; // its Off refused: no room this block
}

void PoolMidiOut::sendProgram(int port, const voice::PoolMidi& m, std::int64_t at, OutScheduler& out) noexcept
{
    const Program want {m.program, m.bankMsb, m.bankLsb};
    const int ch = m.channel & (kChannels - 1);
    if (m.bankMsb >= 0)
        out.message(port, u8(0xB0 | ch), 0, u8(m.bankMsb & 127), 3, at);
    if (m.bankLsb >= 0)
        out.message(port, u8(0xB0 | ch), 32, u8(m.bankLsb & 127), 3, at); // lint-ok: CC 32 = bank select LSB
    const bool sent = out.message(port, u8(0xC0 | ch), u8(m.program & 127), 0, 2, at);
    programs_[static_cast<std::size_t>(port)][static_cast<std::size_t>(ch)] = sent ? want : Program {};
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

    // POLY (sequencer / phrase notes): the track's previous note of this voice ends, whichever slot played it.
    if (owner < kLiveOwner)
        for (auto& h : held_)
            if (h.used && h.owner == owner && h.voice == voice)
                end(h, at, out);
    for (std::uint32_t left = mask, p = 0; left != 0; ++p, left >>= 1)
    {
        if (! (left & 1u))
            continue;
        const int port = static_cast<int>(p);
        if (m.mono) // one voice per port / channel
            for (auto& h : held_)
                if (h.used && h.port == port && h.channel == ch)
                    end(h, at, out);
        if (Held* same = find(port, ch, key)) // no double Note On
            end(*same, at, out);
        if (m.program >= 0 &&
            ! (programs_[p][static_cast<std::size_t>(ch)] == Program {m.program, m.bankMsb, m.bankLsb}))
            sendProgram(port, m, at, out);
        Held* slot = freeEntry(at, out);
        if (slot == nullptr)
            continue; // nowhere to remember it: not sent (it could not be ended)
        if (! out.message(port, u8(0x90 | ch), u8(key), u8(vel), 3, at))
            continue; // the block is full: nothing sounds
        *slot = Held {true, false, u8(port), u8(ch), u8(key), u8(owner), u8(voice), static_cast<std::int16_t>(instrument),
                      e.noteId, ++seq_};
    }
}

void PoolMidiOut::process(std::span<const notes::NoteEvent> events, const PoolMidiLookup& lookup,
                          std::uint16_t mutedTracks, std::int64_t blockStart, OutScheduler& out) noexcept
{
    for (auto& h : held_) // Offs refused last block; the notes of muted tracks
        if (h.used && (h.offPending || (mutedTracks >> (h.owner & kTrackMask) & 1u) != 0))
            end(h, blockStart, out);
    for (const auto& e : events)
    {
        const std::int64_t at = blockStart + e.frame;
        const int t = e.track & kTrackMask;
        switch (e.kind)
        {
            case NoteKind::On:
            {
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
                        (e.noteId != notes::kNoNote ? h.noteId == e.noteId : (h.owner == owner && h.voice == voiceOf(e))))
                        end(h, at, out);
                break;
            }
            case NoteKind::Choke:
            case NoteKind::AllOff:
                for (auto& h : held_)
                    if (h.used && (h.owner & kTrackMask) == t)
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
    for (int i = 0; i < lookup.size; ++i)
    {
        const voice::PoolMidi* m = lookup.get(i);
        if (m == nullptr || m->program < 0)
            continue;
        for (std::uint32_t left = ports(*m), p = 0; left != 0; ++p, left >>= 1)
            if (left & 1u)
                sendProgram(static_cast<int>(p), *m, at, out);
    }
}
} // namespace engine::midi_rt
