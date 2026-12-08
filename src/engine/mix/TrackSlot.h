// Step 9, the track render (plan §5.2, §7.3): for every track, source → FX1 → FX2 → strip, then the bus sums.
//
//   renderTrack(t)  SourceBank::render (sample voice, THRU input) into BlockBuffers::track[t]; a silent track whose
//                   inserts still ring (a delay tail) gets a cleared block and stays active (FxSlotBank tail claim);
//                   then Mixer::stripTrack (insert hooks, pan, mute, send tap, fader). Everything it writes belongs to
//                   track t (voice, envelope lane, insert slots, strip ramps, the track's mixer scratch).
//   process()       Mixer::beginTracks; the tracks of partition A here and of partition B on the fork-join helper
//                   (none = all here); then BlockBuffers::activeTracks from the per-track results and Mixer::endTracks
//                   (main / send bus in track order). The output does not depend on the partition or the threads.
//
// Partition, every block: the busy tracks (a source sounding, an insert ringing, kept alive) are dealt out in turn,
// the first to the caller, the second to the helper, and so on, among the tracks setHelperTracks() allows on the
// helper (all by default); idle tracks stay with the caller (their render is a strip's ramps). One busy track or none:
// the helper is not woken at all. MIDI / AS-1 tracks have no audio source: their render is silent and their strip
// idles.
#pragma once

#include "engine/BlockBuffers.h"
#include "engine/mix/Mixer.h"

#include <array>
#include <cstdint>

namespace engine::sources
{
class SourceBank;
}
namespace engine::fxbank
{
class FxSlotBank;
}
namespace engine::parallel
{
class ForkJoin;
}

namespace engine::mix
{
class TrackSlots
{
public:
    static constexpr std::uint32_t kAllTracks = (1u << kTracks) - 1u;

    // ---- set-up (message thread) ----
    void attach(sources::SourceBank* sources, fxbank::FxSlotBank* fx, Mixer* mixer) noexcept
    {
        sources_ = sources;
        fx_ = fx;
        mixer_ = mixer;
    }
    void setForkJoin(parallel::ForkJoin* fj) noexcept { forkJoin_ = fj; }
    // Fork (DESIGN-v2 §2b): the instrument FX bank — a track renders on silence while its instrument lane rings too.
    void setInstrumentFx(fxbank::FxSlotBank* fx) noexcept { instFx_ = fx; }

    // ---- audio thread ----
    void setHelperTracks(std::uint32_t mask) noexcept { helper_ = mask & kAllTracks; } // allowed on the helper
    // Tracks that render this block even when their source is silent (a cleared block: the analog filter's return
    // of a track still sounds). Set before process(), every block.
    void setKeepAlive(std::uint32_t mask) noexcept { keepAlive_ = mask & kAllTracks; }
    std::uint32_t helperTracks() const noexcept { return helper_; }
    // One block of step 9 (b.inputs: the post-limiter input channels; the hooks: FxSlotBank::fillHooks).
    void process(BlockBuffers& b, const Hooks& hooks) noexcept;
    // One track (process() calls it; public for the benches).
    void renderTrack(int track) noexcept;
    // This block's helper part: every other busy track among `allowed` (pure; tested).
    static std::uint32_t helperPart(std::uint32_t busy, std::uint32_t allowed) noexcept;

private:
    static void job(void* self, std::uint32_t mask) noexcept;

    sources::SourceBank* sources_ = nullptr;
    fxbank::FxSlotBank* fx_ = nullptr;
    fxbank::FxSlotBank* instFx_ = nullptr; // fork: the instrument FX lanes
    bool rings(int t) const noexcept; // an insert of the track rings (its own or its instrument lane's)
    Mixer* mixer_ = nullptr;
    parallel::ForkJoin* forkJoin_ = nullptr;
    std::uint32_t helper_ = kAllTracks;
    std::uint32_t busyTracks() const noexcept;
    // The block being rendered (set by process(), read by renderTrack on both threads).
    BlockBuffers* b_ = nullptr;
    const Hooks* hooks_ = nullptr;
    std::array<bool, kTracks> active_ {};
    std::uint32_t keepAlive_ = 0;
};
} // namespace engine::mix
