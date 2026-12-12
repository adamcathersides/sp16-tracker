#include "domain/TrackerEdits.h"

#include "core/Limits.h"
#include "domain/ModelSlots.h"
#include "domain/SliceEdits.h"
#include "domain/TrackerSong.h"
#include "edit/Command.h"
#include "edit/CommandBus.h"
#include "edit/Commands.h"
#include "edit/SetValue.h"
#include "model/Project.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace domain
{
namespace
{
const model::Scene& sceneAt(const model::Project& p, TrackPattern at) noexcept
{
    return p.scenes[static_cast<std::size_t>(at.scene & (core::kScenes - 1))];
}
const model::Pattern& patternAt(const model::Project& p, TrackPattern at) noexcept
{
    return sceneAt(p, at).patterns[static_cast<std::size_t>(at.pattern & (core::kPatterns - 1))];
}
const model::Track& trackAt(const model::Project& p, TrackPattern at) noexcept
{
    return sceneAt(p, at).tracks[static_cast<std::size_t>(at.track & (core::kTracks - 1))];
}
bool validStep(int step) noexcept
{
    return step >= 0 && step < core::kStepsPerPattern;
}
void commit(edit::CommandBus& bus, TrackPattern at, model::Pattern next, std::string_view label)
{
    bus.execute(edit::makeSetValue(label, patternValue(at.scene, at.pattern), std::move(next), edit::Coalesce::No));
}
model::LockSlot noteSlot(bool midiNotes) noexcept
{
    return midiNotes ? model::LockSlot::MidiNote : model::LockSlot::Pitch;
}
} // namespace

bool trackerMidiNotes(const model::Project& p, TrackPattern at) noexcept
{
    const auto type = trackAt(p, at).type;
    return type == model::TrackType::Midi || type == model::TrackType::As1 || type == model::TrackType::Plugin;
}

int trackerNoteMin(const model::Project& p, TrackPattern at) noexcept
{
    return trackerMidiNotes(p, at) ? 0 : kTrackerRootNote - kTrackerPitchRange;
}

int trackerNoteMax(const model::Project& p, TrackPattern at) noexcept
{
    return trackerMidiNotes(p, at) ? kTrackerMaxNote : kTrackerRootNote + kTrackerPitchRange;
}

int trackerNoteAt(const model::Project& p, TrackPattern at, int step) noexcept
{
    if (! validStep(step))
        return -1;
    const auto& pat = patternAt(p, at);
    const int t = at.track & (core::kTracks - 1);
    const auto& cell = pat.cells[static_cast<std::size_t>(t)][static_cast<std::size_t>(step)];
    if (cell.trig != model::Trig::Full && cell.trig != model::Trig::Half)
        return -1;
    const bool midi = trackerMidiNotes(p, at);
    const auto& track = trackAt(p, at);
    if (const auto* l = pat.lock(step, t, noteSlot(midi)); l != nullptr)
        return midi ? static_cast<int>(std::lround(l->value))
                    : kTrackerRootNote + static_cast<int>(std::lround(l->value));
    // Unlocked: the track's own value.
    return midi ? track.midi.notes[0] : kTrackerRootNote + static_cast<int>(std::lround(track.playback.pitchCents / 100.0));
}

bool trackerSetNote(model::Pattern& pat, bool midiNotes, int track, int step, int note, int velocity, int offset,
                    int instrument) noexcept
{
    if (! validStep(step))
        return false;
    const int t = track & (core::kTracks - 1);
    auto& cell = pat.cells[static_cast<std::size_t>(t)][static_cast<std::size_t>(step)];
    const model::StepCell before = cell;
    if (cell.trig != model::Trig::Full && cell.trig != model::Trig::Half)
        cell.trig = model::Trig::Full;
    if (before.trig == model::Trig::Off)
        cell.velocity = 127; // lint-ok: a new step's full MIDI velocity
    if (velocity > 0)
        cell.velocity = static_cast<std::uint8_t>(std::clamp(velocity, 1, 127));
    if (offset != kNoOffset) // live recording: where in the row it was played
        cell.offset = static_cast<std::int8_t>(std::clamp(offset, -kMaxOffset, kMaxOffset));
    const double value = midiNotes ? std::clamp(note, 0, kTrackerMaxNote)
                                   : std::clamp(note - kTrackerRootNote, -kTrackerPitchRange, kTrackerPitchRange);
    const auto slot = noteSlot(midiNotes);
    const auto* old = pat.lock(step, t, slot);
    const bool lockChanged = old == nullptr || old->value != value;
    if (lockChanged)
    {
        model::StepLock l;
        l.step = static_cast<std::uint8_t>(step);
        l.track = static_cast<std::uint8_t>(t);
        l.slot = slot;
        l.value = value;
        if (old != nullptr)
            l.change = old->change;
        pat.setLock(l);
    }
    bool instrChanged = false;
    if (instrument != kNoInstrument) // the INSTR column: set it, or clear it (−1)
    {
        const auto* oldInstr = pat.lock(step, t, model::LockSlot::Instrument);
        if (instrument < 0)
            instrChanged = pat.clearLock(step, t, model::LockSlot::Instrument);
        else if (oldInstr == nullptr || oldInstr->value != instrument)
        {
            model::StepLock l;
            l.step = static_cast<std::uint8_t>(step);
            l.track = static_cast<std::uint8_t>(t);
            l.slot = model::LockSlot::Instrument;
            l.value = std::clamp(instrument, 0, model::kTrackerInstruments - 1);
            pat.setLock(l);
            instrChanged = true;
        }
    }
    return lockChanged || instrChanged || ! (cell == before);
}

bool trackerClearStep(model::Pattern& pat, int track, int step)
{
    if (! validStep(step))
        return false;
    const std::size_t locks = pat.locks.size();
    const int cleared = clearSteps(pat, track & (core::kTracks - 1), std::uint64_t {1} << step); // cell + its locks
    return cleared > 0 || pat.locks.size() != locks;
}

TrackerBlock trackerBlock(int trackA, int rowA, int trackB, int rowB) noexcept
{
    TrackerBlock b;
    b.track0 = std::clamp(std::min(trackA, trackB), 0, core::kTracks - 1);
    b.track1 = std::clamp(std::max(trackA, trackB), 0, core::kTracks - 1);
    b.row0 = std::clamp(std::min(rowA, rowB), 0, core::kStepsPerPattern - 1);
    b.row1 = std::clamp(std::max(rowA, rowB), 0, core::kStepsPerPattern - 1);
    return b;
}

TrackerClip trackerCopy(const model::Pattern& pat, TrackerBlock b)
{
    TrackerClip clip;
    if (b.empty())
        return clip;
    clip.tracks = b.tracks();
    clip.rows = b.rows();
    clip.cells.reserve(static_cast<std::size_t>(clip.tracks * clip.rows));
    for (int t = b.track0; t <= b.track1; ++t)
        for (int r = b.row0; r <= b.row1; ++r)
            clip.cells.push_back(pat.cells[static_cast<std::size_t>(t)][static_cast<std::size_t>(r)]);
    for (const auto& l : pat.locks)
        if (l.track >= b.track0 && l.track <= b.track1 && l.step >= b.row0 && l.step <= b.row1)
        {
            auto rel = l;
            rel.track = static_cast<std::uint8_t>(l.track - b.track0);
            rel.step = static_cast<std::uint8_t>(l.step - b.row0);
            clip.locks.push_back(rel);
        }
    return clip;
}

int trackerClearBlock(model::Pattern& pat, TrackerBlock b)
{
    if (b.empty())
        return 0;
    int n = 0;
    std::uint64_t steps = 0;
    for (int r = b.row0; r <= b.row1; ++r)
        steps |= std::uint64_t {1} << r;
    for (int t = b.track0; t <= b.track1; ++t)
        n += clearSteps(pat, t, steps); // the cells and their locks; n counts the triggers cleared
    return n;
}

bool trackerPaste(model::Pattern& pat, int track, int row, const TrackerClip& clip)
{
    if (clip.empty() || track < 0 || track >= core::kTracks || row < 0 || row >= core::kStepsPerPattern)
        return false;
    const auto target = trackerBlock(track, row, track + clip.tracks - 1, row + clip.rows - 1); // clipped
    trackerClearBlock(pat, target);
    for (int t = 0; t < clip.tracks && track + t < core::kTracks; ++t)
        for (int r = 0; r < clip.rows && row + r < core::kStepsPerPattern; ++r)
            pat.cells[static_cast<std::size_t>(track + t)][static_cast<std::size_t>(row + r)] =
                clip.cells[static_cast<std::size_t>(t * clip.rows + r)];
    for (auto l : clip.locks)
    {
        const int t = track + l.track, r = row + l.step;
        if (t >= core::kTracks || r >= core::kStepsPerPattern)
            continue;
        l.track = static_cast<std::uint8_t>(t);
        l.step = static_cast<std::uint8_t>(r);
        pat.setLock(l);
    }
    return true;
}

bool trackerPaste(edit::CommandBus& bus, TrackPattern at, int row, const TrackerClip& clip)
{
    const auto& now = patternAt(bus.project(), at);
    model::Pattern next = now;
    if (! trackerPaste(next, at.track, row, clip) || next == now)
        return false;
    commit(bus, at, std::move(next), "PASTE");
    return true;
}

int trackerClearBlock(edit::CommandBus& bus, TrackPattern at, TrackerBlock b)
{
    const auto& now = patternAt(bus.project(), at);
    model::Pattern next = now;
    trackerClearBlock(next, b);
    if (next == now)
        return 0;
    commit(bus, at, std::move(next), "CLEAR BLOCK");
    return 1;
}

bool trackerSetNote(edit::CommandBus& bus, TrackPattern at, int step, int note, int velocity, int offset, int instrument)
{
    const auto& now = patternAt(bus.project(), at);
    model::Pattern next = now;
    if (! trackerSetNote(next, trackerMidiNotes(bus.project(), at), at.track, step, note, velocity, offset, instrument)
        || next == now)
        return false;
    commit(bus, at, std::move(next), "NOTE");
    return true;
}

bool trackerSetVelocity(edit::CommandBus& bus, TrackPattern at, int step, int velocity)
{
    if (! validStep(step))
        return false;
    const auto& now = patternAt(bus.project(), at);
    const int t = at.track & (core::kTracks - 1);
    const auto& cell = now.cells[static_cast<std::size_t>(t)][static_cast<std::size_t>(step)];
    const auto v = static_cast<std::uint8_t>(std::clamp(velocity, 1, 127));
    if (cell.empty() || cell.velocity == v)
        return false;
    model::Pattern next = now;
    next.cells[static_cast<std::size_t>(t)][static_cast<std::size_t>(step)].velocity = v;
    commit(bus, at, std::move(next), "VELOCITY");
    return true;
}

bool trackerClearStep(edit::CommandBus& bus, TrackPattern at, int step)
{
    if (! validStep(step))
        return false;
    const auto& now = patternAt(bus.project(), at);
    model::Pattern next = now;
    if (! trackerClearStep(next, at.track, step) || next == now)
        return false;
    commit(bus, at, std::move(next), "CLEAR");
    return true;
}
bool trackerShiftRows(model::Pattern& pat, int track, int row, bool insert)
{
    const int t = track & (core::kTracks - 1);
    const int n = pat.trackSteps(t);
    if (row < 0 || row >= n)
        return false;
    auto& cells = pat.cells[static_cast<std::size_t>(t)];
    if (insert)
    {
        for (int r = n - 1; r > row; --r)
            cells[static_cast<std::size_t>(r)] = cells[static_cast<std::size_t>(r - 1)];
        cells[static_cast<std::size_t>(row)] = model::StepCell {};
    }
    else
    {
        for (int r = row; r < n - 1; ++r)
            cells[static_cast<std::size_t>(r)] = cells[static_cast<std::size_t>(r + 1)];
        cells[static_cast<std::size_t>(n - 1)] = model::StepCell {};
    }
    // The track's locks move with their rows: one dropped at the edge (or on the deleted row) goes.
    std::vector<model::StepLock> moved;
    std::erase_if(pat.locks, [&](const model::StepLock& l) {
        if (l.track != t || l.step < row || l.step >= n)
            return false;
        const int to = insert ? l.step + 1 : l.step - 1;
        if ((insert && to < n) || (! insert && l.step > row))
        {
            auto m = l;
            m.step = static_cast<std::uint8_t>(to);
            moved.push_back(m);
        }
        return true;
    });
    for (const auto& l : moved)
        pat.setLock(l);
    return true;
}

bool trackerShiftRows(edit::CommandBus& bus, TrackPattern at, int row, bool insert)
{
    const auto& now = patternAt(bus.project(), at);
    model::Pattern next = now;
    if (! trackerShiftRows(next, at.track, row, insert) || next == now)
        return false;
    commit(bus, at, std::move(next), insert ? "INSERT ROW" : "DELETE ROW");
    return true;
}
int trackerInstrumentAt(const model::Project& p, TrackPattern at, int step) noexcept
{
    if (! validStep(step))
        return -1;
    const auto* l = patternAt(p, at).lock(step, at.track & (core::kTracks - 1), model::LockSlot::Instrument);
    return l != nullptr ? static_cast<int>(std::lround(l->value)) : -1;
}

bool trackerSetInstrument(edit::CommandBus& bus, int index, const std::string& sampleId, const std::string& name)
{
    if (index < 0 || index >= model::kTrackerInstruments)
        return false;
    auto next = bus.project().instruments;
    if (static_cast<int>(next.size()) <= index)
    {
        if (sampleId.empty())
            return false; // clearing a slot past the end: nothing there
        next.resize(static_cast<std::size_t>(index + 1));
    }
    auto& slot = next[static_cast<std::size_t>(index)];
    if (sampleId.empty())
        slot = {}; // cleared: nothing of the old instrument stays (its plug-in included)
    else
    {
        slot.playback.sample = sampleId;
        slot.name = name;
        slot.plugin = {};
    }
    while (! next.empty() && ! next.back().used())
        next.pop_back();
    if (next == bus.project().instruments)
        return false;
    bus.execute(edit::makeSetValue("INSTRUMENT", instrumentsValue(), std::move(next), edit::Coalesce::No));
    return true;
}
bool trackerLoadInstrument(edit::CommandBus& bus, int index, const model::SampleRef& ref, std::int64_t frames,
                           std::optional<std::int64_t> loopStart, bool sliced)
{
    if (index < 0 || index >= model::kTrackerInstruments || ref.id.empty())
        return false;
    const auto& p = bus.project();
    auto next = p.instruments;
    if (static_cast<int>(next.size()) <= index)
        next.resize(static_cast<std::size_t>(index + 1));
    model::TrackerInstrument fresh;
    fresh.playback.sample = ref.id;
    fresh.name = ref.name;
    frames = std::max<std::int64_t>(0, frames);
    fresh.playback.length = frames; // 0 = the whole sample
    if (loopStart)
        fresh.playback.loopStart = std::clamp<std::int64_t>(*loopStart, 0, frames > 0 ? frames : *loopStart);
    fresh.sliceNotes = sliced;
    if (next[static_cast<std::size_t>(index)] == fresh)
        return false;
    next[static_cast<std::size_t>(index)] = std::move(fresh);
    auto group = std::make_unique<edit::CommandGroup>("LOAD INSTRUMENT");
    if (p.sample(ref.id) == nullptr)
    {
        auto pool = p.samples;
        pool.push_back(ref);
        group->add(edit::makeSetValue("LOAD INSTRUMENT", samplePoolValue(), std::move(pool), edit::Coalesce::No));
    }
    group->add(edit::makeSetValue("LOAD INSTRUMENT", instrumentsValue(), std::move(next), edit::Coalesce::No));
    bus.execute(std::move(group));
    return true;
}

bool trackerLoadPluginInstrument(edit::CommandBus& bus, int index, const std::string& pluginId, const std::string& name,
                                 int outputTrack)
{
    if (index < 0 || index >= model::kTrackerInstruments || pluginId.empty())
        return false;
    auto next = bus.project().instruments;
    if (static_cast<int>(next.size()) <= index)
        next.resize(static_cast<std::size_t>(index + 1));
    model::TrackerInstrument fresh;
    fresh.name = name;
    fresh.plugin.id = pluginId;
    fresh.plugin.name = name;
    fresh.outputTrack = std::clamp(outputTrack, 0, core::kTracks - 1);
    if (next[static_cast<std::size_t>(index)] == fresh)
        return false;
    next[static_cast<std::size_t>(index)] = std::move(fresh);
    bus.execute(edit::makeSetValue("LOAD INSTRUMENT", instrumentsValue(), std::move(next), edit::Coalesce::No));
    return true;
}

namespace
{
class RecordInstrumentState final : public edit::Command
{
public:
    RecordInstrumentState(int index, std::string id) : Command(edit::CommandKind::Other), index_(index), id_(std::move(id)) {}
    std::string_view label() const override { return "PLUG-IN STATE"; }
    void apply(model::Project& p) override
    {
        if (index_ < static_cast<int>(p.instruments.size()))
            p.instruments[static_cast<std::size_t>(index_)].plugin.state = id_;
    }
    std::unique_ptr<edit::Command> inverse(const model::Project&) const override { return nullptr; } // no undo step
    void collectChanges(edit::ChangeSet& c) const override
    {
        c.add(edit::StructuralChange {edit::Structure::Sample, core::Scope::project(), {}});
    }
    std::size_t sizeBytes() const override { return sizeof(*this) + id_.capacity(); }

private:
    int index_;
    std::string id_;
};
} // namespace

bool trackerRecordInstrumentState(edit::CommandBus& bus, int index, const std::string& stateId)
{
    const auto& list = bus.project().instruments;
    if (index < 0 || index >= static_cast<int>(list.size()) || ! list[static_cast<std::size_t>(index)].isPlugin() ||
        list[static_cast<std::size_t>(index)].plugin.state == stateId)
        return false;
    bus.execute(std::make_unique<RecordInstrumentState>(index, stateId));
    bus.markModified({}); // dirty without an undo step
    return true;
}

namespace
{
model::Phrase* phraseIn(std::vector<model::TrackerInstrument>& list, int instrument, int phrase) noexcept
{
    if (instrument < 0 || instrument >= static_cast<int>(list.size()))
        return nullptr;
    auto& phrases = list[static_cast<std::size_t>(instrument)].phrases;
    return phrase >= 0 && phrase < static_cast<int>(phrases.size()) ? &phrases[static_cast<std::size_t>(phrase)] : nullptr;
}
bool commitInstruments(edit::CommandBus& bus, std::vector<model::TrackerInstrument> next, std::string_view label,
                       edit::Coalesce coalesce = edit::Coalesce::No) // Yes: a knob's turns are one undo step
{
    if (next == bus.project().instruments)
        return false;
    bus.execute(edit::makeSetValue(label, instrumentsValue(), std::move(next), coalesce));
    return true;
}
} // namespace

bool trackerSetInstrumentField(edit::CommandBus& bus, int instrument, InstrumentField field, std::int64_t value,
                               std::int64_t frames)
{
    auto next = bus.project().instruments;
    if (instrument < 0 || instrument >= static_cast<int>(next.size()) || ! next[static_cast<std::size_t>(instrument)].used())
        return false;
    auto& inst = next[static_cast<std::size_t>(instrument)];
    auto& in = inst.playback; // freesp16's settings (P1 one pool); the M2 knobs edit them until PLAYBACK takes over
    auto& env = inst.ampEnv;
    constexpr std::int64_t kWhole = model::playback::kWholeSample;
    const std::int64_t limit = frames > 0 ? frames : kWhole; // the sample's end
    const std::int64_t end = in.length <= 0 || in.length >= kWhole || in.start + in.length > limit ? limit
                                                                                                 : in.start + in.length;
    auto setEnd = [&](std::int64_t e) { // the length that ends at e (the whole sample when e is its end)
        e = std::clamp<std::int64_t>(e, in.start + 1, limit);
        in.length = e >= limit && frames > 0 ? kWhole : e - in.start;
    };
    constexpr int kMaxCents = 2400; // PLY-020: ±24 semitones
    const int semis = in.pitchCents / 100, cents = in.pitchCents - semis * 100;
    auto setPitch = [&](std::int64_t c) { in.pitchCents = static_cast<int>(std::clamp<std::int64_t>(c, -kMaxCents, kMaxCents)); };
    switch (field)
    {
        case InstrumentField::Start:
            in.start = std::clamp<std::int64_t>(value, 0, std::max<std::int64_t>(0, end - 1));
            setEnd(end);
            in.loopStart = std::clamp<std::int64_t>(in.loopStart, in.start, std::max(in.start, end - 1));
            break;
        case InstrumentField::End:
            setEnd(value);
            break;
        case InstrumentField::LoopStart: in.loopStart = std::clamp<std::int64_t>(value, in.start, std::max(in.start, end - 1)); break;
        case InstrumentField::Loop: in.loop = value != 0; break;
        case InstrumentField::Reverse: in.reverse = value != 0; break;
        case InstrumentField::Transpose: setPitch(std::clamp<std::int64_t>(value, -24, 24) * 100 + cents); break;
        case InstrumentField::Fine: setPitch(semis * 100 + std::clamp<std::int64_t>(value, -99, 99)); break;
        case InstrumentField::Volume: env.volume = static_cast<int>(std::clamp<std::int64_t>(value, 0, 127)); break;
        case InstrumentField::Envelope: env.bypass = value == 0; break;
        case InstrumentField::Attack: env.attack = static_cast<double>(std::clamp<std::int64_t>(value, 0, 127)) / 127.0; break;
        case InstrumentField::Hold: env.hold = static_cast<double>(std::clamp<std::int64_t>(value, 0, 128)) / 128.0; break;
        case InstrumentField::Release: env.release = static_cast<double>(std::clamp<std::int64_t>(value, 0, 128)) / 128.0; break;
        case InstrumentField::Slices:
            inst.sliceNotes = value >= 2;
            if (value >= 2)
                inst.slices.gridCount = slice::validCount(static_cast<int>(std::min<std::int64_t>(value, 64)));
            break;
        case InstrumentField::OutputTrack: inst.outputTrack = static_cast<int>(std::clamp<std::int64_t>(value, 0, core::kTracks - 1)); break;
    }
    return commitInstruments(bus, std::move(next), "INSTRUMENT", edit::Coalesce::Yes);
}

bool trackerSetKit(edit::CommandBus& bus, int pad, int instrument)
{
    return trk::setKit(bus, pad, instrument);
}

int trackerKitInstrument(const model::Project& p, int pad) noexcept
{
    const auto& kit = p.song.kit;
    if (pad < 0 || pad >= core::kPads)
        return -1;
    return pad < static_cast<int>(kit.size()) && kit[static_cast<std::size_t>(pad)] >= 0 ? kit[static_cast<std::size_t>(pad)]
                                                                                          : pad;
}

std::string trackerInstrumentLabel(const model::Project& p, int index)
{
    if (index < 0 || index >= static_cast<int>(p.instruments.size()))
        return {};
    const auto& in = p.instruments[static_cast<std::size_t>(index)];
    if (! in.used())
        return {};
    if (! in.name.empty())
        return in.name;
    if (in.isPlugin())
        return ! in.plugin.name.empty() ? in.plugin.name : in.plugin.id;
    const auto* ref = p.sample(in.sample());
    return ref != nullptr && ! ref->name.empty() ? ref->name : in.sample();
}

int trackerDuplicateInstrument(edit::CommandBus& bus, int index, int limit)
{
    const auto& p = bus.project();
    limit = std::clamp(limit, 1, model::kTrackerInstruments);
    if (index < 0 || index >= static_cast<int>(p.instruments.size()) || index >= limit ||
        ! p.instruments[static_cast<std::size_t>(index)].used())
        return -1;
    auto used = [&](int i) {
        return i < static_cast<int>(p.instruments.size()) && p.instruments[static_cast<std::size_t>(i)].used();
    };
    int to = -1;
    for (int k = 1; k < limit && to < 0; ++k)
        if (const int i = (index + k) % limit; ! used(i))
            to = i;
    if (to < 0)
        return -1;
    auto next = p.instruments;
    if (static_cast<int>(next.size()) <= to)
        next.resize(static_cast<std::size_t>(to + 1));
    next[static_cast<std::size_t>(to)] = next[static_cast<std::size_t>(index)];
    bus.execute(edit::makeSetValue("DUPLICATE INSTRUMENT", instrumentsValue(), std::move(next), edit::Coalesce::No));
    return to;
}

bool trackerAssignSample(edit::CommandBus& bus, int index, const SampleLoad& load)
{
    if (index < 0 || index >= model::kTrackerInstruments || load.ref.id.empty())
        return false;
    const auto& p = bus.project();
    auto next = p.instruments;
    if (static_cast<int>(next.size()) <= index)
        next.resize(static_cast<std::size_t>(index + 1));
    auto& in = next[static_cast<std::size_t>(index)];
    if (in.isPlugin() || ! in.used())
    {
        in = {}; // a fresh sample instrument
        in.name = load.ref.name;
    }
    auto& pb = in.playback;
    pb.sample = load.ref.id;
    const std::int64_t frames = std::max<std::int64_t>(0, load.frames);
    if (load.keepRegion)
    {
        pb.start = std::clamp<std::int64_t>(pb.start, 0, frames);
        pb.length = std::clamp<std::int64_t>(pb.length > 0 ? pb.length : frames, 0, frames - pb.start);
        pb.loopStart = std::clamp<std::int64_t>(pb.loopStart, 0, frames);
    }
    else
    {
        pb.start = 0;
        pb.length = frames;
        pb.loopStart = load.loopStart ? std::clamp<std::int64_t>(*load.loopStart, 0, frames) : 0;
    }
    if (load.resetSlices)
        in.slices = {};
    if (next == p.instruments && p.sample(load.ref.id) != nullptr)
        return false;
    auto group = std::make_unique<edit::CommandGroup>("LOAD SAMPLE");
    if (p.sample(load.ref.id) == nullptr)
    {
        auto pool = p.samples;
        pool.push_back(load.ref);
        group->add(edit::makeSetValue("LOAD SAMPLE", samplePoolValue(), std::move(pool), edit::Coalesce::No));
    }
    group->add(edit::makeSetValue("LOAD SAMPLE", instrumentsValue(), std::move(next), edit::Coalesce::No));
    bus.execute(std::move(group));
    return true;
}

bool trackerRestoreInstrument(edit::CommandBus& bus, int index, const model::TrackerInstrument& before,
                              std::string_view label)
{
    if (index < 0 || index >= model::kTrackerInstruments)
        return false;
    auto next = bus.project().instruments;
    if (static_cast<int>(next.size()) <= index)
        next.resize(static_cast<std::size_t>(index + 1));
    next[static_cast<std::size_t>(index)] = before;
    while (! next.empty() && ! next.back().used())
        next.pop_back();
    if (next == bus.project().instruments)
        return false;
    bus.execute(edit::makeSetValue(label, instrumentsValue(), std::move(next), edit::Coalesce::No));
    return true;
}

bool isSoundParam(params::ParamId id) noexcept
{
    const auto key = params::spec(id).key;
    return key.starts_with("playback.") || key.starts_with("env.");
}

bool isLfoParam(params::ParamId id) noexcept
{
    return params::spec(id).key.starts_with("lfo.");
}

namespace
{
// The instrument's sound and LFO as a track (the catalogue's accessors address Track fields).
model::Track soundTrack(const model::TrackerInstrument& in)
{
    model::Track t;
    t.playback = in.playback;
    t.ampEnv = in.ampEnv;
    t.lfo = in.lfo;
    return t;
}
bool instrumentParamOk(params::ParamId id) noexcept
{
    return isSoundParam(id) || isLfoParam(id);
}
} // namespace

std::optional<double> instrumentParam(const model::Project& p, int instrument, params::ParamId id) noexcept
{
    if (! instrumentParamOk(id) || instrument < 0 || instrument >= static_cast<int>(p.instruments.size()))
        return std::nullopt;
    const auto& in = p.instruments[static_cast<std::size_t>(instrument)];
    if (in.sample().empty())
        return std::nullopt;
    return params::get(soundTrack(in), id);
}

bool setInstrumentParam(edit::CommandBus& bus, int instrument, params::ParamId id, double value)
{
    auto next = bus.project().instruments;
    if (! instrumentParamOk(id) || instrument < 0 || instrument >= static_cast<int>(next.size()))
        return false;
    auto& in = next[static_cast<std::size_t>(instrument)];
    if (in.sample().empty())
        return false;
    auto t = soundTrack(in);
    if (! params::set(t, id, value))
        return false;
    const std::string sample = in.playback.sample; // the sample stays the instrument's
    in.playback = t.playback;
    in.playback.sample = sample;
    in.ampEnv = t.ampEnv;
    in.lfo = t.lfo;
    return commitInstruments(bus, std::move(next), "INSTRUMENT", edit::Coalesce::Yes);
}

int trackerAddPhrase(edit::CommandBus& bus, int instrument)
{
    auto next = bus.project().instruments;
    if (instrument < 0 || instrument >= static_cast<int>(next.size()))
        return -1;
    auto& inst = next[static_cast<std::size_t>(instrument)];
    if (inst.sample().empty() || static_cast<int>(inst.phrases.size()) >= model::kPhrasesPerInstrument)
        return -1;
    model::Phrase p;
    p.rows.resize(static_cast<std::size_t>(p.lines));
    inst.phrases.push_back(std::move(p));
    const int index = static_cast<int>(inst.phrases.size()) - 1;
    inst.phrase = index;
    commitInstruments(bus, std::move(next), "NEW PHRASE");
    return index;
}

bool trackerSelectPhrase(edit::CommandBus& bus, int instrument, int phrase)
{
    auto next = bus.project().instruments;
    if (instrument < 0 || instrument >= static_cast<int>(next.size()))
        return false;
    auto& inst = next[static_cast<std::size_t>(instrument)];
    inst.phrase = phrase >= 0 && phrase < static_cast<int>(inst.phrases.size()) ? phrase : -1;
    return commitInstruments(bus, std::move(next), "PHRASE");
}

bool trackerSetPhraseLine(edit::CommandBus& bus, int instrument, int phrase, int line, int note, int velocity)
{
    auto next = bus.project().instruments;
    auto* p = phraseIn(next, instrument, phrase);
    if (p == nullptr || line < 0 || line >= p->lines)
        return false;
    p->rows.resize(static_cast<std::size_t>(p->lines));
    auto& row = p->rows[static_cast<std::size_t>(line)];
    row.note = static_cast<std::int8_t>(note == model::kPhraseNoteOff ? model::kPhraseNoteOff
                                        : note < 0               ? model::kPhraseNoNote
                                                                 : std::clamp(note, 0, kTrackerMaxNote));
    if (velocity > 0)
        row.velocity = static_cast<std::uint8_t>(std::clamp(velocity, 1, 127));
    return commitInstruments(bus, std::move(next), "PHRASE LINE");
}

bool trackerShiftPhraseLines(edit::CommandBus& bus, int instrument, int phrase, int line, bool insert)
{
    auto next = bus.project().instruments;
    auto* p = phraseIn(next, instrument, phrase);
    if (p == nullptr || line < 0 || line >= p->lines)
        return false;
    p->rows.resize(static_cast<std::size_t>(p->lines));
    const auto at = p->rows.begin() + line;
    if (insert) // the lines below move down; the last one falls off the end
    {
        p->rows.back() = model::PhraseRow {};
        std::rotate(at, p->rows.end() - 1, p->rows.end());
    }
    else // the lines below move up; an empty line comes in at the end
    {
        *at = model::PhraseRow {};
        std::rotate(at, at + 1, p->rows.end());
    }
    return commitInstruments(bus, std::move(next), insert ? "INSERT LINE" : "DELETE LINE");
}

bool trackerSetPhraseProps(edit::CommandBus& bus, int instrument, int phrase, int lines, int lpb, int loop, int baseNote)
{
    auto next = bus.project().instruments;
    auto* p = phraseIn(next, instrument, phrase);
    if (p == nullptr)
        return false;
    if (lines >= 0)
        p->lines = std::clamp(lines, 1, model::kPhraseMaxLines);
    if (lpb >= 0)
        p->lpb = std::clamp(lpb, 1, 16);
    if (loop >= 0)
        p->loop = loop != 0;
    if (baseNote >= 0)
        p->baseNote = std::clamp(baseNote, 0, kTrackerMaxNote);
    p->rows.resize(static_cast<std::size_t>(p->lines)); // lines past a shortened end go
    return commitInstruments(bus, std::move(next), "PHRASE", edit::Coalesce::Yes);
}
} // namespace domain
