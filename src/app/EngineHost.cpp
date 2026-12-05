#include "app/EngineHost.h"

#include "deck/base/Log.h"

#include <algorithm>

namespace app
{
EngineHost::EngineHost()
{
    engine::EngineConfig config;
    config.sampleRate = core::kEngineRate; // the audio layer runs the client at this rate whatever the device's
    engine_ = std::make_unique<engine::Engine>();
    engine_->prepare(config);
    bridge_ = std::make_unique<engine::bridge::EngineBridge>(*engine_);
    sync_ = std::make_unique<domain::EngineSync>(*bridge_, engine_->fx());
    triggers_ = std::make_unique<domain::PadTriggers>(*bridge_);
}

base::Result<void> EngineHost::attachPanel(hal::Panel& panel)
{
    auto r = panel.start(triggers_.get());
    padsDirect_ = r.ok();
    return r;
}

EngineHost::~EngineHost()
{
    // The device is stopped before the host goes (Bootstrap): the bridge frees what it holds, then the engine.
    sync_.reset();
    triggers_.reset(); // the panel was stopped first (Bootstrap)
    bridge_.reset();
    engine_.reset();
}

void EngineHost::process(const deck::audioio::Block& b) noexcept
{
    engine::AudioIO e;
    e.in = b.in;
    e.numIn = std::min(b.numIn, engine::Engine::kInputs);
    e.out = b.out;
    e.numOut = std::min(b.numOut, engine::Engine::kOutputs);
    e.frames = b.frames;
    e.timeNs = b.wakeNs; // the MIDI time anchor (plan §9.1) and the device's output latency (0: two periods)
    e.outputLatencyFrames = outputLatency_.load(std::memory_order_relaxed);
    engine_->process(e);
}
} // namespace app
