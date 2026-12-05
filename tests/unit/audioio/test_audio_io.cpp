// AudioIo: the master's patch between its device channels and the client's logical channels — unpatched channels
// absent (null) for the client and silent on the device, a logical output on several device channels (or with a gain)
// copied, a patch changed while running, a master off the client's rate behind the converter.
#include "deck/audioio/AudioIo.h"

#include <catch_amalgamated.hpp>

#include <memory>
#include <vector>

using namespace deck::audioio;
namespace hal = deck::hal;
namespace base = deck::base;

namespace
{
// A master the test drives: process() runs one period of the started callback over its own buffers.
class FakeMaster final : public hal::AudioDevice
{
public:
    FakeMaster(int in, int out, double rate)
    {
        info_.id = "default";
        info_.kind = hal::AudioDeviceKind::Internal;
        format_.rate = rate;
        format_.periodFrames = 64;
        format_.inputChannels = in;
        format_.outputChannels = out;
        inBufs.assign(static_cast<std::size_t>(in), std::vector<float>(64, 0.0f));
        outBufs.assign(static_cast<std::size_t>(out), std::vector<float>(64, 7.0f)); // stale: must be overwritten
    }
    const hal::AudioDeviceInfo& info() const noexcept override { return info_; }
    const hal::AudioFormat& format() const noexcept override { return format_; }
    std::span<const hal::ChannelInfo> inputs() const noexcept override { return {}; }
    std::span<const hal::ChannelInfo> outputs() const noexcept override { return {}; }
    base::Result<void> start(hal::AudioCallback& cb) override
    {
        cb.prepare(format_);
        callback = &cb;
        return {};
    }
    void stop() override { callback = nullptr; }
    hal::AudioStats stats() const noexcept override { return {}; }
    bool lost() const noexcept override { return false; }

    void period()
    {
        std::vector<const float*> in;
        std::vector<float*> out;
        for (auto& b : inBufs)
            in.push_back(b.data());
        for (auto& b : outBufs)
            out.push_back(b.data());
        hal::AudioIO io;
        io.inputs = in;
        io.outputs = out;
        io.frames = 64;
        io.periodIndex = periods++;
        callback->process(io);
    }

    hal::AudioCallback* callback = nullptr;
    std::vector<std::vector<float>> inBufs, outBufs;
    std::uint64_t periods = 0;

private:
    hal::AudioDeviceInfo info_;
    hal::AudioFormat format_;
};

class FakeSystem final : public hal::AudioSystem
{
public:
    std::vector<hal::AudioDeviceInfo> list() override { return {}; }
    base::Result<std::unique_ptr<hal::AudioDevice>> open(const hal::AudioRequest&) override
    {
        auto d = std::make_unique<FakeMaster>(inputs, outputs, rate);
        last = d.get();
        return std::unique_ptr<hal::AudioDevice>(std::move(d));
    }
    int inputs = 2, outputs = 4;
    double rate = 44100.0;
    FakeMaster* last = nullptr;
};

// A client that records what it is given and writes 0.1·(l + 1) on every logical output it gets.
class Recorder final : public Client
{
public:
    void prepare(double r, int maxFrames) override
    {
        rate = r;
        max = maxFrames;
    }
    void process(const Block& b) noexcept override
    {
        inPresent.assign(static_cast<std::size_t>(b.numIn), false);
        outPresent.assign(static_cast<std::size_t>(b.numOut), false);
        firstIn.assign(static_cast<std::size_t>(b.numIn), 0.0f);
        for (int c = 0; c < b.numIn; ++c)
            if (b.in[c] != nullptr)
            {
                inPresent[static_cast<std::size_t>(c)] = true;
                firstIn[static_cast<std::size_t>(c)] = b.in[c][0];
            }
        for (int l = 0; l < b.numOut; ++l)
            if (float* o = b.out[l])
            {
                outPresent[static_cast<std::size_t>(l)] = true;
                for (int i = 0; i < b.frames; ++i)
                    o[i] = 0.1f * static_cast<float>(l + 1);
            }
        ++calls;
    }
    double rate = 0.0;
    int max = 0, calls = 0;
    std::vector<bool> inPresent, outPresent;
    std::vector<float> firstIn;
};
} // namespace

TEST_CASE("audioio: the master patch maps device channels to logical ones; the rest is absent and silent",
          "[audioio]")
{
    FakeSystem sys;
    AudioIo::Options o;
    o.inputs = 3;
    o.outputs = 5;
    AudioIo io(sys, o);
    REQUIRE(io.openMaster({}));
    Patch p;
    p.addInput(1, 2);  // device input 2 → logical input 2
    p.setOutput(0, 0); // logical 0 on device 1 (in place)
    p.setOutput(1, 3); // logical 3 on device 2 (in place)
    p.setOutput(2, 3, 0.5f); // and on device 3 at half (a copy)
    io.setMasterPatch(p);
    Recorder c;
    REQUIRE(io.start(c));
    CHECK(c.rate == 44100.0);
    auto& dev = *sys.last;
    dev.inBufs[1][0] = 0.75f;
    dev.period();
    REQUIRE(c.calls == 1);
    CHECK(c.inPresent == std::vector<bool> {false, false, true});
    CHECK(c.firstIn[2] == 0.75f);
    CHECK(c.outPresent == std::vector<bool> {true, false, false, true, false});
    CHECK(dev.outBufs[0][10] == 0.1f);
    CHECK(dev.outBufs[1][10] == Catch::Approx(0.4f));
    CHECK(dev.outBufs[2][10] == Catch::Approx(0.2f));
    CHECK(dev.outBufs[3][10] == 0.0f); // no logical output: silent

    // A new patch, taken at the next period.
    Patch q;
    q.setOutput(3, 4);
    io.setMasterPatch(q);
    dev.period();
    CHECK(c.outPresent == std::vector<bool> {false, false, false, false, true});
    CHECK(dev.outBufs[0][10] == 0.0f);
    CHECK(dev.outBufs[3][10] == Catch::Approx(0.5f));
    io.stop();
}

TEST_CASE("audioio: a master off the client's rate runs the client at its own rate", "[audioio]")
{
    FakeSystem sys;
    sys.rate = 48000.0;
    AudioIo::Options o;
    o.outputs = 2;
    AudioIo io(sys, o);
    REQUIRE(io.openMaster({}));
    CHECK(io.converting());
    CHECK(io.clientPeriod() == 59); // 64 device frames at 48 kHz ≈ 58.8 client frames
    Recorder c;
    REQUIRE(io.start(c));
    CHECK(c.rate == 44100.0);
    CHECK(io.devices().status().empty()); // no secondaries
}
