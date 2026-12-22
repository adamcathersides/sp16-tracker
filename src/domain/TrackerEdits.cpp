#include "core/Names.h"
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
#include <cstdio>
#include <memory>

namespace domain
{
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
        slot.midi = {};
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

bool trackerLoadMidiInstrument(edit::CommandBus& bus, int index, int outputTrack)
{
    if (index < 0 || index >= model::kTrackerInstruments)
        return false;
    auto next = bus.project().instruments;
    if (static_cast<int>(next.size()) <= index)
        next.resize(static_cast<std::size_t>(index + 1));
    model::TrackerInstrument fresh;
    fresh.midi.enabled = true;
    fresh.outputTrack = std::clamp(outputTrack, 0, core::kTracks - 1);
    if (next[static_cast<std::size_t>(index)] == fresh)
        return false;
    next[static_cast<std::size_t>(index)] = std::move(fresh);
    bus.execute(edit::makeSetValue("LOAD MIDI", instrumentsValue(), std::move(next), edit::Coalesce::No));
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
    if (field >= InstrumentField::MidiPort && ! inst.isMidi())
        return false; // the MIDI fields belong to MIDI slots only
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
        case InstrumentField::MidiPort:
            inst.midi.port = static_cast<model::MidiPortSel>(std::clamp<std::int64_t>(value, 0, 2));
            inst.midi.hostPort.clear(); // DIN / USB / BOTH: no host device any more
            break;
        case InstrumentField::MidiChannel: inst.midi.channel = static_cast<int>(std::clamp<std::int64_t>(value, 1, 16)); break;
        case InstrumentField::MidiProgram: inst.midi.program = static_cast<int>(std::clamp<std::int64_t>(value, -1, 127)); break;
        case InstrumentField::MidiBankMsb: inst.midi.bankMsb = static_cast<int>(std::clamp<std::int64_t>(value, -1, 127)); break;
        case InstrumentField::MidiBankLsb: inst.midi.bankLsb = static_cast<int>(std::clamp<std::int64_t>(value, -1, 127)); break;
        case InstrumentField::MidiTranspose: inst.midi.transpose = static_cast<int>(std::clamp<std::int64_t>(value, -48, 48)); break;
        case InstrumentField::MidiVoices:
            inst.midi.voices = value != 0 ? model::MidiVoices::Mono : model::MidiVoices::Poly;
            break;
        case InstrumentField::MidiAudioIn:
            inst.midi.audioIn = static_cast<model::AudioReturn>(std::clamp<std::int64_t>(value, 0, 3));
            break;
        case InstrumentField::MidiSendEarly:
            inst.midi.sendEarlyTenthsMs = static_cast<int>(std::clamp<std::int64_t>(value, 0, 1000));
            break;
        case InstrumentField::MidiHostPort: return false; // a device is named, not numbered: trackerSetMidiHostPort
    }
    return commitInstruments(bus, std::move(next), "INSTRUMENT", edit::Coalesce::Yes);
}

bool trackerSetMidiHostPort(edit::CommandBus& bus, int instrument, const std::string& portName)
{
    auto next = bus.project().instruments;
    if (portName.empty() || instrument < 0 || instrument >= static_cast<int>(next.size()) ||
        ! next[static_cast<std::size_t>(instrument)].isMidi())
        return false;
    auto& m = next[static_cast<std::size_t>(instrument)].midi;
    m.port = model::MidiPortSel::Host;
    m.hostPort = portName;
    return commitInstruments(bus, std::move(next), "INSTRUMENT", edit::Coalesce::Yes);
}

bool trackerSetMeasuredSendEarly(edit::CommandBus& bus, int instrument, int tenthsMs)
{
    auto next = bus.project().instruments;
    if (instrument < 0 || instrument >= static_cast<int>(next.size()) || ! next[static_cast<std::size_t>(instrument)].isMidi())
        return false;
    next[static_cast<std::size_t>(instrument)].midi.sendEarlyTenthsMs = std::clamp(tenthsMs, 0, 1000);
    return commitInstruments(bus, std::move(next), "MEASURE"); // never merged with a knob's turns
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

namespace
{
// A host port's name for a slot's label: trimmed, at most 9 bytes (cut at a UTF-8 character's start), so that
// "<name> CH 02" fits the 15 characters a slot's name shows (TrackerView::kNameChars).
std::string shortPortName(const std::string& name)
{
    constexpr std::size_t kMax = 9;
    const auto first = name.find_first_not_of(' ');
    std::string s(core::utf8Prefix(first == std::string::npos ? std::string_view {} : std::string_view(name).substr(first), kMax));
    while (! s.empty() && s.back() == ' ')
        s.pop_back();
    return s;
}
} // namespace

std::string trackerInstrumentLabel(const model::Project& p, int index)
{
    if (index < 0 || index >= static_cast<int>(p.instruments.size()))
        return {};
    const auto& in = p.instruments[static_cast<std::size_t>(index)];
    if (! in.used())
        return {};
    if (! in.name.empty())
        return in.name;
    if (in.isMidi())
    {
        constexpr const char* kPorts[] = {"DIN", "USB", "BOTH"};
        char label[32];
        const int ch = std::clamp(in.midi.channel, 1, 16);
        if (in.midi.port == model::MidiPortSel::Host) // A7b: "USB Synth CH 02" — the device's name, short
        {
            const auto device = shortPortName(in.midi.hostPort);
            std::snprintf(label, sizeof label, "%s CH %02d", device.c_str(), ch);
            return label;
        }
        // "DIN CH 01": every place showing it already says MIDI (badge, chip caption, page line), 0.10.0 review.
        std::snprintf(label, sizeof label, "%s CH %02d", kPorts[std::clamp(static_cast<int>(in.midi.port), 0, 2)], ch);
        return label;
    }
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
    if (in.isPlugin() || in.isMidi() || ! in.used())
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
    if (in.sample().empty() && ! (in.isMidi() && isLfoParam(id))) // 0.10.0: a MIDI slot's LFO (on its return)
        return std::nullopt;
    return params::get(soundTrack(in), id);
}

bool setInstrumentParam(edit::CommandBus& bus, int instrument, params::ParamId id, double value)
{
    auto next = bus.project().instruments;
    if (! instrumentParamOk(id) || instrument < 0 || instrument >= static_cast<int>(next.size()))
        return false;
    auto& in = next[static_cast<std::size_t>(instrument)];
    if (in.sample().empty() && ! (in.isMidi() && isLfoParam(id)))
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
    if (! inst.used() || static_cast<int>(inst.phrases.size()) >= model::kPhrasesPerInstrument)
        return -1; // (sample, plug-in or MIDI slot)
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

bool trackerSetPhraseLine(edit::CommandBus& bus, int instrument, int phrase, int line, int note, int velocity, int column)
{
    auto next = bus.project().instruments;
    auto* p = phraseIn(next, instrument, phrase);
    if (p == nullptr || line < 0 || line >= p->lines)
        return false;
    p->rows.resize(static_cast<std::size_t>(p->lines));
    auto& row = p->rows[static_cast<std::size_t>(line)];
    column = std::clamp(column, 0, model::kPhraseMaxColumns - 1);
    row.setNote(column, static_cast<std::int8_t>(note == model::kPhraseNoteOff ? model::kPhraseNoteOff
                                                 : note < 0               ? model::kPhraseNoNote
                                                                          : std::clamp(note, 0, kTrackerMaxNote)));
    if (velocity > 0)
        row.setVelocity(column, static_cast<std::uint8_t>(std::clamp(velocity, 1, 127)));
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

bool trackerSetPhraseColumns(edit::CommandBus& bus, int instrument, int phrase, int columns)
{
    auto next = bus.project().instruments;
    auto* p = phraseIn(next, instrument, phrase);
    if (p == nullptr)
        return false;
    p->columns = std::clamp(columns, 1, model::kPhraseMaxColumns);
    return commitInstruments(bus, std::move(next), "COLUMNS", edit::Coalesce::Yes); // a knob's turns: one undo step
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
