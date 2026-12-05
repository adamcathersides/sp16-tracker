// audio/Patches: the master's channels by name (the SP-16's and the DJS-1000's codecs), a computer's card in the
// desktop's order, the desktop's analog filter pairs, a USB interface's mirror of the outputs and its external inputs.
#include "audio/Patches.h"

#include <catch_amalgamated.hpp>

#include <string>
#include <vector>

namespace
{
std::vector<hal::ChannelInfo> named(std::vector<std::string> names)
{
    std::vector<hal::ChannelInfo> out;
    for (auto& n : names)
        out.push_back({std::move(n)});
    return out;
}
std::vector<hal::ChannelInfo> unnamed(int n) { return std::vector<hal::ChannelInfo>(static_cast<std::size_t>(n)); }
int out(const audio::Patch& p, int deviceChannel) { return p.outputs[static_cast<std::size_t>(deviceChannel)].logicalOutput; }
// The logical input a device input feeds (−1 = none; the first route).
int in(const audio::Patch& p, int deviceChannel)
{
    for (int k = 0; k < p.inputCount; ++k)
        if (p.inputs[static_cast<std::size_t>(k)].deviceChannel == deviceChannel)
            return p.inputs[static_cast<std::size_t>(k)].logicalInput;
    return -1;
}
constexpr int kPhonesL = 2 * static_cast<int>(engine::OutPort::Phones);
constexpr int kSendL = 2 * static_cast<int>(engine::OutPort::FilterSend);
} // namespace

TEST_CASE("audio.patches: the SP-16's codec group by its channels' names", "[audio]")
{
    const auto o = named({"MAIN L", "MAIN R", "OUT 3", "OUT 4", "OUT 5", "OUT 6", "OUT 7", "OUT 8", "PHONES L",
                          "PHONES R", "FILTER SEND L", "FILTER SEND R"});
    const auto i = named({"LINE IN L", "LINE IN R", "FILTER RETURN L", "FILTER RETURN R"});
    const auto p = audio::masterPatch(i, o);
    for (int c = 0; c < 12; ++c)
        CHECK(out(p, c) == c);
    CHECK(in(p, 0) == model::input::kInLineL);
    CHECK(in(p, 3) == model::input::kInReturnR);
    CHECK(audio::outputName(kSendL) == "FILTER SEND L");
    // Its own loop: the desktop's pairs never move it.
    const auto q = audio::masterPatch(i, o, {2, 1});
    CHECK(out(q, 2) == 2);
}

TEST_CASE("audio.patches: the DJS-1000's codecs, MAIN then PHONES", "[audio]")
{
    const auto p = audio::masterPatch(named({"LINE IN L", "LINE IN R"}),
                                      named({"MAIN L", "MAIN R", "PHONES L", "PHONES R"}));
    CHECK(out(p, 0) == 0);
    CHECK(out(p, 1) == 1);
    CHECK(out(p, 2) == kPhonesL);
    CHECK(out(p, 3) == kPhonesL + 1);
    CHECK(in(p, 1) == model::input::kInLineR);
}

TEST_CASE("audio.patches: a computer's card in the desktop order; its analog filter pairs", "[audio]")
{
    const auto p = audio::masterPatch(unnamed(4), unnamed(12));
    for (int c = 0; c < 8; ++c)
        CHECK(out(p, c) == c); // MAIN, OUT 3-4, 5-6, 7-8
    CHECK(out(p, 8) == -1);    // the rest silent
    CHECK(in(p, 0) == model::input::kInLineL);
    CHECK(in(p, 1) == model::input::kInLineR);
    CHECK(in(p, 2) == -1); // a microphone's other channels: nothing

    const auto loop = audio::masterPatch(unnamed(4), unnamed(8), {4, 2}); // AFS SEND 7/8, AFS RETURN 3/4
    CHECK(out(loop, 6) == kSendL); // instead of OUT 7-8
    CHECK(out(loop, 7) == kSendL + 1);
    CHECK(in(loop, 2) == model::input::kInReturnL);
    CHECK(in(loop, 3) == model::input::kInReturnR);
    const auto none = audio::masterPatch(unnamed(4), unnamed(8), {5, 2}); // a pair the device lacks: no loop
    CHECK(out(none, 6) == 6);
    CHECK(in(none, 2) == -1);
    const auto half = audio::masterPatch(unnamed(4), unnamed(8), {4, 0}); // both or neither
    CHECK(out(half, 6) == 6);
}

TEST_CASE("audio.patches: an interface mirrors MAIN … OUT 7-8 on whole pairs and feeds the used external inputs",
          "[audio]")
{
    hal::AudioFormat f;
    f.outputChannels = 4;
    f.inputChannels = 18;
    const auto p = audio::interfacePatch(f, 0b1100); // external inputs 3 and 4
    CHECK(out(p, 0) == 0);
    CHECK(out(p, 3) == 3);
    CHECK(out(p, 4) == -1);
    REQUIRE(p.inputCount == 2);
    CHECK(in(p, 2) == model::input::kInExtFirst + 2);
    CHECK(in(p, 3) == model::input::kInExtFirst + 3);
    f.outputChannels = 3; // an odd channel: only whole pairs
    CHECK(out(audio::interfacePatch(f, 0), 2) == -1);
    CHECK(audio::externalInputsOf(model::input::kCodeExtFirst + 3) == 0b1100); // EXT 3/4
    CHECK(audio::externalInputsOf(model::input::kCodeSpecial) == 0);
}

TEST_CASE("audio.patches: a channel a track's USB OUT uses plays its direct output instead of the mirror", "[audio]")
{
    hal::AudioFormat f;
    f.outputChannels = 8;
    const auto p = audio::interfacePatch(f, 0, audio::directOutputsOf(2) | audio::directOutputsOf(5)); // 3-4, 1
    CHECK(out(p, 0) == engine::kDirectFirst);     // USB 1: direct 1, not MAIN L
    CHECK(out(p, 1) == 1);                        // USB 2: still MAIN R
    CHECK(out(p, 2) == engine::kDirectFirst + 2); // USB 3/4: direct 3/4
    CHECK(out(p, 3) == engine::kDirectFirst + 3);
    CHECK(out(p, 4) == 4); // OUT 5-6 stays
    CHECK(audio::directOutputsOf(0) == 0);
    CHECK(audio::directOutputsOf(4) == 0b1100'0000); // pair 7-8
    CHECK(audio::directOutputsOf(12) == 0b1000'0000); // channel 8
    CHECK(audio::outputName(engine::kDirectFirst + 7) == "DIRECT 8");
    f.outputChannels = 2; // channels the device lacks: nothing
    CHECK(out(audio::interfacePatch(f, 0, 0b1000'0000), 1) == 1);
}
