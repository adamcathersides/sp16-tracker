#include "engine/Engine.h"

#include "engine/seq/FxLocks.h"
#include "fx/EffectRegistry.h"

#include <algorithm>
#include <cstring>

namespace engine
{
Engine::Engine() // rt-ok: message thread (the engine's buffers are allocated once, here)
{
    b_ = std::make_unique<BlockBuffers>();                    // rt-ok: constructor
    inCollect_ = std::make_unique<std::array<Block, kInputs>>(); // rt-ok: constructor
    inReady_ = std::make_unique<std::array<Block, kInputs>>();   // rt-ok: constructor
    outBlock_ = std::make_unique<std::array<Block, kOutputs>>(); // rt-ok: constructor
}

Engine::~Engine() = default;

void Engine::prepare(const EngineConfig& config) // rt-ok: message thread (allocates)
{
    config_ = config;
    const double fs = config.sampleRate > 0.0 ? config.sampleRate : base::kEngineRate;
    config_.sampleRate = fs;
    transport_.prepare(fs);
    switcher_.reset();
    sequencer_.prepare(fs);
    perf_.prepare(fs);
    perf_.setSequencer(&sequencer_);
    sources_.prepare(fs, kBlockFrames);
    mixer_.prepare(fs, kBlockFrames);
    mixer_.setTrimInMaster(false); // the output stage trims every logical output (MIX-023)
    router_.attach(&sources_, &mixer_);
    router_.prepare();
    matrix_.prepare();
    lfos_.prepare(fs);
    modSink_.attach(&sources_, &mixer_);
    ribbon_.prepare(fs);
    fx_.build(::fx::EffectRegistry::builtin(), {});
    fx_.prepare(fs, kBlockFrames);
    slots_.attach(&sources_, &fx_, &mixer_);
    outputs_.prepare(fs);
    outputs_.setTopology(config.topology);
    sampling_.prepare(fs);
    ctx_ = {};
    ctx_.sampleRate = fs;
    inFill_ = 0;
    inPresentCollect_.fill(false);
    inPresentReady_.fill(false);
    outValid_.fill(false);
    outPos_ = kBlockFrames;
}

// ---- the period adapter ----

void Engine::process(const AudioIO& io) noexcept
{
    const int numIn = std::min(io.numIn, kInputs);
    const int numOut = std::min(io.numOut, kOutputs);
    int done = 0;
    while (done < io.frames)
    {
        if (outPos_ == kBlockFrames)
        {
            processBlock();
            outPos_ = 0;
        }
        const int n = std::min(io.frames - done, std::min(kBlockFrames - outPos_, kBlockFrames - inFill_));
        // Outputs: the frames of the current engine block not handed out yet.
        for (int c = 0; c < numOut; ++c)
        {
            float* dst = io.out[c];
            if (dst == nullptr)
                continue;
            if (outValid_[static_cast<std::size_t>(c)])
                std::memcpy(dst + done, (*outBlock_)[static_cast<std::size_t>(c)].data() + outPos_,
                            sizeof(float) * static_cast<std::size_t>(n));
            else
                std::memset(dst + done, 0, sizeof(float) * static_cast<std::size_t>(n));
        }
        // Inputs: collected for the next engine block (one block late).
        for (int c = 0; c < kInputs; ++c)
        {
            const float* src = c < numIn && io.in != nullptr ? io.in[c] : nullptr;
            auto& blk = (*inCollect_)[static_cast<std::size_t>(c)];
            if (src != nullptr)
            {
                std::memcpy(blk.data() + inFill_, src + done, sizeof(float) * static_cast<std::size_t>(n));
                inPresentCollect_[static_cast<std::size_t>(c)] = true;
            }
            else if (inPresentCollect_[static_cast<std::size_t>(c)])
                std::memset(blk.data() + inFill_, 0, sizeof(float) * static_cast<std::size_t>(n)); // vanished mid-block
        }
        inFill_ += n;
        outPos_ += n;
        done += n;
        if (inFill_ == kBlockFrames)
        {
            std::swap(inCollect_, inReady_);
            inPresentReady_ = inPresentCollect_;
            inPresentCollect_.fill(false);
            inFill_ = 0;
        }
    }
}

// ---- one engine block ----

void Engine::processBlock() noexcept
{
    stepDrain();      // 1
    stepInputs();     // 2
    stepTransport();  // 3–5 (MIDI in and sync: later)
    stepProducers();  // 6
    stepModulation(); // 7 (MIDI out: later)
    stepTracks();     // 9
    stepSend();       // 10
    stepMaster();     // 11
    stepOutputs();    // 12
    stepTaps();       // 13 (14: the events are pushed by the stages as they happen)
    ++ctx_.blockIndex;
}

void Engine::stepDrain() noexcept
{
    if (drain_ != nullptr)
        drain_(drainUser_, *this);
}

void Engine::stepInputs() noexcept
{
    auto& b = *b_;
    for (int c = 0; c < kInputs; ++c)
        b.inputs[static_cast<std::size_t>(c)] =
            inPresentReady_[static_cast<std::size_t>(c)] ? (*inReady_)[static_cast<std::size_t>(c)].data() : nullptr;
    sampling_.input(b);
}

void Engine::stepTransport() noexcept
{
    auto& b = *b_;
    ctx_.sampleRate = config_.sampleRate;
    ctx_.frames = kBlockFrames;
    transport_.process(ctx_, b);
    chain_.process(ctx_, b.timing, switcher_, chainPlan_);
    arranger_.process(ctx_, b.timing, switcher_, transport_, arrangementPlan_);
    const auto r = switcher_.process(ctx_, b.timing, transport_, mixer_, events_);
    if (r.sceneChanged)
        outputs_.setScene(b.timing.scene);
}

void Engine::stepProducers() noexcept
{
    auto& b = *b_;
    sampling_.schedule(ctx_, b.timing, switcher_, &router_);
    sequencer_.collect(ctx_, b.timing, router_);
    perf_.process(ctx_, b.timing, router_);
    ribbon_.collect(ctx_, router_);
    router_.process();
    perf_.afterRouter(router_);
    ribbon_.observe(router_.blockEvents(), router_.padState());
}

void Engine::stepModulation() noexcept
{
    auto& b = *b_;
    lfos_.process(ctx_, b.timing.scene, router_.blockEvents(), matrix_);
    motion_.process(ctx_, b.timing, matrix_);
    ribbon_.publish(matrix_);
    seq::applyFxLocks(router_, fx_);
    matrix_.applyBlock(fx_, modSink_);
}

::fx::ProcessContext Engine::fxContext() const noexcept
{
    ::fx::ProcessContext pc {};
    pc.sampleRate = config_.sampleRate;
    pc.bpm = ctx_.bpm;
    pc.transportRunning = ctx_.playing;
    pc.triggerMask = 0;
    pc.triggerOffset.fill(-1);
    for (const auto& e : router_.blockEvents())
    {
        if (e.kind != notes::NoteKind::On && e.kind != notes::NoteKind::Half)
            continue;
        const int t = e.track & (kTracks - 1);
        if (((pc.triggerMask >> t) & 1u) == 0)
        {
            pc.triggerMask |= 1u << t;
            pc.triggerOffset[static_cast<std::size_t>(t)] = static_cast<std::int16_t>(e.frame);
        }
    }
    std::uint16_t midi = 0;
    for (int t = 0; t < kTracks; ++t)
        if (sources_.type(t) == notes::TrackType::Midi)
            midi = static_cast<std::uint16_t>(midi | 1u << t);
    pc.midiTrackMask = midi;
    return pc;
}

void Engine::stepTracks() noexcept
{
    auto& b = *b_;
    b.auxActive = false; // the aux writers of this block (preview, metronome) start from nothing
    fx_.beginBlock(fxContext(), ctx_.startedThisBlock);
    fx_.fillHooks(hooks_);
    slots_.process(b, hooks_);
}

void Engine::stepSend() noexcept { mixer_.processSend(*b_, hooks_); }

void Engine::stepMaster() noexcept
{
    auto& b = *b_;
    outputs_.monitor(b, mixer_);
    transport_.renderClick(ctx_, b);
    mixer_.processMaster(b, hooks_);
}

void Engine::stepOutputs() noexcept { outputs_.process(*b_, mixer_); }

void Engine::stepTaps() noexcept
{
    auto& b = *b_;
    outputs_.output(b);
    for (int c = 0; c < kOutputs; ++c)
    {
        const float* p = b.port[static_cast<std::size_t>(c)];
        outValid_[static_cast<std::size_t>(c)] = p != nullptr;
        if (p != nullptr)
            std::memcpy((*outBlock_)[static_cast<std::size_t>(c)].data(), p, sizeof(float) * kBlockFrames);
    }
    sampling_.capture(ctx_, b, outputs_.resampleTap(0), outputs_.resampleTap(1), transport_.startFrame());
}
} // namespace engine
