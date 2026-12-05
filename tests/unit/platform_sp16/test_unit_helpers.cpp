// The unit's codec map and conversions, the analog loop's DAC law, the MIDI hardware helpers, the USB-B gadget switch
// and the IRQ / kthread placement parsers.
#include "deck/platforms/shared/audio/PcmFormat.h"
#include "deck/platforms/sp16/io/BootStick.h"
#include "deck/platforms/sp16/io/CodecMap.h"
#include "deck/platforms/sp16/io/DeviceId.h"
#include "deck/platforms/sp16/io/IrqPlan.h"
#include "deck/platforms/sp16/io/ScreenMath.h"
#include "deck/platforms/sp16/io/UnitMidi.h"
#include "deck/platforms/sp16/io/UsbGadget.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

using namespace deck::platform::imx6::io;
namespace fs = std::filesystem;

namespace
{
fs::path tempDir(const char* name)
{
    auto d = fs::path(DECK_ARTIFACT_DIR) / "platform_sp16" / name;
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}
} // namespace

TEST_CASE("sp16 codec: the TDM map puts each logical pair on its even slots, the rest is zero")
{
    constexpr int frames = 3;
    std::vector<std::vector<float>> ch(8, std::vector<float>(frames));
    std::vector<const float*> ptr;
    for (int c = 0; c < 8; ++c)
    {
        for (int i = 0; i < frames; ++i)
            ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = 0.01f * static_cast<float>(c + 1) * (i + 1);
        ptr.push_back(ch[static_cast<std::size_t>(c)].data());
    }
    std::vector<std::int16_t> out(frames * 16);
    packTdm(ptr, frames, deck::platform::imx6::boards::kTdmMap, 1.0f, out.data());
    auto at = [&](int frame, int slot) { return out[static_cast<std::size_t>(frame * 16 + slot)]; };
    CHECK(at(0, 12) == deck::platform::shared::toS16(0.01f)); // MAIN L
    CHECK(at(0, 14) == deck::platform::shared::toS16(0.02f)); // MAIN R
    CHECK(at(1, 8) == deck::platform::shared::toS16(0.06f));  // OUT 3, frame 1
    CHECK(at(2, 2) == deck::platform::shared::toS16(0.24f));  // OUT 8, frame 2
    for (int slot : {1, 3, 5, 7, 9, 11, 13, 15})
        CHECK(at(1, slot) == 0);
    // −6 dB and silent pairs.
    ptr[2] = ptr[3] = nullptr;
    packTdm(ptr, frames, deck::platform::imx6::boards::kTdmMap, 0.5f, out.data());
    CHECK(at(0, 12) == deck::platform::shared::toS16(0.005f));
    CHECK(at(0, 8) == 0);
}

TEST_CASE("sp16 codec: the vector TDM packing is bit for bit toS16; dither leaves silence alone")
{
    constexpr int frames = 131; // not a multiple of 4: the scalar tail too
    std::vector<float> ch[8];
    for (int c = 0; c < 8; ++c)
    {
        ch[c].resize(frames);
        for (int i = 0; i < frames; ++i) // full scale and beyond, halves, signed zeros
            ch[c][static_cast<std::size_t>(i)] =
                c == 7 ? (i % 2 ? -0.0f : 0.0f) : std::sin(0.37f * static_cast<float>(i * (c + 1))) * 1.3f +
                                                      (i % 17 == 0 ? 0.5f / 32767.0f : 0.0f);
    }
    std::array<const float*, 8> ptr {};
    for (int c = 0; c < 8; ++c)
        ptr[static_cast<std::size_t>(c)] = ch[c].data();
    std::vector<std::int16_t> out(static_cast<std::size_t>(frames * 16));
    const auto& map = deck::platform::imx6::boards::kTdmMap;
    for (const float gain : {1.0f, 0.5f})
    {
        packTdm(ptr, frames, map, gain, out.data());
        for (int p = 0; p < 4; ++p)
            for (int side = 0; side < 2; ++side)
            {
                const int c = 2 * p + side, slot = side == 0 ? map[static_cast<std::size_t>(p)].left
                                                             : map[static_cast<std::size_t>(p)].right;
                for (int i = 0; i < frames; ++i)
                    REQUIRE(out[static_cast<std::size_t>(i * 16 + slot)] ==
                            deck::platform::shared::toS16(ch[c][static_cast<std::size_t>(i)] * gain));
            }
    }
    // Dither: within one LSB of the plain value, never on an exact 0 (the silent channel stays all zero).
    TpdfDither dither;
    std::vector<std::int16_t> plain(out.size());
    packTdm(ptr, frames, map, 0.5f, plain.data());
    packTdm(ptr, frames, map, 0.5f, out.data(), &dither);
    int changed = 0;
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        REQUIRE(std::abs(out[i] - plain[i]) <= 1);
        changed += out[i] != plain[i];
    }
    CHECK(changed > 0);
    for (int i = 0; i < frames; ++i)
        CHECK(out[static_cast<std::size_t>(i * 16 + map[3].right)] == 0); // channel 7: zeros
    for (int i = 0; i < 10000; ++i)
    {
        const float d = dither.next();
        REQUIRE(d > -1.0f);
        REQUIRE(d < 1.0f);
    }
}

TEST_CASE("sp16 codec: audio_map corrects the slots; bad text leaves the map alone")
{
    auto map = deck::platform::imx6::boards::kTdmMap;
    REQUIRE(parseTdmMap("out34:9/11,out56:5/7", map));
    CHECK(map[1].left == 9);
    CHECK(map[1].right == 11);
    CHECK(map[2].left == 5);
    CHECK(map[0].left == 12); // untouched
    for (const char* bad : {"main", "main:1", "main:1/x", "phones:1/2", "main:16/2", "main:-1/2"})
    {
        INFO(bad);
        auto m = deck::platform::imx6::boards::kTdmMap;
        CHECK_FALSE(parseTdmMap(bad, m));
        CHECK(m[0].left == 12);
    }
    CHECK(parseTdmMap("", map));
}

TEST_CASE("sp16 codec: PHONES / LINE IN are S24_LE low-aligned round trips")
{
    const float l[] = {0.5f, -0.25f, 1.5f}, r[] = {-1.0f, 0.0f, 0.125f};
    std::int32_t inter[6];
    packS24(l, r, 3, 1.0f, inter);
    CHECK(inter[0] == deck::platform::shared::toS24(0.5f));
    CHECK(inter[4] == 8388607); // clipped
    CHECK((static_cast<std::uint32_t>(inter[1]) & 0xff000000u) == 0xff000000u); // sign-extended negative
    float lo[3], ro[3];
    unpackS24(inter, 3, lo, ro);
    CHECK(std::abs(lo[1] + 0.25f) < 1e-6f);
    CHECK(std::abs(ro[2] - 0.125f) < 1e-6f);
    inter[2] = static_cast<std::int32_t>(0x7f000000 | (inter[2] & 0xffffff)); // garbage in the padding byte
    unpackS24(inter, 3, lo, ro);
    CHECK(std::abs(lo[1] + 0.25f) < 1e-6f);
    packS24(l, r, 3, 0.5f, inter); // the FILTER SEND's pad, then the return's makeup: the loop stays at unity
    unpackS24(inter, 3, lo, ro, 2.0f);
    CHECK(std::abs(lo[0] - 0.5f) < 1e-6f);
    CHECK(std::abs(ro[0] + 1.0f) < 1e-6f);
}

TEST_CASE("sp16 analog loop: the HP CUTOFF DAC law stays in the calibrated span")
{
    CHECK(hpCutoffDacCode(0) == 4);
    CHECK(hpCutoffDacCode(1023) == 3276);
    CHECK(hpCutoffDacCode(-5) == 4);
    CHECK(hpCutoffDacCode(5000) == 3276);
    CHECK(hpCutoffDacCode(512) == 414); // 4 + 3272·(512/1023)³
    unsigned last = 0;
    for (int v = 0; v <= 1023; ++v)
    {
        CHECK(hpCutoffDacCode(v) >= last);
        last = hpCutoffDacCode(v);
    }
    CHECK(dacWriteOk(0));
    CHECK(dacWriteOk(2));
    CHECK_FALSE(dacWriteOk(-1));
}

TEST_CASE("sp16 analog loop: the HP CUTOFF code glides over about 50 ms")
{
    CvSlew slew;
    CHECK(slew.step(1000, 0.0) == 1000); // the first value: at once
    CHECK(slew.settled(1000));
    const unsigned first = slew.step(3000, 16.7); // one 60 Hz frame later: part of the way
    CHECK(first > 1000);
    CHECK(first < 1700);
    unsigned v = first;
    for (int frame = 0; frame < 30; ++frame) // 0.5 s: there
        v = slew.step(3000, 16.7);
    CHECK(v == 3000);
    CHECK(slew.settled(3000));
    CHECK(slew.step(100, 1e9) == 100); // a long pause: at most 10 time constants, which is all the way
}

TEST_CASE("sp16 midi: the unit's cards, slots and the DIN realtime queue")
{
    CHECK(classifyMidiCard("snddinmidi", "") == UnitPort::Din);
    CHECK(classifyMidiCard("x", "snd-din-midi") == UnitPort::Din);
    CHECK(classifyMidiCard("gmidi", "") == UnitPort::Usb);
    CHECK(classifyMidiCard("USB", "UM-ONE") == UnitPort::None);
    CHECK(unitFixedSlot(UnitPort::Din) == 0);
    CHECK(unitFixedSlot(UnitPort::Usb) == 1);
    CHECK(unitFixedSlot(UnitPort::None) == -1);
    const std::pair<int, int> codes[] = {{0xF8, 0}, {0xFA, 1}, {0xFB, 2}, {0xFC, 3}, {0xFE, 4}, {0xFF, 5}, {0x90, -1}, {0xF9, -1}};
    for (auto [status, code] : codes)
        CHECK(dinRealtimeCode(static_cast<std::uint8_t>(status)) == code);

    static int calls;
    static int failWith;
    static int failTimes;
    auto submit = +[](int, std::uint32_t*) noexcept {
        ++calls;
        if (failTimes-- > 0)
        {
            errno = failWith;
            return -1;
        }
        return 0;
    };
    calls = 0, failTimes = 0;
    CHECK(queueDinRealtime(3, 0, submit) == QueueResult::Queued);
    calls = 0, failWith = EINTR, failTimes = 2;
    CHECK(queueDinRealtime(3, 0, submit) == QueueResult::Queued);
    CHECK(calls == 3);
    failWith = EAGAIN, failTimes = 1;
    CHECK(queueDinRealtime(3, 0, submit) == QueueResult::RawThisTime);
    failWith = ESRCH, failTimes = 1;
    CHECK(queueDinRealtime(3, 0, submit) == QueueResult::Disable);
    failWith = EINTR, failTimes = 100;
    CHECK(queueDinRealtime(3, 0, submit) == QueueResult::RawThisTime);

    const auto dir = tempDir("thru");
    const auto file = (dir / "midi_through").string();
    std::ofstream(file) << "0";
    REQUIRE(setDinHardwareThru(true, file.c_str()));
    std::string text;
    std::ifstream(file) >> text;
    CHECK(text == "1");
    CHECK_FALSE(setDinHardwareThru(true, (dir / "missing" / "x").string().c_str()));
}

TEST_CASE("sp16 usb-b: the gadget probe, the host check and the switch commands")
{
    const auto root = tempDir("gadget");
    const auto modules = (root / "module").string();
    fs::create_directories(modules);
    CHECK(probeUsbGadget(modules) == deck::hal::UsbDeviceMode::Unavailable);
    fs::create_directories(root / "module" / "g_mass_storage2");
    CHECK(probeUsbGadget(modules) == deck::hal::UsbDeviceMode::MassStorage);
    fs::create_directories(root / "module" / "g_midi2");
    CHECK(probeUsbGadget(modules) == deck::hal::UsbDeviceMode::Midi);

    const auto udc = root / "udc";
    fs::create_directories(udc / "s1r72v27_udc");
    std::ofstream(udc / "s1r72v27_udc" / "state") << "not attached\n";
    CHECK_FALSE(usbHostConfigured(udc.string()));
    std::ofstream(udc / "s1r72v27_udc" / "state") << "configured\n";
    CHECK(usbHostConfigured(udc.string()));
    CHECK_FALSE(usbHostConfigured((root / "none").string()));

    using M = deck::hal::UsbDeviceMode;
    CHECK(usbGadgetCommand(M::Midi, M::Midi, true).empty());
    CHECK(usbGadgetCommand(M::Midi, M::MassStorage, true) ==
          std::vector<std::string> {kUsbGadgetScript, "midi", "probe"});
    CHECK(usbGadgetCommand(M::MassStorage, M::Midi, true) ==
          std::vector<std::string> {kUsbGadgetScript, "mass_storage", "probe"});
    CHECK(usbGadgetCommand(M::Midi, M::Unavailable, false) == std::vector<std::string> {"modprobe", "g_midi2"});
    CHECK(usbGadgetCommand(M::MassStorage, M::Midi, false).empty());
    CHECK(usbGadgetCommand(M::Unavailable, M::Midi, true).empty());
}

TEST_CASE("sp16 usb-b: commands run in their directory, time out as a group, can be abandoned")
{
    const auto dir = tempDir("run");
    CHECK(runCommand({"sh", "-c", "pwd > out.txt; exit 3"}, dir.c_str(), 5000) == 3);
    std::string text;
    std::ifstream(dir / "out.txt") >> text;
    CHECK(fs::equivalent(text, dir));
    CHECK(runCommand({"sleep", "5"}, "/", 100) == -1); // killed at the timeout
    std::atomic<bool> abandon {true};
    CHECK(runCommand({"sleep", "1"}, "/", 5000, &abandon) == kAbandoned);
    CHECK(runCommand({}, "/", 100) == -1);
}

TEST_CASE("sp16 tuning: interrupts are placed by name and number, driver kthreads are found by stat")
{
    const char* text = "           CPU0       CPU1       CPU2       CPU3       \n"
                       " 34:        100          0          0          0       GIC  sdma\n"
                       " 59:       2000          0          0          0       GIC  IMX-uart\n"
                       " 58:          5          0          0          0       GIC  IMX-uart\n"
                       " 63:        700          0          0          0       GIC  spi_imx\n"
                       " 72:        800          0          0          0       GIC  ehci_hcd:usb1\n"
                       " 71:        900          0          0          0       GIC  galcore interrupt service\n"
                       "IPI:          0          0          0          0  Timer broadcast interrupts\n"
                       "LOC:     123456     234567     345678     456789  Local timer interrupts\n"
                       "Err:          0\n";
    const auto lines = parseInterrupts(text);
    REQUIRE(lines.size() == 6);
    CHECK(lines[0].irq == 34);
    CHECK(lines[0].name == "sdma");
    CHECK(irqCore(lines[0]) == 1);
    CHECK(irqCore(lines[1]) == 2); // UART2 by number
    CHECK(irqCore(lines[2]) == 0); // another UART
    CHECK(irqCore(lines[3]) == 2);
    CHECK(irqCore(lines[4]) == 2);
    CHECK(lines[5].name == "service");
    CHECK(irqCore(lines[5]) == 0);
    // Names match in any case; per-core interrupts never move, whatever their name.
    CHECK(irqCore({72, "EHCI_hcd:usb2"}) == 2);
    CHECK(irqCore({29, "sdma"}) == 0);

    // /proc/<pid>/stat: 52 fields on 3.0; rt_priority is field 40, policy 41.
    std::string stat = "812 (subucom_spi0.1) S 2 0 0 0 -1 2216722496";
    for (int f = 10; f <= 39; ++f)
        stat += " 0";
    stat += " 98 1 0 0 0";
    const auto s = parseStat(stat);
    REQUIRE(s.ok);
    CHECK(s.comm == "subucom_spi0.1");
    CHECK(s.rtPriority == 98);
    CHECK(s.policy == 1);
    CHECK(isInputDriverThread(s));
    auto other = s;
    other.comm = "kworker/0:1";
    CHECK_FALSE(isInputDriverThread(other));
    other = s;
    other.policy = 0;
    CHECK_FALSE(isInputDriverThread(other));
    CHECK_FALSE(parseStat("garbage").ok);
    CHECK(parseStat("1 (a b) S 0").comm == "a b");
}

TEST_CASE("sp16 storage: the boot menu's stick is found by its mount point")
{
    CHECK(holdsBootStick("/media/usb1", "/media/usb1"));
    CHECK(holdsBootStick("/media/usb1", "/media/usb1/menu"));
    CHECK_FALSE(holdsBootStick("/media/usb1", "/media/usb10"));
    CHECK_FALSE(holdsBootStick("/media/usb2", "/media/usb1"));
    CHECK_FALSE(holdsBootStick("/media/usb1", ""));
}

TEST_CASE("sp16 devices: ioctls go only to the expected character device")
{
    struct stat st {};
    st.st_mode = S_IFCHR | 0600;
    st.st_rdev = makedev(155, 0);
    CHECK(isCharDevice(st, kDinMidiNumber));
    CHECK_FALSE(isCharDevice(st, kBacklightNumber));
    st.st_rdev = makedev(156, 0);
    CHECK(isCharDevice(st, kBacklightNumber));
    st.st_mode = S_IFREG | 0600;
    CHECK_FALSE(isCharDevice(st, kBacklightNumber));
    CHECK_FALSE(isCharDevice(-1, kDinMidiNumber));
    CHECK(isUnsafeBacklightPath("/sys/class/backlight/backlight"));
    CHECK(isUnsafeBacklightPath("/sys/class/backlight/backlight.0"));
    CHECK_FALSE(isUnsafeBacklightPath("/sys/class/backlight/pwm-backlight.1"));
    CHECK_FALSE(isUnsafeBacklightPath("/dev/backlight"));
}
