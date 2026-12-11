// deck::runtime settings: the command line, the settings file and the boot menu's environment, in that order of
// precedence; and the entry point's argument span.
#include "deck/runtime/Main.h"
#include "deck/runtime/Settings.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace rt = deck::runtime;

TEST_CASE("runtime settings: command line keys, flags and help")
{
    const std::array<const char*, 4> args {"--audio_device=null", "run_seconds=2", "--list_audio", "--x=a=b"};
    auto s = rt::parseCommandLine(args);
    REQUIRE(s.ok());
    CHECK(s.value().at("audio_device") == "null");
    CHECK(s.value().at("run_seconds") == "2");
    CHECK(s.value().at("list_audio") == "1");
    CHECK(s.value().at("x") == "a=b");
    const std::array<const char*, 1> bad {"oops"};
    CHECK_FALSE(rt::parseCommandLine(bad).ok());
    const std::array<const char*, 1> help {"-h"};
    CHECK(rt::parseCommandLine(help).value().contains("help"));
}

TEST_CASE("runtime settings: a settings file merges under what is set, keys in lower case")
{
    deck::hal::PlatformSettings s {{"audio_rate", "48000"}};
    rt::mergeConfigText("# comment\n audio_rate = 44100\nAudio_Period=128 # trailing\n\nnoequals\n=x\r\n", s);
    CHECK(s.at("audio_rate") == "48000");
    CHECK(s.at("audio_period") == "128");
    CHECK(s.size() == 2);
}

TEST_CASE("runtime settings: a missing file is an error only when the user named it")
{
    const auto dir = std::filesystem::path(DECK_ARTIFACT_DIR) / "runtime";
    std::filesystem::create_directories(dir);
    deck::hal::PlatformSettings s;
    CHECK_FALSE(rt::mergeConfigFile((dir / "absent.conf").string(), s).ok());
    CHECK(rt::mergeConfigFile((dir / "absent.conf").string(), s, rt::Missing::Ignore).ok());
    {
        std::ofstream((dir / "app.conf").string()) << "stat=5\n";
    }
    REQUIRE(rt::mergeConfigFile((dir / "app.conf").string(), s, rt::Missing::Ignore).ok());
    CHECK(rt::getNumber(s, "stat", 10) == 5);
    CHECK(rt::getNumber(s, "missing", 10) == 10);
    CHECK(rt::get(s, "missing", "x") == "x");
}

TEST_CASE("runtime settings: the environment prefix follows the boot menu's rule")
{
    CHECK(rt::environmentPrefix("myapp") == "MYAPP_");
    CHECK(rt::environmentPrefix("my-app-v2") == "MY_APP_V2_");
    CHECK(rt::environmentPrefix("My App.2") == "MY_APP_2_");
}

TEST_CASE("runtime settings: the environment merges under the command line and over the settings file")
{
    deck::hal::PlatformSettings s {{"audio_rate", "48000"}};
    const std::vector<std::pair<std::string, std::string>> env {
        {"MYAPP_AUDIO_RATE", "44100"}, {"MYAPP_AUDIO_DEVICE", "null"}, {"MYAPP_", "empty"},
        {"MYAPP_V2_SCALE", "2"},       {"OTHER_KEY", "x"}};
    rt::mergeEnvironment(env, "MYAPP_", s);
    CHECK(s.at("audio_rate") == "48000");
    CHECK(s.at("audio_device") == "null");
    CHECK(s.at("v2_scale") == "2"); // an unknown key, ignored like any other
    CHECK(s.size() == 3);
    rt::mergeConfigText("audio_device=default\nresume=0\n", s);
    CHECK(s.at("audio_device") == "null");
    CHECK(s.at("resume") == "0");

    deck::hal::PlatformSettings v2;
    rt::mergeEnvironment(env, "MYAPP_V2_", v2);
    CHECK(v2 == deck::hal::PlatformSettings {{"scale", "2"}});
}

namespace
{
std::vector<std::string> gArgs;
int recordArgs(std::span<const char* const> args)
{
    gArgs.assign(args.begin(), args.end());
    return 7;
}
} // namespace

TEST_CASE("runtime main: the app sees the command line without the program's name")
{
    char prog[] = "prog", a[] = "--x=1", b[] = "y=2";
    char* argv[] = {prog, a, b, nullptr};
    CHECK(rt::runMain(3, argv, &recordArgs) == 7);
    CHECK(gArgs == std::vector<std::string> {"--x=1", "y=2"});
    char* none[] = {prog, nullptr};
    CHECK(rt::runMain(1, none, &recordArgs) == 7);
    CHECK(gArgs.empty());
}
