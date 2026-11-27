#include "app/Settings.h"

#include <catch_amalgamated.hpp>

#include <array>

TEST_CASE("command line keys")
{
    const std::array<const char*, 4> args {"--audio_device=null", "run_seconds=2", "--list_audio", "--x=a=b"};
    auto s = app::parseCommandLine(args);
    REQUIRE(s.ok());
    REQUIRE(s.value().at("audio_device") == "null");
    REQUIRE(s.value().at("run_seconds") == "2");
    REQUIRE(s.value().at("list_audio") == "1");
    REQUIRE(s.value().at("x") == "a=b");
    const std::array<const char*, 1> bad {"oops"};
    REQUIRE_FALSE(app::parseCommandLine(bad).ok());
    const std::array<const char*, 1> help {"-h"};
    REQUIRE(app::parseCommandLine(help).value().contains("help"));
}

TEST_CASE("config text merges under the command line")
{
    hal::PlatformSettings s {{"audio_rate", "48000"}};
    app::mergeConfigText("# comment\n audio_rate = 44100\naudio_period=128 # trailing\n\nnoequals\n=x\r\n", s);
    REQUIRE(s.at("audio_rate") == "48000");
    REQUIRE(s.at("audio_period") == "128");
    REQUIRE(s.size() == 2);
}
