#include "domain/TrackerEdits.h"

#include "domain/ModelSlots.h"
#include "edit/CommandBus.h"
#include "edit/SetValue.h"
#include "model/Project.h"

#include <algorithm>
#include <cmath>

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

bool trackerSetNote(model::Pattern& pat, bool midiNotes, int track, int step, int note, int velocity) noexcept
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
    return lockChanged || ! (cell == before);
}

bool trackerClearStep(model::Pattern& pat, int track, int step)
{
    if (! validStep(step))
        return false;
    const std::size_t locks = pat.locks.size();
    const int cleared = clearSteps(pat, track & (core::kTracks - 1), std::uint64_t {1} << step); // cell + its locks
    return cleared > 0 || pat.locks.size() != locks;
}

bool trackerSetNote(edit::CommandBus& bus, TrackPattern at, int step, int note, int velocity)
{
    const auto& now = patternAt(bus.project(), at);
    model::Pattern next = now;
    if (! trackerSetNote(next, trackerMidiNotes(bus.project(), at), at.track, step, note, velocity) || next == now)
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
} // namespace domain
