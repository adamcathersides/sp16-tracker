#include "services/interop/sp16/StockIR.h"

#include <cstdio>
#include <map>

namespace services::interop::sp16::ir
{
namespace
{
constexpr auto Ob = Evidence::Observed, Doc = Evidence::Documented, As = Evidence::Assumed;

// clang-format off
constexpr PropDesc<ProjectProps> kProject[] = {
    row("masterVolume", "", Doc, &ProjectProps::masterVolume),
    row("headphoneVolume", "", Doc, &ProjectProps::headphoneVolume),
    row("sendTrackVolume", "", Doc, &ProjectProps::sendTrackVolume),
    row("monitorVolume", "", Doc, &ProjectProps::monitorVolume),
    row("bDaveSmithFilter", "", Doc, &ProjectProps::afsEnabled),
    row("daveSmithRouteMode", "", Ob, &ProjectProps::afsRouteMode),
    row("daveSmithSendMode", "", Ob, &ProjectProps::afsSendMode),
    row("daveSmithSendTrack", "", As, &ProjectProps::afsSendTrack),
    row("bSoftLimitter", "", As, &ProjectProps::softLimiter), // sic
    row("bPlayArrangement", "", As, &ProjectProps::playArrangement),
    row("swingRate", "", Doc, &ProjectProps::swingRate),
    row("projectBpm", "", Doc, &ProjectProps::bpm),
    any("patternQuantizeUnit", "", Ob, &ProjectProps::patternQuantize),
    any("padQuantizeUnit", "", Ob, &ProjectProps::padQuantize),
    row("padSequenceStart", "", As, &ProjectProps::padSequenceStart),
    row("sceneIndex", "", Doc, &ProjectProps::sceneIndex),
    row("patternIndex", "", Doc, &ProjectProps::patternIndex),
    row("projectFilePath", "", Doc, &ProjectProps::projectFilePath),
    row("versionNo", "", Ob, &ProjectProps::versionNo),
    row("minorVersionNo", "", Ob, &ProjectProps::minorVersionNo),
};
constexpr PropDesc<SceneProps> kScene[] = {
    row("colourIndex", "", Ob, &SceneProps::colour),
    row("name", "", Doc, &SceneProps::name),
    row("bpm", "", Doc, &SceneProps::bpm),
};
constexpr PropDesc<TrackProps> kTrack[] = {
    row("trackMode", "", Ob, &TrackProps::trackMode),
    row("triggerMode", "", Ob, &TrackProps::triggerMode),
    row("chokeGroup", "", Ob, &TrackProps::chokeGroup),
    row("volume", "", Doc, &TrackProps::volume),
    row("pan", "", Doc, &TrackProps::pan),
    row("soloSetting", "", Doc, &TrackProps::solo),
    row("muteSetting", "", Doc, &TrackProps::mute),
    row("colourIndex", "", Doc, &TrackProps::colour),
    row("instrument", "", Doc, &TrackProps::instrument),
    row("assignableOutCh", "", As, &TrackProps::assignableOutCh),
};
constexpr PropDesc<Playback> kPlayback[] = {
    row("startSample", "", Doc, &Playback::start),
    row("loopStartSample", "", Doc, &Playback::loopStart),
    row("lengthSample", "", Doc, &Playback::length),
    row("bLoop", "", Doc, &Playback::loop),
    row("bReverse", "", Doc, &Playback::reverse),
    row("pitchCent", "", Doc, &Playback::pitchCent),
    row("stretchMode", "", Ob, &Playback::stretchMode),
    row("audioSourceUrl", "", Ob, &Playback::url),
    row("bBypass", "", Doc, &Playback::bypass),
};
constexpr PropDesc<AmpEnv> kAmpEnv[] = {
    row("attackNorm", "attack", Ob, &AmpEnv::attack),
    row("holdNorm", "hold", Ob, &AmpEnv::hold),
    row("releaseNorm", "release", Ob, &AmpEnv::release),
    row("volumeIndex", "", Ob, &AmpEnv::volume),
    row("bSync", "sync", Ob, &AmpEnv::sync),
    row("bVelocityEffective", "velocitySensitive", Ob, &AmpEnv::velocitySensitive),
    row("bRetriggerMode", "retrigger", Ob, &AmpEnv::retrigger),
    row("attackCurveType", "attackCurve", Ob, &AmpEnv::attackCurve),
    row("releaseCurveType", "releaseCurve", Ob, &AmpEnv::releaseCurve),
    row("bBypass", "bypass", Ob, &AmpEnv::bypass),
};
constexpr PropDesc<Sequencer> kSequencer[] = {
    row("retriggerCount", "", As, &Sequencer::retriggerCount),
    any("retriggerSpeed", "", Ob, &Sequencer::retriggerSpeed),
    row("offset", "", As, &Sequencer::offset),
    any("stepShiftArea", "", Ob, &Sequencer::stepShiftArea),
    row("transpose", "", As, &Sequencer::transpose),
};
constexpr PropDesc<Slice> kSlice[] = {
    array("grids", "", Doc, &Slice::grids),
    row("nGrids", "", Doc, &Slice::gridCount),
    row("windowOffset", "", Doc, &Slice::windowOffset),
};
constexpr PropDesc<Scale> kScale[] = {
    any("scaleType", "", Ob, &Scale::type),
    row("keyShift", "", As, &Scale::keyShift),
    row("windowOffset", "", As, &Scale::windowOffset),
};
constexpr PropDesc<MidiScale> kMidiScale[] = {
    any("scaleTypeMidi", "", Ob, &MidiScale::type),
    row("scalePosition", "", Ob, &MidiScale::position),
    row("rootNote", "", Ob, &MidiScale::rootNote),
};
constexpr PropDesc<Effect> kEffect[] = {
    row("effectType", "", Ob, &Effect::type),
    array("params", "", Ob, &Effect::params),
    row("bSync", "sync", Ob, &Effect::sync),
    row("bLookAhead", "lookAhead", As, &Effect::lookAhead),
    row("bBypass", "bypass", Ob, &Effect::bypass),
    row("bType1", "", Ob, &Effect::option1),
    row("bType2", "", Ob, &Effect::option2),
    row("type1", "", As, &Effect::type1),
    row("type2", "", As, &Effect::type2),
};
constexpr PropDesc<Send> kSend[] = {
    row("sendChannel", "", Doc, &Send::channel),
    row("sendAmount", "", Doc, &Send::amount),
};
constexpr PropDesc<Lfo> kLfo[] = {
    row("speed", "", Ob, &Lfo::speed),
    row("depth", "", Doc, &Lfo::depth),
    row("phaseOffset", "", Doc, &Lfo::phaseOffset),
    row("destination", "", Doc, &Lfo::destination),
    row("type", "", Ob, &Lfo::shape),
    row("triggerMode", "", Ob, &Lfo::triggerMode),
    row("triggerOn", "", Ob, &Lfo::triggerOn),
    row("sync", "", Doc, &Lfo::sync),
    row("randStartNum", "", Doc, &Lfo::randomStart),
    row("bypass", "", Doc, &Lfo::bypass),
};
constexpr PropDesc<MidiNote> kMidiNote[] = {
    row("note1", "", Ob, &MidiNote::note1),
    row("note2", "", Ob, &MidiNote::note2),
    row("note3", "", Ob, &MidiNote::note3),
    row("note4", "", Ob, &MidiNote::note4),
    row("velocity", "", Ob, &MidiNote::velocity),
    any("length", "", Ob, &MidiNote::length),
    row("MidiBypassFlg", "", As, &MidiNote::bypass),
};
// clang-format on
} // namespace
} // namespace services::interop::sp16::ir

namespace services::interop::sp16::ir
{
namespace
{
// Array elements cannot be pointed to by a member pointer: the CC rows read into flat members, copied into MidiCc's
// arrays after.
struct CcFlat
{
    B bypass;
    I pitchBend;
    B pitchBendActive;
    I aftertouch;
    B aftertouchActive;
    I n1, v1, n2, v2, n3, v3, n4, v4, n5, v5, n6, v6;
    B a1, a2, a3, a4, a5, a6;
};
// clang-format off
#define APP_CC(k) row("param" #k "CcNo", "", Ob, &CcFlat::n##k), row("param" #k "Value", "", Ob, &CcFlat::v##k), \
                  row("param" #k "Active", "", Ob, &CcFlat::a##k)
constexpr PropDesc<CcFlat> kCc1[] = {
    row("MidiBypassFlg", "", Ob, &CcFlat::bypass),
    row("pitchBendValue", "", Ob, &CcFlat::pitchBend),
    row("pitchBendActive", "", Ob, &CcFlat::pitchBendActive),
    row("afterTouchValue", "", Ob, &CcFlat::aftertouch),
    row("afterTouchActive", "", Ob, &CcFlat::aftertouchActive),
    APP_CC(3), APP_CC(4), APP_CC(5), APP_CC(6),
};
constexpr PropDesc<CcFlat> kCc2[] = {
    row("MidiBypassFlg", "", Ob, &CcFlat::bypass),
    APP_CC(1), APP_CC(2), APP_CC(3), APP_CC(4), APP_CC(5), APP_CC(6),
};
#undef APP_CC
constexpr PropDesc<MidiOther> kMidiOther[] = {
    row("bankselmsb", "bankMsb", Ob, &MidiOther::bankMsb),
    row("banksellsb", "bankLsb", Ob, &MidiOther::bankLsb),
    row("programchange", "program", Ob, &MidiOther::program),
};
constexpr PropDesc<MidiMode> kMidiMode[] = {
    row("midimode", "", Ob, &MidiMode::mode),
};
constexpr PropDesc<Pattern> kPattern[] = {
    row("Length", "", Doc, &Pattern::length),
    array("TrackMutes", "", Doc, &Pattern::mutes),
    array("TrackSolos", "", Doc, &Pattern::solos),
    blob("Steps", "", Doc, &Pattern::steps),
};
constexpr PropDesc<Routing> kRouting[] = {
    row("assignMode", "", Ob, &Routing::assignMode),
    any("headphoneOutCh", "", Ob, &Routing::headphone),
    row("effectMode", "", Ob, &Routing::fxMode),
    row("bDaveSmithFilter", "", Ob, &Routing::afsEnabled),
    row("daveSmithRouteMode", "", Ob, &Routing::afsRouteMode),
    row("daveSmithSendMode", "", Ob, &Routing::afsSendMode),
    row("daveSmithSendTrack", "", Ob, &Routing::afsSendTrack),
};
struct TrackRouting
{
    S output;
};
constexpr PropDesc<TrackRouting> kTrackRouting[] = {
    row("assignableOutCh", "outputAssign", Ob, &TrackRouting::output),
};
constexpr PropDesc<Arrangement> kArrangement[] = {
    row("length", "", Doc, &Arrangement::length),
    blob("Sections", "", Doc, &Arrangement::sections),
};
constexpr PropDesc<RibbonItem> kRibbonItem[] = {
    any("target", "", Ob, &RibbonItem::target),
    row("topValue", "", Doc, &RibbonItem::top),
    row("bottomValue", "", Doc, &RibbonItem::bottom),
};
struct PitchSetting
{
    I top, bottom;
};
constexpr PropDesc<PitchSetting> kPitchSetting[] = {
    row("topCent", "topValue", Ob, &PitchSetting::top),
    row("bottomCent", "bottomValue", Ob, &PitchSetting::bottom),
};
constexpr PropDesc<MidiPort> kMidiPort[] = {
    row("bUseClock", "", Doc, &MidiPort::clock),
    row("bUseStartStop", "", Doc, &MidiPort::startStop),
    row("bUseNoteCC", "", Doc, &MidiPort::noteCc),
    row("bUseSongPosition", "", Doc, &MidiPort::songPosition),
    array("channelNo", "", Doc, &MidiPort::channels),
};
struct Empty
{
};
constexpr PropDesc<Empty> kNone[] = {{"", "", Kind::Int, Doc}}; // nodes without properties of their own
// clang-format on

static_assert(uniqueNames(kProject) && uniqueNames(kScene) && uniqueNames(kTrack) && uniqueNames(kPlayback) &&
              uniqueNames(kAmpEnv) && uniqueNames(kSequencer) && uniqueNames(kSlice) && uniqueNames(kScale) &&
              uniqueNames(kMidiScale) && uniqueNames(kEffect) && uniqueNames(kSend) && uniqueNames(kLfo) &&
              uniqueNames(kMidiNote) && uniqueNames(kCc1) && uniqueNames(kCc2) && uniqueNames(kMidiOther) &&
              uniqueNames(kPattern) && uniqueNames(kRouting) && uniqueNames(kArrangement) &&
              uniqueNames(kRibbonItem) && uniqueNames(kPitchSetting) && uniqueNames(kMidiPort));

// One read: the report, the coverage tables by name.
struct Reader
{
    MigrationReport& report;
    std::vector<TableCoverage>* coverage;

    template <typename Ir, std::size_t N>
    void props(const Node& n, Ir& ir, const PropDesc<Ir> (&table)[N], std::string_view tableName,
               const std::string& where)
    {
        Coverage* c = nullptr;
        Coverage local;
        if (coverage != nullptr)
        {
            TableCoverage* tc = nullptr;
            for (auto& t : *coverage)
                if (t.table == tableName)
                    tc = &t;
            if (tc == nullptr)
            {
                coverage->push_back({tableName, std::vector<int>(N, 0), {}});
                tc = &coverage->back();
                for (const auto& r : table)
                    tc->rows.push_back(r.name);
            }
            local.hits = tc->hits;
            c = &local;
        }
        readProps(n, ir, table, report, where, c);
    }

    void unknownNode(const Node& n, const std::string& where)
    {
        report.add(Severity::Info, where + " › " + n.type, std::to_string(n.props.size()) + " properties", "",
                   "node not used by freesp16 (kept in the source)", Evidence::Documented);
    }

    void misplaced(const Node& n, const std::string& where, const std::string& why)
    {
        report.add(Severity::Lost, where + " › " + n.type, "", "", why + " (kept in the source)",
                   Evidence::Documented);
    }

    void noProps(const Node& n, const std::string& where)
    {
        Empty e;
        readProps(n, e, std::span<const PropDesc<Empty>>(kNone, 0), report, where);
    }
};

// The index of a numbered child: its suffix, else its position among the siblings of the same base type.
struct Placement
{
    std::map<std::string, int, std::less<>> running;

    std::optional<int> index(const Node& n, std::string_view base, bool& bySuffix)
    {
        const auto [b, suffix] = splitSuffix(n.type);
        if (b != base)
            return std::nullopt;
        const int pos = running[std::string(base)]++;
        bySuffix = suffix.has_value();
        return suffix ? *suffix : pos;
    }
};

std::string named(const std::string& where, std::string_view node) { return where + " › " + std::string(node); }

template <typename T, std::size_t N>
bool place(std::array<std::optional<T>, N>& slots, int k, const Node& n, Reader& r, const std::string& where)
{
    if (k < 0 || k >= static_cast<int>(N))
    {
        r.misplaced(n, where, "index out of range");
        return false;
    }
    if (slots[static_cast<std::size_t>(k)].has_value())
    {
        r.misplaced(n, where, "duplicate node");
        return false;
    }
    slots[static_cast<std::size_t>(k)].emplace();
    return true;
}

void readEffect(const Node& n, Effect& fx, Reader& r, const std::string& where)
{
    r.props(n, fx, kEffect, "Effect", where);
    for (const auto& c : n.children)
        r.unknownNode(c, where);
}

void readMidiTrack(const Node& n, Track& t, Reader& r, const std::string& where)
{
    r.noProps(n, where);
    for (const auto& c : n.children)
    {
        const auto w = named(where, c.type);
        if (c.type == "MidiNoteData" && ! t.midiNote)
            r.props(c, t.midiNote.emplace(), kMidiNote, "MidiNoteData", w);
        else if (c.type == "MidiCc1Data" && ! t.cc1)
        {
            CcFlat f;
            r.props(c, f, kCc1, "MidiCc1Data", w);
            auto& cc = t.cc1.emplace();
            cc.bypass = f.bypass;
            cc.pitchBend = f.pitchBend;
            cc.pitchBendActive = f.pitchBendActive;
            cc.aftertouch = f.aftertouch;
            cc.aftertouchActive = f.aftertouchActive;
            cc.number = {I {}, I {}, f.n3, f.n4, f.n5, f.n6};
            cc.value = {I {}, I {}, f.v3, f.v4, f.v5, f.v6};
            cc.active = {B {}, B {}, f.a3, f.a4, f.a5, f.a6};
        }
        else if (c.type == "MidiCc2Data" && ! t.cc2)
        {
            CcFlat f;
            r.props(c, f, kCc2, "MidiCc2Data", w);
            auto& cc = t.cc2.emplace();
            cc.bypass = f.bypass;
            cc.number = {f.n1, f.n2, f.n3, f.n4, f.n5, f.n6};
            cc.value = {f.v1, f.v2, f.v3, f.v4, f.v5, f.v6};
            cc.active = {f.a1, f.a2, f.a3, f.a4, f.a5, f.a6};
        }
        else if (c.type == "MidiOtherData" && ! t.midiOther)
            r.props(c, t.midiOther.emplace(), kMidiOther, "MidiOtherData", w);
        else if (c.type == "MidiModeData" && ! t.midiMode)
            r.props(c, t.midiMode.emplace(), kMidiMode, "MidiModeData", w);
        else
            r.unknownNode(c, where);
    }
}

void readTrack(const Node& n, Track& t, Reader& r, const std::string& where)
{
    r.props(n, t.props, kTrack, "TrackData", where);
    Placement fxPlace;
    for (const auto& c : n.children)
    {
        const auto w = named(where, c.type);
        bool bySuffix = false;
        if (c.type == "PlaybackData" && ! t.playback)
            r.props(c, t.playback.emplace(), kPlayback, "PlaybackData", w);
        else if (c.type == "AmpEnvelopeData" && ! t.ampEnv)
            r.props(c, t.ampEnv.emplace(), kAmpEnv, "AmpEnvelopeData", w);
        else if (c.type == "SequencerData" && ! t.seq)
            r.props(c, t.seq.emplace(), kSequencer, "SequencerData", w);
        else if (c.type == "SliceData" && ! t.slice)
            r.props(c, t.slice.emplace(), kSlice, "SliceData", w);
        else if (c.type == "ScaleSetting" && ! t.scale)
            r.props(c, t.scale.emplace(), kScale, "ScaleSetting", w);
        else if (c.type == "ScaleSettingMidi" && ! t.midiScale)
            r.props(c, t.midiScale.emplace(), kMidiScale, "ScaleSettingMidi", w);
        else if (auto k = fxPlace.index(c, "InsertFx", bySuffix))
        {
            if (place(t.insertFx, *k, c, r, where))
                readEffect(c, *t.insertFx[static_cast<std::size_t>(*k)], r, w);
        }
        else if (c.type == "SendData" && ! t.send)
            r.props(c, t.send.emplace(), kSend, "SendData", w);
        else if (c.type == "LfoData" && ! t.lfo)
            r.props(c, t.lfo.emplace(), kLfo, "LfoData", w);
        else if (c.type == "MidiTrackData")
            readMidiTrack(c, t, r, w);
        else
            r.unknownNode(c, where);
    }
}

void readRouting(const Node& n, Routing& rt, Reader& r, const std::string& where)
{
    r.props(n, rt, kRouting, "RoutingData", where);
    Placement place;
    std::array<bool, base::kTracks> seen {};
    for (const auto& c : n.children)
    {
        bool bySuffix = false;
        const auto k = place.index(c, "TrackRoutingData", bySuffix);
        if (! k)
        {
            r.unknownNode(c, where);
            continue;
        }
        if (*k < 0 || *k >= base::kTracks || seen[static_cast<std::size_t>(*k)])
        {
            r.misplaced(c, where, *k < 0 || *k >= base::kTracks ? "index out of range" : "duplicate node");
            continue;
        }
        seen[static_cast<std::size_t>(*k)] = true;
        TrackRouting tr;
        r.props(c, tr, kTrackRouting, "TrackRoutingData", named(where, c.type));
        rt.output[static_cast<std::size_t>(*k)] = tr.output;
        for (const auto& g : c.children)
            r.unknownNode(g, named(where, c.type));
    }
}

void readScene(const Node& n, int s, Scene& sc, Reader& r)
{
    const auto where = scenePath(s);
    r.props(n, sc.props, kScene, "SceneData", where);
    Placement place;
    for (const auto& c : n.children)
    {
        bool bySuffix = false;
        if (auto k = place.index(c, "TrackData", bySuffix))
        {
            if (! bySuffix)
                r.report.add(Severity::Info, named(where, c.type), "", "track " + std::to_string(*k + 1),
                             "placed by position (no number)", Evidence::Assumed);
            if (::services::interop::sp16::ir::place(sc.tracks, *k, c, r, where))
                readTrack(c, *sc.tracks[static_cast<std::size_t>(*k)], r, trackPath(s, *k));
        }
        else if (auto q = place.index(c, "PatternData", bySuffix))
        {
            int pq = *q;
            if (! bySuffix)
                r.report.add(Severity::Info, named(where, c.type), "", "pattern " + std::to_string(pq + 1),
                             "placed by position (no number)", Evidence::Assumed);
            else if (pq >= base::kPatterns && pq / base::kPatterns == s && pq < base::kPatterns * base::kScenes)
            {
                // Numbered across the project (scene × 16 + pattern), as some writers did.
                pq %= base::kPatterns;
                r.report.add(Severity::Info, named(where, c.type), "", "pattern " + std::to_string(pq + 1),
                             "numbered across the project", Evidence::Assumed);
            }
            if (::services::interop::sp16::ir::place(sc.patterns, pq, c, r, where))
            {
                auto& p = *sc.patterns[static_cast<std::size_t>(pq)];
                const auto w = where + " › Pattern " + std::to_string(pq + 1);
                r.props(c, p, kPattern, "PatternData", w);
                for (const auto& g : c.children)
                    r.unknownNode(g, w);
            }
        }
        else if (c.type == "SendFx" && ! sc.sendFx)
            readEffect(c, sc.sendFx.emplace(), r, named(where, "SendFx"));
        else if (c.type == "MasterFx" && ! sc.masterFx)
            readEffect(c, sc.masterFx.emplace(), r, named(where, "MasterFx"));
        else if (c.type == "RoutingData" && ! sc.routing)
            readRouting(c, sc.routing.emplace(), r, named(where, "RoutingData"));
        else
            r.unknownNode(c, where);
    }
}

void readRibbon(const Node& n, Ribbon& rb, Reader& r)
{
    const std::string where = "Ribbon";
    r.noProps(n, where);
    Placement sets;
    for (const auto& c : n.children)
    {
        bool bySuffix = false;
        if (auto u = sets.index(c, "UserSetting", bySuffix))
        {
            if (*u < 0 || *u >= kRibbonSets)
            {
                r.misplaced(c, where, "index out of range");
                continue;
            }
            const auto w = where + " › User " + std::to_string(*u + 1);
            r.noProps(c, w);
            Placement items;
            for (const auto& item : c.children)
            {
                bool itemSuffix = false;
                const auto k = items.index(item, "Item", itemSuffix);
                if (! k)
                {
                    r.unknownNode(item, w);
                    continue;
                }
                auto& slots = rb.user[static_cast<std::size_t>(*u)];
                if (::services::interop::sp16::ir::place(slots, *k, item, r, w))
                    r.props(item, *slots[static_cast<std::size_t>(*k)], kRibbonItem, "RibbonItem",
                            w + " › Item " + std::to_string(*k + 1));
            }
        }
        else if (c.type == "PitchSetting")
        {
            PitchSetting p;
            r.props(c, p, kPitchSetting, "PitchSetting", named(where, "PitchSetting"));
            rb.pitchTop = p.top;
            rb.pitchBottom = p.bottom;
        }
        else
            r.unknownNode(c, where);
    }
}
} // namespace

Result<Project> read(const Node& root, MigrationReport& report, std::vector<TableCoverage>* coverage)
{
    if (root.type != "ProjectData")
        return Result<Project>::failure("This is not a project (the tree is a " + root.type + ")");
    Reader r {report, coverage};
    Project p;
    r.props(root, p.props, kProject, "ProjectData", "Project");
    Placement place;
    for (const auto& c : root.children)
    {
        bool bySuffix = false;
        if (auto s = place.index(c, "SceneData", bySuffix))
        {
            if (::services::interop::sp16::ir::place(p.scenes, *s, c, r, "Project"))
                readScene(c, *s, *p.scenes[static_cast<std::size_t>(*s)], r);
        }
        else if (auto a = place.index(c, "ArrangementData", bySuffix))
        {
            if (p.arrangement)
                r.misplaced(c, "Project", "a second arrangement");
            else
                r.props(c, p.arrangement.emplace(), kArrangement, "ArrangementData", "Arrangement");
        }
        else if (c.type == "RibbonData" && ! p.ribbon)
            readRibbon(c, p.ribbon.emplace(), r);
        else if (c.type == "MidiSettingData" && ! p.midiIn && ! p.midiOut)
        {
            r.noProps(c, "MIDI");
            for (const auto& port : c.children)
            {
                if (port.type == "Input" && ! p.midiIn)
                    r.props(port, p.midiIn.emplace(), kMidiPort, "MidiPort", "MIDI › Input");
                else if (port.type == "Output" && ! p.midiOut)
                    r.props(port, p.midiOut.emplace(), kMidiPort, "MidiPort", "MIDI › Output");
                else
                    r.unknownNode(port, "MIDI");
            }
        }
        else
            r.unknownNode(c, "Project");
    }
    return p;
}
} // namespace services::interop::sp16::ir
