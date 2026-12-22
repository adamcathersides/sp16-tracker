// Fork (0.10.0, design §6.2 / §6.2a / §6.6): the audio returns of MIDI pool slots — the external synth's audio back
// on LINE IN, through the slot's own FX1 / FX2 (+ its LFO), added into its OUTPUT TRACK's strip before the track's own
// inserts (track FX → fader → mute → sends → out, like any instrument).
//
//   planReturns()   which returns exist (pure; the engine runs it on every pool settings change, the app on its own
//                   copy for the MIDI page's notes): every MIDI slot with an AUDIO IN, lowest slot first. A slot with
//                   the same input and OUTPUT TRACK as an earlier one shares its return (no doubled audio; that
//                   return runs the lowest slot's FX: `shared`); a slot whose input overlaps a return on another track
//                   (or the same side in another mode, STEREO vs L / R) is refused (`clash`). The two input sides
//                   make at most kReturnLanes returns.
//   ReturnLanes     the lanes on the audio thread: each = a ThruSource (STEREO / L / R; a mono side on both sides of
//                   the channel), two units of its own FX bank and an LFO whose FX destinations reach those units.
//                   Lanes stick to their return (another return's change never touches a live one). A change of a
//                   lane (its return goes, moves to another track, or a shared return gets a new lowest slot) fades
//                   the lane's whole output — FX tails included — out over kReturnWetMs, then clears its FX state (no
//                   stale delay / reverb replays when the lane is reused), loads the new owner's FX and fades in
//                   (input 2 ms, output kReturnWetMs). A lane that did not render (muted track, no input) changes at
//                   once. Continuous: not gated by notes (drones and tails
//                   keep playing). A return is a BusInsert placed in the OUTPUT TRACK's insert chain after the
//                   instrument lane (a sample instrument's FX on that track never process the return) and before the
//                   track's own FX1 / FX2; the track is kept alive while its return renders. A muted track skips its
//                   inserts: the return is silent and costs nothing then.
//
// The FX: a second, small FxSlotBank built for kReturnLanes insert lanes only (no send / master, the other lanes have
// no effects) — the main bank's slot numbering (and its 64-bit running mask) and the instrument bank stay as they are.
// The SP-16's on-demand instances: EngineBridge::serviceFx provisions these lanes as it does the instrument lanes.
//
// Threads: build / prepare / attachPool on the message thread before the audio starts; the rest on the audio thread
// (no allocation, no locks). Each lane is touched only by its track's render (the fork-join split is per track).
#pragma once

#include "engine/Block.h"
#include "engine/BlockContext.h"
#include "engine/fx/FxSlotBank.h"
#include "engine/mix/Mixer.h"
#include "engine/mod/Lfo.h"
#include "engine/mod/ModMatrix.h"
#include "engine/sources/ThruSource.h"
#include "engine/voice/PoolSettings.h"
#include "model/LfoLaw.h"

#include <array>
#include <cstdint>

namespace fx
{
class EffectRegistry;
}

namespace engine::sources
{
inline constexpr int kReturnLanes = 2;
inline constexpr double kReturnWetMs = 20.0; // a lane's output fade (going, moving, a new owner's FX), tails included

// One return: its input as an input code (model/InputCodes.h: 0 LINE IN stereo, 1 LINE IN L, 2 LINE IN R; −1 =
// none), its OUTPUT TRACK and the lowest MIDI slot that names it (its FX / LFO run on the lane).
struct ReturnPlan
{
    std::int8_t input = -1;
    std::int8_t track = -1;
    std::int16_t owner = -1;
    friend bool operator== (const ReturnPlan&, const ReturnPlan&) = default;
};

struct ReturnPlans
{
    std::array<ReturnPlan, kReturnLanes> lane {};
    std::array<std::uint64_t, 2> clash {};  // bit i of slot i: its return is refused (the input plays on another track)
    std::array<std::uint64_t, 2> shared {}; // bit i of slot i: it shares a lower slot's return (that slot's FX)
    bool live() const noexcept { return lane[0].input >= 0 || lane[1].input >= 0; }
    bool clashes(int slot) const noexcept { return bit(clash, slot); }
    bool shares(int slot) const noexcept { return bit(shared, slot); }
    friend bool operator== (const ReturnPlans&, const ReturnPlans&) = default;

private:
    static bool bit(const std::array<std::uint64_t, 2>& m, int i) noexcept
    {
        return i >= 0 && i < 128 && ((m[static_cast<std::size_t>(i >> 6)] >> (i & 63)) & 1u) != 0;
    }
};

// `slots[i]` = pool slot i's settings (null = empty), i < count ≤ 128.
ReturnPlans planReturns(const voice::PoolSettings* const* slots, int count) noexcept;
ReturnPlans planReturns(const voice::PoolSettings* slots, int count) noexcept; // a contiguous pool

class ReturnLanes
{
public:
    // ---- message thread, before the audio starts ----
    void build(const ::fx::EffectRegistry& registry, ::fx::Instances instances, bool sleepWhenSilent);
    void prepare(double sampleRate);
    void attachPool(const voice::PoolSettings* pool, int count) noexcept
    {
        pool_ = pool;
        poolCount_ = count;
    }

    // ---- audio thread ----
    // The returns wanted from now (a changed lane fades out on its old track first, then starts on the new one).
    // Lanes stick: a wanted return that a lane already plays (same input and track) stays on that lane, so a change of
    // another return never interrupts it; only the others take a free lane.
    void setPlan(const ReturnPlans& p) noexcept;
    const ReturnPlans& plan() const noexcept { return plan_; }
    // Pool slot `index` changed: the lane it owns reloads its FX / its LFO (not a lane about to change: that one loads
    // its next owner's after its fade). Call after setPlan.
    void poolChanged(int index, bool fxChanged, bool lfoChanged) noexcept;
    // Block start (step 9, before the hooks): lane changes, the FX bank's block, the LFOs → the lanes' FX (`table` =
    // the LFOs' SYNC divisions, as the track LFOs').
    void beginBlock(const ::fx::ProcessContext& fxCtx, const BlockContext& ctx, const float* const* inputs,
                    int numInputs, model::lfo::SyncTable table = model::lfo::SyncTable::Steps) noexcept;
    // Puts each rendering lane into its track's insert chain (in front of what `h.insert[track]` holds now).
    void wrapHooks(mix::Hooks& h) noexcept;
    // The tracks a return renders on this block (kept alive by the track render).
    std::uint32_t trackMask() const noexcept { return trackMask_; }
    // A return is live on any lane (the monitor warning, design §6.2a).
    bool live() const noexcept { return trackMask_ != 0; }

    // ---- inspection (tests) ----
    const fxbank::FxSlotBank& fx() const noexcept { return fx_; }
    fxbank::FxSlotBank& fx() noexcept { return fx_; }
    const ReturnPlan& current(int lane) const noexcept { return lanes_[static_cast<std::size_t>(lane & 1)].cur; }

private:
    struct Insert final : mix::BusInsert
    {
        ReturnLanes* owner = nullptr;
        mix::BusInsert* next = nullptr;
        int lane = 0;
        void process(float* l, float* r) noexcept override;
    };
    struct Lane
    {
        ReturnPlan cur {};
        ThruSource thru {};
        Insert insert {};
        bool rendered = false, renderedPrev = false;
        float wet = 0.0f, wetTarget = 0.0f; // the lane's output gain (kWetMs ramps): fades the FX tails too
        std::array<fxbank::FxSlotSettings, fxbank::kInsertUnits> loaded {}; // the FX the lane holds now
        mod::Lfo lfo {};
        const mod::LfoParams* lfoParams = nullptr;
        bool lfoDirty = true;
        float lfoSpeedSet = -1.0f;
        params::ParamId applied = mod::kNoDest;
        alignas(16) float l[kBlockFrames] {};
        alignas(16) float r[kBlockFrames] {};
    };
    void render(int lane, float* l, float* r) noexcept;
    void load(int lane) noexcept;  // the owner's FX + LFO into the lane (none: Off)
    void swap(int lane) noexcept;  // the lane takes the plan's return: FX state cleared, its owner's FX, fade in
    void advance(int lane) noexcept;
    void runLfo(int lane, const BlockContext& ctx, model::lfo::SyncTable table) noexcept;
    static bool rendering(const Lane& ln) noexcept { return ln.cur.track >= 0 && ln.cur.input >= 0; }

    // A sink for the LFO's non-FX destinations (pitch, envelope, mixer): a live input has none of them.
    struct NoSink final : mod::ParamStateSink
    {
        bool modulate(int, params::ParamId, const mod::ModValue&) noexcept override { return false; }
        void release(int, params::ParamId) noexcept override {}
    };

    fxbank::FxSlotBank fx_;
    mod::ModMatrix matrix_;
    NoSink noSink_;
    std::array<Lane, kReturnLanes> lanes_ {};
    ReturnPlans plan_ {};
    const voice::PoolSettings* pool_ = nullptr;
    int poolCount_ = 0;
    double sampleRate_ = 44100.0;
    float wetStep_ = 1.0f / 882.0f; // kWetMs at the sample rate
    model::lfo::SyncTable table_ = model::lfo::SyncTable::Steps;
    std::uint32_t trackMask_ = 0;
    const float* const* inputs_ = nullptr;
    int numInputs_ = 0;
};
} // namespace engine::sources
