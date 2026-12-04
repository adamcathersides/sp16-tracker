// The units freesp16 runs on (app/units): which one a board is, the inputs it opens, how its codecs map to the engine,
// and which has a section of its own.
#include "app/units/Unit.h"

#include "app/GuiHost.h"
#include "deck/boards/djs1000/Board.h"
#include "deck/boards/sp16/Board.h"
#include "deck/hal/Audio.h"
#include "edit/CommandBus.h"
#include "gui/core/Shell.h"
#include "model/Project.h"
#include "surface/ShellPort.h"

#include <catch_amalgamated.hpp>

namespace
{
constexpr hal::BoardProfile kSp16 {"sp16",
                                   "SP-16",
                                   sp16::bit(sp16::OutputPort::Main) | sp16::bit(sp16::OutputPort::Phones) |
                                       sp16::bit(sp16::OutputPort::FilterSend),
                                   sp16::bit(sp16::InputPort::LineIn) | sp16::bit(sp16::InputPort::FilterReturn),
                                   true};
constexpr hal::BoardProfile kDjs1000 {djs1000::kBoardId, "DJS-1000",
                                      sp16::bit(sp16::OutputPort::Main) | sp16::bit(sp16::OutputPort::Phones),
                                      sp16::bit(sp16::InputPort::LineIn), false};
constexpr hal::BoardProfile kDesktop {"desktop", "Desktop", sp16::bit(sp16::OutputPort::Main), 0, false};

struct Loop final : hal::AnalogLoop
{
    void selectLoop() override {}
    void setLimiter(bool) override {}
    void setHighpassCv(std::uint16_t) override {}
};

struct Device final : hal::AudioDevice
{
    explicit Device(hal::AudioDeviceKind kind, hal::AnalogLoop* loop = nullptr) : loop_(loop) { info_.kind = kind; }
    const hal::AudioDeviceInfo& info() const noexcept override { return info_; }
    const hal::AudioFormat& format() const noexcept override { return format_; }
    std::span<const hal::ChannelInfo> inputs() const noexcept override { return {}; }
    std::span<const hal::ChannelInfo> outputs() const noexcept override { return {}; }
    base::Result<void> start(hal::AudioCallback&) override { return {}; }
    void stop() override {}
    hal::AudioStats stats() const noexcept override { return {}; }
    bool lost() const noexcept override { return false; }
    hal::AnalogLoop* analogLoop() noexcept override { return loop_; }

    hal::AudioDeviceInfo info_;
    hal::AudioFormat format_;
    hal::AnalogLoop* loop_;
};

struct Port final : surface::ShellPort
{
    void forward(const hal::ControlEvent&, double) override {}
    int selectedTrack() const override { return 0; }
    void selectTrack(int) override {}
    int shownBar() const override { return 0; }
    void showBar(int) override {}
    bool showing(surface::Destination) const override { return false; }
    void open(surface::Destination) override {}
    void back() override {}
};
} // namespace

using Map = app::EngineHost::ChannelMap;

TEST_CASE("units: the SP-16 (and a computer) opens LINE IN with the filter's return on its own codec group")
{
    const auto& unit = app::unitOf(kSp16);
    CHECK(unit.name() == "SP-16");
    CHECK(&app::unitOf(kDesktop) == &unit);
    CHECK(unit.boardInputs(kSp16));
    CHECK_FALSE(unit.boardInputs(kDesktop)); // a computer's microphone: only when asked for
    Loop loop;
    Device codecs {hal::AudioDeviceKind::Internal, &loop};
    Device usb {hal::AudioDeviceKind::System};
    CHECK(unit.channelMap(codecs) == Map::UnitCodecs);
    CHECK(unit.channelMap(usb) == Map::Desktop);

    edit::CommandBus bus;
    app::GuiHost gui {bus, nullptr, ""};
    Port port;
    CHECK(unit.section({gui.shell(), port}) == nullptr); // its controls are the shared surface's
}

TEST_CASE("units: the DJS-1000 opens LINE IN and maps MAIN then PHONES; its DJ section")
{
    const auto& unit = app::unitOf(kDjs1000);
    CHECK(unit.name() == "DJS-1000");
    CHECK(&unit != &app::unitOf(kSp16));
    CHECK(unit.boardInputs(kDjs1000));
    Device codecs {hal::AudioDeviceKind::Internal};
    Device usb {hal::AudioDeviceKind::System};
    CHECK(unit.channelMap(codecs) == Map::MainPhones);
    CHECK(unit.channelMap(usb) == Map::Desktop); // a USB interface: the desktop's pairs

    edit::CommandBus bus;
    app::GuiHost gui {bus, nullptr, ""};
    Port port;
    CHECK(unit.section({gui.shell(), port}) != nullptr);
}
