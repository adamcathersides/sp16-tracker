// app/AudioHost: the master opened and running the engine, AUDIO INTERFACE's options (INTERNAL, the other devices, the
// saved one when absent), the choice running as a secondary (the master's callback walks its bridge every period),
// unplug notices, and the external inputs the project's THRU tracks and the sampler use (plan §8.2, §8.5). A fake
// AudioSystem and clock; no hardware.
#include "app/AudioHost.h"
#include "app/EngineHost.h"
#include "app/SettingsValues.h"
#include "app/UiRouter.h"
#include "app/views/Areas.h"
#include "audio/Patches.h"
#include "edit/CommandBus.h"
#include "edit/Commands.h"
#include "gui/screens/sampling/SamplingView.h"
#include "model/InputCodes.h"
#include "model/Project.h"
#include "params/Params.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <vector>

namespace
{
struct FakeSystem;

struct FakeDevice final : hal::AudioDevice
{
    FakeDevice(FakeSystem& s, const hal::AudioRequest& rq);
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
    bool lost() const noexcept override;

    FakeSystem& sys;
    hal::AudioCallback* callback = nullptr; // the master: the test runs its periods
    hal::AudioDeviceInfo info_;
    hal::AudioFormat format_;
};

struct FakeSystem final : hal::AudioSystem
{
    std::vector<hal::AudioDeviceInfo> devices;
    std::uint64_t changes = 0;
    int opens = 0;

    FakeSystem()
    {
        hal::AudioDeviceInfo m;
        m.id = "alsa:default";
        m.name = "System default";
        m.kind = hal::AudioDeviceKind::System;
        m.layouts.push_back({44100.0, 2, 2, {hal::SampleFormat::S16}});
        hal::AudioDeviceInfo f;
        f.id = "null";
        f.kind = hal::AudioDeviceKind::File;
        devices = {m, f};
    }
    std::vector<hal::AudioDeviceInfo> list() override { return devices; }
    base::Result<std::unique_ptr<hal::AudioDevice>> open(const hal::AudioRequest& rq) override
    {
        auto d = std::make_unique<FakeDevice>(*this, rq);
        if (rq.id == "alsa:default")
            master = d.get();
        else
            ++opens; // interfaces only
        return std::unique_ptr<hal::AudioDevice>(std::move(d));
    }
    FakeDevice* master = nullptr;
    std::uint64_t changeCount() noexcept override { return changes; }
    bool present(const std::string& id) const
    {
        return std::any_of(devices.begin(), devices.end(), [&](const auto& d) { return d.id == id; });
    }
    void plug()
    {
        hal::AudioDeviceInfo d;
        d.id = "usb:AudioFuse|1c75:af02";
        d.name = "AudioFuse";
        d.kind = hal::AudioDeviceKind::Usb;
        d.layouts.push_back({44100.0, 4, 4, {hal::SampleFormat::S24_3LE}});
        devices.push_back(d);
        ++changes;
    }
    void unplug()
    {
        devices.pop_back();
        ++changes;
    }
};

FakeDevice::FakeDevice(FakeSystem& s, const hal::AudioRequest& rq) : sys(s)
{
    info_.id = rq.id;
    format_.rate = rq.rate;
    format_.periodFrames = rq.periodFrames;
    format_.periods = rq.periods;
    format_.inputChannels = rq.inputChannels < 0 ? 4 : rq.inputChannels;
    format_.outputChannels = rq.outputChannels < 0 ? 4 : rq.outputChannels;
}
bool FakeDevice::lost() const noexcept
{
    return ! sys.present(info_.id);
}

struct Rig
{
    FakeSystem sys;
    app::EngineHost engine;
    app::SettingsValues settings;
    edit::CommandBus bus;
    std::int64_t nowNs = 1'000'000'000;
    double nowMs = 0;
    std::vector<std::string> notices;
    std::unique_ptr<app::AudioHost> host;
    std::array<std::vector<float>, 2> out {std::vector<float>(256), std::vector<float>(256)};
    std::uint64_t period = 0;

    Rig() { make(); }
    void make()
    {
        host = std::make_unique<app::AudioHost>(sys, settings, [this] { return nowNs; });
        host->setProject(&bus);
        host->setNotice([this](const std::string& t) { notices.push_back(t); });
        hal::AudioRequest rq;
        rq.id = "alsa:default";
        rq.inputChannels = rq.outputChannels = 2;
        REQUIRE(host->open(rq));
        REQUIRE(host->start(engine));
    }
    // One UI frame 200 ms later, and a few master periods of the engine's device callback.
    void step()
    {
        nowMs += 200;
        nowNs += 200'000'000;
        host->frame(nowMs);
        std::array<float*, 2> ptrs {out[0].data(), out[1].data()};
        for (int i = 0; i < 4; ++i)
        {
            hal::AudioIO io;
            io.outputs = ptrs;
            io.frames = 256;
            io.periodIndex = period++;
            io.wakeNs = nowNs;
            sys.master->callback->process(io);
        }
    }
    // Frames until the chosen interface runs (past the device manager's start-up and plug-in settle; at most 6 s).
    void untilRunning()
    {
        for (int i = 0; i < 30; ++i)
        {
            if (const auto st = host->status(); st && st->state == app::AudioHost::DeviceState::Running)
                return;
            step();
        }
    }
};
} // namespace

TEST_CASE("AudioHost: AUDIO INTERFACE choices, running as a secondary, unplug")
{
    Rig r;
    r.step();
    CHECK(r.host->choices().empty()); // the master and the file devices are not interfaces
    CHECK(r.host->chosen().empty());
    CHECK_FALSE(r.host->status());
    CHECK(r.host->masterDevice() != nullptr); // the master runs the engine

    r.sys.plug();
    r.step();
    auto c = r.host->choices();
    REQUIRE(c.size() == 1);
    CHECK(c[0].label == "AudioFuse");
    CHECK(c[0].connected);
    CHECK_FALSE(r.host->select(2));
    CHECK(r.host->select(1));
    CHECK(r.settings.text("audio.interface") == "usb:AudioFuse|1c75:af02");
    r.untilRunning();
    CHECK(r.sys.opens == 1);
    auto st = r.host->status();
    REQUIRE(st);
    CHECK(st->state == app::AudioHost::DeviceState::Running);
    CHECK(st->outputs == 4);
    CHECK(std::find(r.notices.begin(), r.notices.end(), "Running: usb:AudioFuse|1c75:af02") != r.notices.end());
    // USB ROUTING: the default map of a 4-channel interface; extra inputs as ranges.
    CHECK(r.host->routingText() == "MAIN 1/2 \xC2\xB7 OUT 3-4 3/4");
    r.host->setExtraInputs(0b10111);
    r.step();
    CHECK(r.host->routingText() == "MAIN 1/2 \xC2\xB7 OUT 3-4 3/4 \xC2\xB7 IN 1-3, 5");
    r.host->setExtraInputs(0);

    // Unplugged: a notice, the saved choice stays and is offered as NOT CONNECTED.
    r.sys.unplug();
    for (int i = 0; i < 4; ++i)
        r.step();
    CHECK(std::find(r.notices.begin(), r.notices.end(), "Disconnected: usb:AudioFuse|1c75:af02") != r.notices.end());
    c = r.host->choices();
    REQUIRE(c.size() == 1);
    CHECK_FALSE(c[0].connected);
    CHECK(c[0].label == "AudioFuse (NOT CONNECTED)");
    CHECK(r.host->routingText().empty());
    CHECK(r.host->select(0));
    CHECK(r.host->chosen().empty());
    r.step();
    CHECK(r.host->choices().empty());
}

TEST_CASE("AudioHost: the tracks' USB OUT channels on the running interface")
{
    model::Project p;
    CHECK(app::AudioHost::usedDirectOf(p) == 0);
    p.scenes[3].tracks[5].directOut = model::DirectOut::Pair34;
    CHECK(app::AudioHost::usedDirectOf(p) == 0b1100);

    Rig r;
    r.sys.plug();
    r.step();
    REQUIRE(r.host->select(1));
    r.untilRunning();
    REQUIRE(r.host->routingText() == "MAIN 1/2 \xC2\xB7 OUT 3-4 3/4");
    // A track to USB 3-4 through the parameter, as OUTPUT SETTING sets it.
    REQUIRE(r.bus.execute(std::make_unique<edit::SetParam>(
        params::ParamId::TrackDirectOut, core::Scope::ofTrack(core::SceneIndex {0}, core::TrackIndex {1}),
        static_cast<double>(model::DirectOut::Pair34))));
    r.step();
    CHECK(r.host->routingText() == "MAIN 1/2 \xC2\xB7 TRACKS 3, 4");
}

TEST_CASE("AudioHost: the external inputs the project's THRU tracks use")
{
    model::Project p;
    CHECK(app::AudioHost::usedInputsOf(p) == 0);
    p.scenes[0].tracks[3].type = model::TrackType::Thru;
    p.scenes[0].tracks[3].inputSource = model::input::kCodeExtFirst + 3; // USB 3/4
    p.scenes[2].tracks[0].type = model::TrackType::Thru;
    p.scenes[2].tracks[0].inputSource = model::input::kCodeExtFirst + 3 * 4 + 2; // USB 10 (mono)
    p.scenes[1].tracks[0].inputSource = model::input::kCodeExtFirst; // not a THRU track: ignored
    CHECK(app::AudioHost::usedInputsOf(p) == ((1u << 2) | (1u << 3) | (1u << 9)));
}

TEST_CASE("AudioHost: the sampler's SOURCE is routed without a THRU track (SAMPLING, LIVE SAMPLING, INPUT BPM)")
{
    CHECK(audio::externalInputsOf(model::input::kCodeLine) == 0);
    CHECK(audio::externalInputsOf(model::input::kCodeSpecial) == 0); // RESAMPLE
    CHECK(audio::externalInputsOf(model::input::kCodeExtFirst + 3) == 0b1100); // USB 3/4

    Rig r;
    app::AppContext context;
    context.bus = &r.bus;
    context.engine = &r.engine;
    context.audio = r.host.get();
    app::UiRouter router;
    app::registerTrackArea(router, context);
    r.sys.plug();
    r.step();
    REQUIRE(r.host->select(1));
    r.untilRunning();
    REQUIRE(r.host->routingText() == "MAIN 1/2 \xC2\xB7 OUT 3-4 3/4"); // no THRU track: no input
    REQUIRE(router.command({"sampling.set", gui::screens::kSmpSource, model::input::kCodeExtFirst + 3}));
    router.frame(r.nowMs);
    r.step();
    CHECK(r.host->routingText() == "MAIN 1/2 \xC2\xB7 OUT 3-4 3/4 \xC2\xB7 IN 3-4");
    REQUIRE(router.command({"sampling.set", gui::screens::kSmpSource, model::input::kCodeLine}));
    router.frame(r.nowMs);
    r.step();
    CHECK(r.host->routingText() == "MAIN 1/2 \xC2\xB7 OUT 3-4 3/4");
}

TEST_CASE("AudioHost: the app always starts on INTERNAL; the interface is chosen again by hand")
{
    Rig r;
    r.sys.plug();
    r.host.reset();
    r.settings.setText("audio.interface", "usb:AudioFuse|1c75:af02"); // chosen in the last session
    r.make();
    CHECK(r.host->chosen().empty());
    CHECK(r.settings.text("audio.interface").empty());
    for (int i = 0; i < 30; ++i) // 6 s: nothing opens on its own
        r.step();
    CHECK(r.sys.opens == 0);
    REQUIRE(r.host->select(1)); // the user's switch: opens at once
    r.step();
    CHECK(r.sys.opens == 1);
}
