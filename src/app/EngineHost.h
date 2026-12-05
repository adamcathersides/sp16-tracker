// The engine in the application (plan §5.1, §7): the Engine, its bridge and the model → engine forwarder, and the
// audio client that runs it (deck::audioio::Client). The client gets the engine's logical channels as they are —
// which device plays or delivers them is the audio layer's (app/AudioHost, audio/Patches.h); a channel no device has
// is null, and the engine treats it as absent.
//
// Threads: construct, collect and the bridge's message-thread calls on the message (UI) thread; process() on the
// master device's audio thread; postNote from any thread. startHelper() adds the engine's fork-join helper (role dsp:
// the unit's core 3), which renders part of the tracks; it stops with the host.
#pragma once

#include "deck/audioio/AudioIo.h"
#include "deck/base/threads/ThreadMap.h"
#include "deck/hal/Input.h"
#include "deck/os/Thread.h"
#include "domain/EngineSync.h"
#include "domain/PadTriggers.h"
#include "engine/Engine.h"
#include "engine/bridge/EngineBridge.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>


namespace app
{
class EngineHost final : public deck::audioio::Client
{
public:
    struct Options
    {
        bool lean = false; // the units: effects created on demand, silent effects asleep
    };
    EngineHost();
    explicit EngineHost(const Options& options);
    ~EngineHost() override;

    engine::Engine& engine() noexcept { return *engine_; }
    // The fork-join helper thread, before the device starts. False when it cannot start (one thread renders all).
    bool startHelper(const base::threads::ThreadMap& map);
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
    // The master's output latency in engine frames (0 = unknown: the engine assumes two periods). [any]
    void setOutputLatency(int frames) noexcept { outputLatency_.store(std::max(frames, 0), std::memory_order_relaxed); }

    // deck::audioio::Client
    void process(const deck::audioio::Block& block) noexcept override;

private:
    std::unique_ptr<engine::Engine> engine_;
    std::unique_ptr<engine::bridge::EngineBridge> bridge_;
    std::unique_ptr<domain::EngineSync> sync_;
    std::unique_ptr<domain::PadTriggers> triggers_;
    bool padsDirect_ = false;
    std::atomic<int> outputLatency_ {0};
    engine::parallel::ForkJoin forkJoin_;
    base::os::Thread helper_;
};
} // namespace app
