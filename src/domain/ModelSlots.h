// Addresses of the model values the domain's edits replace (edit::SetValue / edit::Exchange accessors): each names
// its target with the structural change it is (scene / track scope, pattern), so the engine forwarder rebuilds the
// right image. Scenes, tracks and patterns 0-based. Header-only.
#pragma once

#include "edit/Commands.h"
#include "model/Project.h"

namespace domain
{
namespace slots
{
inline model::Scene& sceneOf(model::Project& p, const edit::StructuralChange& w) noexcept
{
    return p.scenes[static_cast<std::size_t>(w.scope.scene.value() & (core::kScenes - 1))];
}
inline model::Track& trackOf(model::Project& p, const edit::StructuralChange& w) noexcept
{
    return sceneOf(p, w).tracks[static_cast<std::size_t>(w.scope.track.value() & (core::kTracks - 1))];
}
inline edit::StructuralChange trackChange(edit::Structure kind, int scene, int track) noexcept
{
    return {kind,
            core::Scope::ofTrack(core::SceneIndex {scene & (core::kScenes - 1)},
                                 core::TrackIndex {track & (core::kTracks - 1)}),
            {}};
}
inline edit::StructuralChange sceneChange(edit::Structure kind, int scene) noexcept
{
    return {kind, core::Scope::ofScene(core::SceneIndex {scene & (core::kScenes - 1)}), {}};
}
} // namespace slots

inline edit::ExchangeSlot<model::Pattern> patternValue(int scene, int pattern) noexcept
{
    return edit::patternSlot(core::SceneIndex {scene & (core::kScenes - 1)},
                             core::PatternIndex {pattern & (core::kPatterns - 1)});
}

// Fork (tracker): the project's instrument pool. A Sample change of the project scope: every track re-syncs its
// sample, and the app's sample sync loads the instruments with it (app/SampleHost::syncInstruments).
inline edit::ExchangeSlot<std::vector<model::TrackerInstrument>> instrumentsValue() noexcept
{
    return {[](model::Project& p, const edit::StructuralChange&) noexcept -> std::vector<model::TrackerInstrument>& {
                return p.instruments;
            },
            {edit::Structure::Sample, core::Scope::project(), {}}};
}

// Fork (DESIGN-v2 §2b): a scene value ≥ kInstrumentFxScene addresses pool instrument (scene − kInstrumentFxScene)'s
// own FX1 / FX2 (TrackerInstrument::insertFx) in effectValue — so every FX edit (domain/FxEdits) works on an
// instrument unchanged. The change is the project's Sample kind (the sample host resends the instrument's settings,
// its FX included); its `pattern` field carries the instrument (a Sample change never reads it).
inline constexpr int kInstrumentFxScene = 0x100;
constexpr int instrumentFxScene(int instrument) noexcept
{
    return kInstrumentFxScene + instrument;
}
constexpr bool isInstrumentFxScene(int scene) noexcept
{
    return scene >= kInstrumentFxScene;
}
namespace slots
{
inline model::EffectSlot& instrumentFxOf(model::Project& p, const edit::StructuralChange& w, int unit) noexcept
{
    static model::EffectSlot none; // rt-ok: message thread; an instrument past the list (never edited for real)
    const int i = w.pattern.value();
    if (i < 0 || i >= static_cast<int>(p.instruments.size()))
    {
        none = {};
        return none;
    }
    return p.instruments[static_cast<std::size_t>(i)].insertFx[static_cast<std::size_t>(unit & 1)];
}
} // namespace slots

// One effect slot: FX1 / FX2 of a track, or the scene's SEND / MASTER (FxSlot order 0–3); with an instrument scene
// (instrumentFxScene) FX1 / FX2 of that pool instrument.
inline edit::ExchangeSlot<model::EffectSlot> effectValue(int slot, int scene, int track) noexcept
{
    using W = edit::StructuralChange;
    using P = model::Project;
    if (isInstrumentFxScene(scene) && (slot & 3) < 2)
    {
        const W where {edit::Structure::Sample, core::Scope::project(), core::PatternIndex {scene - kInstrumentFxScene}};
        if ((slot & 3) == 0)
            return {[](P& p, const W& w) noexcept -> model::EffectSlot& { return slots::instrumentFxOf(p, w, 0); }, where};
        return {[](P& p, const W& w) noexcept -> model::EffectSlot& { return slots::instrumentFxOf(p, w, 1); }, where};
    }
    switch (slot & 3)
    {
    case 0:
        return {[](P& p, const W& w) noexcept -> model::EffectSlot& { return slots::trackOf(p, w).insertFx[0]; },
                slots::trackChange(edit::Structure::Effect, scene, track)};
    case 1:
        return {[](P& p, const W& w) noexcept -> model::EffectSlot& { return slots::trackOf(p, w).insertFx[1]; },
                slots::trackChange(edit::Structure::Effect, scene, track)};
    case 2:
        return {[](P& p, const W& w) noexcept -> model::EffectSlot& { return slots::sceneOf(p, w).sendFx; },
                slots::sceneChange(edit::Structure::Effect, scene)};
    default:
        return {[](P& p, const W& w) noexcept -> model::EffectSlot& { return slots::sceneOf(p, w).masterFx; },
                slots::sceneChange(edit::Structure::Effect, scene)};
    }
}

inline edit::ExchangeSlot<model::Lfo> lfoValue(int scene, int track) noexcept
{
    if (isInstrumentFxScene(scene)) // fork (DESIGN-v2 §2b): a pool instrument's LFO
        return {[](model::Project& p, const edit::StructuralChange& w) noexcept -> model::Lfo& {
                    static model::Lfo none; // rt-ok: message thread; an instrument past the list
                    const int i = w.pattern.value();
                    if (i < 0 || i >= static_cast<int>(p.instruments.size()))
                    {
                        none = {};
                        return none;
                    }
                    return p.instruments[static_cast<std::size_t>(i)].lfo;
                },
                {edit::Structure::Sample, core::Scope::project(), core::PatternIndex {scene - kInstrumentFxScene}}};
    return {[](model::Project& p, const edit::StructuralChange& w) noexcept -> model::Lfo& {
                return slots::trackOf(p, w).lfo;
            },
            slots::trackChange(edit::Structure::LfoTarget, scene, track)};
}

inline edit::ExchangeSlot<model::SliceSettings> sliceValue(int scene, int track) noexcept
{
    return {[](model::Project& p, const edit::StructuralChange& w) noexcept -> model::SliceSettings& {
                return slots::trackOf(p, w).slices;
            },
            slots::trackChange(edit::Structure::Track, scene, track)};
}

// A track's playback block (the sample it plays and the region): a Sample change reloads the slot.
inline edit::ExchangeSlot<model::Playback> playbackValue(int scene, int track) noexcept
{
    return {[](model::Project& p, const edit::StructuralChange& w) noexcept -> model::Playback& {
                return slots::trackOf(p, w).playback;
            },
            slots::trackChange(edit::Structure::Sample, scene, track)};
}

inline edit::ExchangeSlot<std::vector<model::SampleRef>> samplePoolValue() noexcept
{
    return {[](model::Project& p, const edit::StructuralChange&) noexcept -> std::vector<model::SampleRef>& {
                return p.samples;
            },
            {edit::Structure::Sample, core::Scope::project(), {}}};
}

inline edit::ExchangeSlot<model::MidiPortSettings> midiOutValue() noexcept
{
    return {[](model::Project& p, const edit::StructuralChange&) noexcept -> model::MidiPortSettings& {
                return p.midi.output;
            },
            {edit::Structure::MidiSettings, core::Scope::project(), {}}};
}

inline edit::ExchangeSlot<model::Track> trackValue(int scene, int track) noexcept
{
    return edit::trackSlot(core::SceneIndex {scene & (core::kScenes - 1)}, core::TrackIndex {track & (core::kTracks - 1)});
}
} // namespace domain
