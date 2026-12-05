// An app's audio devices as one set of logical channels (see AudioIo.h).
#include "deck/audioio/AudioIo.h"

#include "deck/os/Time.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace deck::audioio
{
// The master's callback (behind the rate converter when there is one): the master patch, the secondaries' bridges
// around the client, the copies and silences of the master's device channels.
class AudioIo::Port final : public hal::AudioCallback
{
public:
    Port(AudioIo& io) noexcept : io_(io) {}
    void setClient(Client* c) noexcept { client_ = c; }

    void prepare(const hal::AudioFormat& f) override // message thread, before the master starts
    {
        maxFrames_ = std::max(f.periodFrames, 1);
        scratch_.assign(static_cast<std::size_t>(io_.options_.outputs) * static_cast<std::size_t>(maxFrames_), 0.0f);
        if (client_ != nullptr)
            client_->prepare(f.rate, maxFrames_);
    }

    void process(const hal::AudioIO& io) noexcept override
    {
        const int numIn = io_.options_.inputs, numOut = io_.options_.outputs;
        const int frames = std::min(io.frames, maxFrames_);
        auto& set = io_.bridges_;
        set.beginPeriod(frames, io.periodIndex, io.wakeNs);
        const Patch patch = io_.masterPatch_.load();
        in_.fill(nullptr);
        out_.fill(nullptr);
        const int devIn = static_cast<int>(io.inputs.size()), devOut = static_cast<int>(io.outputs.size());
        for (int k = 0; k < patch.inputCount; ++k)
        {
            const auto& r = patch.inputs[static_cast<std::size_t>(k)];
            if (r.deviceChannel >= 0 && r.deviceChannel < devIn && r.logicalInput >= 0 && r.logicalInput < numIn &&
                in_[static_cast<std::size_t>(r.logicalInput)] == nullptr)
                in_[static_cast<std::size_t>(r.logicalInput)] = io.inputs[static_cast<std::size_t>(r.deviceChannel)];
        }
        // Outputs: a logical output's first unity device channel is its buffer; the others copy it after the client.
        std::uint64_t copies = 0, wanted = set.playedOutputs();
        for (int c = 0; c < devOut && c < kMaxLogical; ++c)
        {
            const auto& o = patch.outputs[static_cast<std::size_t>(c)];
            if (o.logicalOutput < 0 || o.logicalOutput >= numOut)
                continue;
            auto& slot = out_[static_cast<std::size_t>(o.logicalOutput)];
            if (slot == nullptr && o.gain == 1.0f)
                slot = io.outputs[static_cast<std::size_t>(c)];
            else
            {
                copies |= std::uint64_t {1} << c;
                wanted |= std::uint64_t {1} << o.logicalOutput;
            }
        }
        for (int l = 0; l < numOut; ++l)
            if (out_[static_cast<std::size_t>(l)] == nullptr && ((wanted >> l) & 1u) != 0)
                out_[static_cast<std::size_t>(l)] = scratch_.data() + static_cast<std::size_t>(l) * maxFrames_;
        set.collectInputs(in_.data(), numIn);

        if (client_ != nullptr)
        {
            Block b;
            b.in = in_.data();
            b.numIn = numIn;
            b.out = out_.data();
            b.numOut = numOut;
            b.frames = frames;
            b.periodIndex = io.periodIndex;
            b.wakeNs = io.wakeNs;
            client_->process(b);
        }

        for (int c = 0; c < devOut; ++c)
        {
            float* dst = io.outputs[static_cast<std::size_t>(c)];
            const Patch::Output o = c < kMaxLogical ? patch.outputs[static_cast<std::size_t>(c)] : Patch::Output {};
            const bool routed = o.logicalOutput >= 0 && o.logicalOutput < numOut;
            if (routed && ((copies >> c) & 1u) == 0)
                continue; // the client wrote it in place
            const float* src = routed ? out_[static_cast<std::size_t>(o.logicalOutput)] : nullptr;
            if (src == nullptr)
                std::memset(dst, 0, sizeof(float) * static_cast<std::size_t>(io.frames));
            else
                for (int i = 0; i < frames; ++i)
                    dst[i] = src[i] * o.gain;
        }
        set.endPeriod(out_.data(), numOut, frames);
    }

    void stopped() noexcept override
    {
        if (client_ != nullptr)
            client_->stopped();
    }

private:
    AudioIo& io_;
    Client* client_ = nullptr;
    int maxFrames_ = 1;
    std::vector<float> scratch_; // one period per logical output, for those only a secondary plays
    std::array<const float*, kMaxLogical> in_ {};
    std::array<float*, kMaxLogical> out_ {};
};

AudioIo::AudioIo(hal::AudioSystem& system, Options options) : system_(system), options_(std::move(options))
{
    options_.inputs = std::clamp(options_.inputs, 0, kMaxLogical);
    options_.outputs = std::clamp(options_.outputs, 0, kMaxLogical);
    if (! options_.clock)
        options_.clock = [] { return base::os::monotonicNs(); };
    devices_ = std::make_unique<DeviceManager>(system_, bridges_, options_.clock);
    devices_->setPolicy(options_.policy);
    port_ = std::make_unique<Port>(*this);
}

AudioIo::~AudioIo()
{
    stop();
    devices_.reset(); // the secondaries leave the bridge set while the master is stopped
}

base::Result<void> AudioIo::openMaster(const hal::AudioRequest& request)
{
    stop();
    converter_.reset();
    master_.reset();
    auto opened = system_.open(request);
    if (! opened)
        return opened.error();
    master_ = std::move(opened.value());
    const auto& f = master_->format();
    clientPeriod_ = f.periodFrames;
    if (MasterRateConverter::needed(f.rate, options_.clientRate))
    {
        MasterRateConverter::Options o;
        o.engineRate = options_.clientRate;
        converter_ = std::make_unique<MasterRateConverter>(*port_, o);
        clientPeriod_ = static_cast<int>(std::lround(f.periodFrames * options_.clientRate / f.rate));
    }
    MasterInfo m;
    m.id = request.id;
    m.rate = options_.clientRate; // the bridges run inside the client's callback: its rate and period
    m.period = std::max(clientPeriod_, 1);
    devices_->setMaster(m);
    return {};
}

base::Result<void> AudioIo::start(Client& client)
{
    if (master_ == nullptr)
        return base::Result<void>::failure("No audio device", "openMaster first");
    port_->setClient(&client);
    return master_->start(converter_ != nullptr ? static_cast<hal::AudioCallback&>(*converter_)
                                                : static_cast<hal::AudioCallback&>(*port_));
}

void AudioIo::stop()
{
    if (master_ != nullptr)
        master_->stop();
}
} // namespace deck::audioio
