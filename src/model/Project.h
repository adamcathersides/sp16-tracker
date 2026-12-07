// The document root (plan §4.1): the shape of the stock tree (ProjectData, SceneData×16, ArrangementData, RibbonData,
// MidiSettingData) plus what freesp16 adds (MIDI learn, the import origin, the sample pool). Plain values owned by the
// message thread, changed only through edit/ commands; the engine reads SceneImages built from it, never the model.
// A Project is ≈ 1.2 MB: allocate it on the heap (newProject()).
#pragma once

#include "model/TrackerSong.h"
#include "core/Limits.h"
#include "model/PlaybackGrid.h"
#include "model/Scene.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace model
{
struct ProjectSettings // ProjectData
{
    int masterVolume = 100, headphoneVolume = 100, sendTrackVolume = 100, monitorVolume = 100; // MONITOR LEVEL 100 (M p.33)
    AfsSettings afs {};
    bool softLimiter = false;
    bool playArrangement = false;
    int swing = 0;        // the odd steps' delay in % of a step, 0–75 (as the stock screen shows it)
    double tempo = 120.0; // BPM
    QuantizeUnit patternQuantize = QuantizeUnit::Pattern;
    QuantizeUnit padQuantize = QuantizeUnit::Step; // record QUANTIZE 1/16*
    QuantizeUnit recQuantize = QuantizeUnit::Off; // freesp16 REC QUANTIZE
    bool padStartsSequence = false;
    int currentScene = 0, currentPattern = 0;
    Unknown unknown {};
    friend bool operator== (const ProjectSettings&, const ProjectSettings&) = default;
};

struct Section // one arranger row
{
    int scene = 0, pattern = 0;
    int repeats = 1;
    std::optional<double> bpm {};
    Unknown unknown {};
    friend bool operator== (const Section&, const Section&) = default;
};

struct Arrangement
{
    std::vector<Section> sections {}; // ≤ core::kArrangerRows
    Unknown unknown {};
    friend bool operator== (const Arrangement&, const Arrangement&) = default;
};

struct RibbonItem
{
    std::string target {}; // parameter key ("" = none)
    double top = 1.0, bottom = 0.0;
    Unknown unknown {};
    friend bool operator== (const RibbonItem&, const RibbonItem&) = default;
};

inline constexpr int kRibbonUserSets = 2, kRibbonItems = 8; // USER1/USER2 × 8 targets

struct RibbonSettings // RibbonData
{
    std::array<std::array<RibbonItem, kRibbonItems>, kRibbonUserSets> user {};
    int pitchTopCents = 200, pitchBottomCents = -200; // TOUCH STRIP PITCH RANGE ±200 ct (M p.15; also PB receive)
    Unknown unknown {};
    friend bool operator== (const RibbonSettings&, const RibbonSettings&) = default;
};

inline constexpr std::array<int, core::kTracks> kDefaultChannels {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};

struct MidiPortSettings // MidiSettingData Input / Output
{
    bool clock = true, startStop = true, noteCc = true, songPosition = true;
    std::array<int, core::kTracks> channels = kDefaultChannels; // per track: 1–16 (IN: 0 = OFF)
    Unknown unknown {};
    friend bool operator== (const MidiPortSettings&, const MidiPortSettings&) = default;
};

struct MidiSettings
{
    MidiPortSettings input {}, output {};
    Unknown unknown {};
    friend bool operator== (const MidiSettings&, const MidiSettings&) = default;
};

struct MidiLearn // one learnt control: a CC (or note) of a channel drives a parameter of a track
{
    int channel = 1;   // 1–16
    int controller = 0; // CC number 0–127
    std::string param {}; // parameter key
    int track = -1;       // −1 = the selected track
    Unknown unknown {};
    friend bool operator== (const MidiLearn&, const MidiLearn&) = default;
};

struct SampleRef // a sample of the pool: tracks refer to it by id
{
    std::string id {};   // content hash
    std::string path {}; // "$Lib/…", "$Bundle/…", "$Ext:<name>/…" or absolute
    std::string name {};
    Unknown unknown {};
    friend bool operator== (const SampleRef&, const SampleRef&) = default;
};

// Fork (tracker, DESIGN.md §3.1): an instrument of the project's pool, played by a tracker step's INSTR (00–7F).
// B2: a sample of the pool, played whole; the instrument's own playback settings and plug-in / MIDI kinds come later.
// Fork (tracker, DESIGN.md §6a): a phrase of an instrument (Renoise's Phrase Editor): a one-track mini pattern that a
// note on the instrument plays instead of a single hit, transposed by the note (key tracking: Transpose).
inline constexpr int kPhraseNoNote = -1, kPhraseNoteOff = -2;
struct PhraseRow
{
    std::int8_t note = kPhraseNoNote; // MIDI note 0–119, −1 = empty, −2 = OFF
    std::uint8_t velocity = 127;      // 1–127
    friend bool operator== (const PhraseRow&, const PhraseRow&) = default;
};
inline constexpr int kPhraseMaxLines = 64, kPhrasesPerInstrument = 16;
struct Phrase
{
    int lines = 16;      // 1–64 (rows.size() follows)
    int lpb = 4;         // lines per beat, 1–16: the phrase's own speed
    bool loop = true;    // at its end: again from line 0, else it stops
    int baseNote = 60;   // Transpose: the note that plays the phrase as written (C-4)
    std::vector<PhraseRow> rows {};
    Unknown unknown {};
    friend bool operator== (const Phrase&, const Phrase&) = default;
};

struct TrackerInstrument
{
    std::string name {};   // shown in the INSTR list ("" = the sample's name)
    std::string sample {}; // the pool id of its sample (SampleRef::id, "" = empty slot)
    std::vector<Phrase> phrases {}; // ≤ kPhrasesPerInstrument
    int phrase = -1;                // Program mode: the phrase its notes play, −1 = phrases off (a plain hit)
    // Fork, tracker-first M2: how its sample plays (frames of the sample, as Playback; length kWholeSample = to the
    // end; the engine clamps against the loaded sample, PLY-001).
    std::int64_t start = 0, loopStart = 0, length = playback::kWholeSample;
    bool loop = false, reverse = false;
    int transpose = 0; // semitones, −48…+48
    int fine = 0;      // cents, −100…+100
    int volume = 127;  // 0–127 (127 = unity): the envelope's level for its notes
    // M2.2: its own amp envelope (display indices as AmpEnvelope / env.*); off = the track's envelope.
    bool envelope = false;
    int attack = 0, hold = 128, release = 0; // 0–127, 0–128, 0–128 (128 = INFINITY)
    // M2.3: slices as offsets — 0 = off, else 2–64 equal slices of [start, end): note C-4 plays slice 1, C#4 slice 2 …
    // (untransposed; notes outside the slices are silent).
    int slices = 0;
    // M3 (DESIGN-v2 §2): a PLUGIN instrument — a hosted CLAP synth (plugin.id non-empty; then `sample` is empty) whose
    // audio plays through its OUTPUT TRACK (0–15), whichever track plays its notes. Its state as a PLUGIN track's.
    PluginInstrument plugin {};
    int outputTrack = 0;
    bool isPlugin() const noexcept { return ! plugin.id.empty(); }
    bool used() const noexcept { return ! sample.empty() || isPlugin(); }
    Unknown unknown {};
    friend bool operator== (const TrackerInstrument&, const TrackerInstrument&) = default;
};
inline constexpr int kTrackerInstruments = 128; // INSTR 00–7F

// Where an imported project came from (a later importer can re-import an unedited one).
struct ProjectOrigin
{
    std::string format {};    // "" = made here; "sp16-prj" = a stock project / resume file
    std::string file {};      // the source's file name
    std::string contentId {}; // "sha256:<hex>" of the source's bytes
    int sourceVersion = 0, sourceMinorVersion = 0;
    int importer = 0; // the importer's version
    Unknown unknown {};
    friend bool operator== (const ProjectOrigin&, const ProjectOrigin&) = default;
    bool imported() const noexcept { return ! format.empty(); }
};

struct Project
{
    ProjectSettings settings {};
    ProjectOrigin origin {};
    std::array<Scene, core::kScenes> scenes;
    Arrangement arrangement {};
    RibbonSettings ribbon {};
    MidiSettings midi {};
    std::vector<MidiLearn> midiLearn {};
    std::vector<SampleRef> samples {};
    std::vector<TrackerInstrument> instruments {}; // fork (tracker): ≤ kTrackerInstruments, index = INSTR
    TrackerSong song {}; // fork (tracker-first): the tracker's patterns and order (TrackerSong.h)
    Unknown unknown {};
    friend bool operator== (const Project&, const Project&) = default;

    const SampleRef* sample(std::string_view id) const noexcept;
};

// A new project as the manual describes it: the header defaults plus the per-index ones (track n and scene n take
// palette colour n).
std::unique_ptr<Project> newProject();
} // namespace model
