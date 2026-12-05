#include "app/EngineHost.h"

#include "deck/base/Log.h"
#include "deck/base/rt/RealtimeContract.h"
#include "deck/base/threads/Spawn.h"

#include <algorithm>

namespace app
{
EngineHost::EngineHost() : EngineHost(Options {}) {}

EngineHost::EngineHost(const Options& options)
{
    engine::EngineConfig config;
    config.sampleRate = core::kEngineRate; // the audio layer runs the client at this rate whatever the device's
    // The units hold only the effects in use (D7): every type in every slot costs RAM and start-up time there.
    config.fxInstances = options.lean ? ::fx::Instances::OnDemand : ::fx::Instances::AllTypes;
    config.fxSleep = options.lean; // and effects that only process silence sleep there (CPU)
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

bool EngineHost::startHelper(const base::threads::ThreadMap& map)
{
    if (helper_.joinable())
        return true;
    auto t = base::threads::spawn(map, base::threads::Role::Dsp,
                                  [this]
                                  {
                                      base::rt::ScopedRealtimeThread rt; // an audio thread (CLAP's is_audio_thread too)
                                      forkJoin_.workerLoop();
                                  },
                                  "dsp");
    if (! t)
    {
        DECK_LOG_WARN("audio", "dsp helper: %s", t.error().detail.c_str());
        return false;
    }
    helper_ = std::move(t.value());
    engine_->setForkJoin(&forkJoin_); // the device has not started: no render runs yet
    return true;
}

EngineHost::~EngineHost()
{
    // The device is stopped before the host goes (Bootstrap): the helper stops, the bridge frees what it holds, then
    // the engine.
    if (helper_.joinable())
    {
        forkJoin_.stop();
        helper_.join();
    }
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
