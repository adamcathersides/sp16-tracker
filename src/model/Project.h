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
    int swing = 0;        // the odd steps' delay in % of a step, 0–75 (BPM/QUANTIZE; nothing plays it since 0.9.0)
    double tempo = 120.0; // BPM
    QuantizeUnit patternQuantize = QuantizeUnit::Pattern;
    QuantizeUnit padQuantize = QuantizeUnit::Step; // BPM/QUANTIZE's QUANTIZE (nothing records with it since 0.9.0)
    int currentScene = 0, currentPattern = 0;
    Unknown unknown {};
    friend bool operator== (const ProjectSettings&, const ProjectSettings&) = default;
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

// Fork (tracker, DESIGN-v2.md): an instrument of the project's pool, played by a tracker step's INSTR (00–7F).
// B2: a sample of the pool, played whole; the instrument's own playback settings and plug-in / MIDI kinds come later.
// Fork (tracker, DESIGN-v2.md appendix A2): a phrase of an instrument: a one-track mini pattern that a
// note on the instrument plays instead of a single hit, transposed by the note (key tracking: Transpose).
inline constexpr int kPhraseNoNote = -1, kPhraseNoteOff = -2;
struct PhraseRow
{
    std::int8_t note = kPhraseNoNote; // MIDI note 0–119, −1 = empty, −2 = OFF
    std::uint8_t velocity = 127;      // 1–127
    // Chord columns 2–4 (0.10.0): the same note / velocity pair; column 0 = note / velocity above.
    std::int8_t note2 = kPhraseNoNote, note3 = kPhraseNoNote, note4 = kPhraseNoNote;
    std::uint8_t velocity2 = 127, velocity3 = 127, velocity4 = 127;

    // Column 0–3 (out of range: column 0 / ignored).
    [[nodiscard]] std::int8_t noteAt (int column) const noexcept
    {
        switch (column)
        {
            case 1: return note2;
            case 2: return note3;
            case 3: return note4;
            default: return note;
        }
    }
    [[nodiscard]] std::uint8_t velocityAt (int column) const noexcept
    {
        switch (column)
        {
            case 1: return velocity2;
            case 2: return velocity3;
            case 3: return velocity4;
            default: return velocity;
        }
    }
    void setNote (int column, std::int8_t v) noexcept
    {
        switch (column)
        {
            case 1: note2 = v; break;
            case 2: note3 = v; break;
            case 3: note4 = v; break;
            default: note = v; break;
        }
    }
    void setVelocity (int column, std::uint8_t v) noexcept
    {
        switch (column)
        {
            case 1: velocity2 = v; break;
            case 2: velocity3 = v; break;
            case 3: velocity4 = v; break;
            default: velocity = v; break;
        }
    }
    friend bool operator== (const PhraseRow&, const PhraseRow&) = default;
};
inline constexpr int kPhraseMaxLines = 64, kPhrasesPerInstrument = 16, kPhraseMaxColumns = 4;
struct Phrase
{
    int lines = 16;      // 1–64 (rows.size() follows)
    int lpb = 4;         // lines per beat, 1–16: the phrase's own speed
    bool loop = true;    // at its end: again from line 0, else it stops
    int baseNote = 60;   // Transpose: the note that plays the phrase as written (C-4)
    int columns = 1;     // 1–4 note columns (chords); notes in hidden columns are kept
    std::vector<PhraseRow> rows {};
    Unknown unknown {};
    friend bool operator== (const Phrase&, const Phrase&) = default;
};

// Fork (0.10.0): a MIDI instrument — the slot sends its notes to external gear (design §6.1); its audio comes back
// from LINE IN (audioIn) through the slot's FX onto outputTrack. A slot is MIDI when `enabled`.
struct MidiInstrument
{
    bool enabled = false;
    MidiPortSel port = MidiPortSel::Din;
    int channel = 1;                    // 1–16
    int program = -1;                   // −1 = none, 0–127
    int bankMsb = -1, bankLsb = -1;     // −1 = none, 0–127
    int transpose = 0;                  // −48…+48 semitones
    MidiVoices voices = MidiVoices::Poly;
    AudioReturn audioIn = AudioReturn::Stereo;
    int sendEarlyTenthsMs = 0;          // 0–1000 (tenths of a millisecond: 0.0–100.0 ms)
    std::string hostPort {};            // port Host: the device's port name as listed (ALSA's), "" = none
    Unknown unknown {};
    friend bool operator== (const MidiInstrument&, const MidiInstrument&) = default;
};

struct TrackerInstrument
{
    std::string name {};   // shown in the INSTR list ("" = the sample's name)
    std::vector<Phrase> phrases {}; // ≤ kPhrasesPerInstrument
    int phrase = -1;                // Program mode: the phrase its notes play, −1 = phrases off (a plain hit)
    // P1 one pool (DESIGN-v2 §2a): a SAMPLE instrument is freesp16's sound — its Playback (playback.sample = the pool
    // id of its sample, "" = empty slot; region, loop, reverse, pitch, stretch), AmpEnvelope and SliceSettings (moved
    // points, grid, area) — edited by freesp16's PLAYBACK / AMP ENVELOPE / SET SLICE pages. A note plays it on the
    // note's track (its strip and FX).
    Playback playback {};
    AmpEnvelope ampEnv {};
    SliceSettings slices {};
    // SLICED notes: note C-4 + n plays slice n + 1 of the slice table, untransposed (pitch still applies); notes
    // outside the slices are silent. Off = notes play the region transposed.
    bool sliceNotes = false;
    // M3 (DESIGN-v2 §2): a PLUGIN instrument — a hosted CLAP synth (plugin.id non-empty; then it has no sample) whose
    // audio plays through its OUTPUT TRACK (0–15), whichever track plays its notes. Its state as a PLUGIN track's.
    PluginInstrument plugin {};
    int outputTrack = 0;
    // DESIGN-v2 §2b: the instrument's own FX1 / FX2 (freesp16's insert slots), self-contained — they process its sound
    // on the track that plays it, before that track's (the channel's) FX1 / FX2.
    std::array<EffectSlot, core::kInsertsPerTrack> insertFx {};
    // Its LFO (freesp16's): runs on the track that plays it; FX1 / FX2 destinations are its own FX.
    Lfo lfo {};
    // 0.10.0: a MIDI instrument (exactly one kind per slot; its outputTrack is the one above).
    MidiInstrument midi {};
    const std::string& sample() const noexcept { return playback.sample; }
    bool isPlugin() const noexcept { return ! plugin.id.empty(); }
    bool isMidi() const noexcept { return midi.enabled; }
    bool used() const noexcept { return ! playback.sample.empty() || isPlugin() || isMidi(); }
    Unknown unknown {};
    friend bool operator== (const TrackerInstrument&, const TrackerInstrument&) = default;
};
inline constexpr int kTrackerInstruments = 128; // INSTR 00–7F

struct Project
{
    ProjectSettings settings {};
    std::array<Scene, core::kScenes> scenes;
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
