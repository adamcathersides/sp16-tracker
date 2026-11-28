// The engine in the application (plan §5.1, §7): the Engine, its bridge and the model → engine forwarder, and the
// device callback that runs it. The device's physical channels map to the engine's logical ports in pairs —
// outputs 1–2 MAIN, 3–4 OUT 3/4, 5–6 OUT 5/6, 7–8 OUT 7/8 as far as the device has them; inputs 1–2 the engine's
// first inputs (LINE IN L/R, model/InputCodes.h order) — the desktop's simple fixed map (the unit's comes from its
// board profile in P7).
//
// Threads: construct, prepare, collect and the bridge's message-thread calls on the message (UI) thread; process()
// on the device's audio thread; postNote from any thread.
#pragma once

#include "domain/EngineSync.h"
#include "domain/PadTriggers.h"
#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"
#include "hal/Audio.h"
#include "hal/Input.h"

#include <array>
#include <atomic>
#include <memory>

namespace audio::bridge
{
class BridgeSet;
}

namespace app
{
class EngineHost final : public hal::AudioCallback
{
public:
    // The engine is prepared for `outputChannels` / `inputChannels` device channels (the topology).
    EngineHost(int outputChannels, int inputChannels, double rate);
    ~EngineHost() override;

    engine::Engine& engine() noexcept { return *engine_; }
    engine::bridge::EngineBridge& bridge() noexcept { return *bridge_; }
    domain::EngineSync& sync() noexcept { return *sync_; }
    // The pads' fast path (domain/PadTriggers): the panel's reader thread posts the pad notes itself. attachPanel
    // starts the panel with it; padsDirect() tells the surface the pads no longer need the UI loop to sound. [message]
    domain::PadTriggers& triggers() noexcept { return *triggers_; }
    base::Result<void> attachPanel(hal::Panel& panel);
    bool padsDirect() const noexcept { return padsDirect_; }
    engine::UiFeed feed() const noexcept { return engine_->uiFeed(); }
    // Message thread, once per UI frame: frees what the engine retired, services the FX instances.
    void collect() { bridge_->collect(); }
    // The secondary devices' bridges around the engine (app/ExtAudioHost; null = none). The set must outlive the
    // device callback (take it out only with the device stopped, or keep it alive two periods longer).
    void setBridges(audio::bridge::BridgeSet* set) noexcept { bridges_.store(set, std::memory_order_release); }

    // hal::AudioCallback
    void prepare(const hal::AudioFormat& format) override;
    void process(const hal::AudioIO& io) noexcept override;

private:
    std::unique_ptr<engine::Engine> engine_;
    std::unique_ptr<engine::bridge::EngineBridge> bridge_;
    std::unique_ptr<domain::EngineSync> sync_;
    std::unique_ptr<domain::PadTriggers> triggers_;
    bool padsDirect_ = false;
    std::array<float*, engine::Engine::kOutputs> out_ {};
    std::array<const float*, engine::Engine::kInputs> in_ {};
    int pairs_ = 1, inputs_ = 0;
    std::atomic<audio::bridge::BridgeSet*> bridges_ {nullptr};
};
} // namespace app
