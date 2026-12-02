// app::DevConsole (the settings parsing itself is deck::runtime's, tested there).
#include "app/DevConsole.h"

#include <catch_amalgamated.hpp>

#include <string>
#include <string_view>

TEST_CASE("dev console dispatches commands")
{
    app::DevConsole c;
    int calls = 0;
    c.add("echo", "say it back", [&](std::string_view a) {
        ++calls;
        return std::string(a) + "\n";
    });
    REQUIRE(c.run("  echo hello world ") == "hello world\n");
    REQUIRE(calls == 1);
    REQUIRE(c.run("").empty());
    REQUIRE(c.run("nope").starts_with("unknown command: nope"));
    const auto help = c.run("help");
    REQUIRE(help.find("echo") != std::string::npos);
    REQUIRE(help.find("say it back") != std::string::npos);
    REQUIRE(c.poll() == 0);
}
