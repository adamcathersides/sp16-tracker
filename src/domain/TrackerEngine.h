// Fork, tracker: the project's instrument pool as the engine plays it — phrases (PhraseImage), each instrument's sound
// settings (PoolSettings with the slice table for its loaded sample), its sample buffer. One place for the live app
// (app/SampleHost: sends what changed) and RENDER AUDIO (domain/Render.cpp: a fresh offline engine gets everything).
// Message thread (allocates).
#pragma once

#include "engine/seq/PhrasePlayer.h"
#include "engine/voice/PoolSettings.h"
#include "fx/EffectDescriptor.h"
#include "model/Project.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>

namespace dsp
{
struct SampleBuffer;
}
namespace engine::bridge
{
class EngineBridge;
}

namespace domain::trk
{
// model::Phrase as the engine plays it.
std::unique_ptr<engine::seq::PhraseImage> phraseImage(const model::Phrase&);
// The phrase the engine's table holds for instrument `i` at `scene` (InstallKind::Phrase): scene 0 = the phrase its
// notes play (none while its phrases are off), k + 1 = its phrase k (Zxx); null = none (no such phrase, an instrument
// without a sample).
const model::Phrase* enginePhrase(const model::Project&, int instrument, int scene) noexcept;
// Instrument `i`'s settings without a slice table (an empty slot: the defaults); `insertTypes` = the engine's insert
// FX types (FxSlotBank::types(Insert)) for its FX1 / FX2.
engine::voice::PoolSettings poolSettingsOf(const model::Project&, int instrument,
                                           std::span<const ::fx::EffectDescriptor* const> insertTypes);
// `s` with the slice table an instrument's slice settings give its loaded sample of `frames`.
void addSlices(engine::voice::PoolSettings& s, const model::SliceSettings&, std::int64_t frames);

// Everything the pool needs on a fresh engine (an offline render): every phrase, every instrument's settings (its
// slice table for the buffer `sample` gives), every sample buffer (null = none). `wait` runs whenever the bridge's
// queue is full (a render runs a stopped block and collects) before the message is sent again. False = still full
// after that.
using PoolBuffer = std::function<const dsp::SampleBuffer*(int instrument)>;
bool installPool(engine::bridge::EngineBridge&, const model::Project&, const PoolBuffer& sample,
                 std::span<const ::fx::EffectDescriptor* const> insertTypes, const std::function<void()>& wait);
} // namespace domain::trk
