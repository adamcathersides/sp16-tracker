// The stock .wav.dat sidecar reader (services/library/WavDat.h): what the firmware writes, other var types and
// children skipped, files that are not one, damaged or too large.
#include "services/library/WavDat.h"

#include <catch_amalgamated.hpp>

#include <cstring>
#include <string_view>
#include <vector>

using namespace services::library;

namespace
{
// A JUCE binary ValueTree by hand (the encoding in WavDat.h).
struct Tree
{
    std::vector<std::byte> b;
    Tree& u8(int v)
    {
        b.push_back(static_cast<std::byte>(v));
        return *this;
    }
    Tree& name(std::string_view s)
    {
        for (const char c : s)
            u8(static_cast<unsigned char>(c));
        return u8(0);
    }
    Tree& count(int n) { return n == 0 ? u8(0) : u8(1).u8(n); } // n < 256
    Tree& intVar(std::int32_t v)
    {
        u8(1).u8(5).u8(1);
        for (int k = 0; k < 4; ++k)
            u8(static_cast<int>((static_cast<std::uint32_t>(v) >> (8 * k)) & 0xff));
        return *this;
    }
    Tree& doubleVar(double d)
    {
        std::uint64_t raw = 0;
        std::memcpy(&raw, &d, sizeof raw);
        u8(1).u8(9).u8(4);
        for (int k = 0; k < 8; ++k)
            u8(static_cast<int>((raw >> (8 * k)) & 0xff));
        return *this;
    }
    Tree& stringVar(std::string_view s)
    {
        u8(1).u8(static_cast<int>(s.size() + 2)).u8(5);
        return name(s);
    }
};
} // namespace

TEST_CASE("wav.dat: the firmware's sidecar round-trips", "[library][wavdat]")
{
    const WavDat w {2.0, 126.5, 4410};
    const auto bytes = encodeWavDat(w);
    const auto got = parseWavDat(bytes);
    REQUIRE(got);
    CHECK(got.value() == w);

    const WavDat big {1.0, 90.0, 5'000'000'000};
    const auto r = parseWavDat(encodeWavDat(big));
    REQUIRE(r);
    CHECK(r.value() == big);
}

TEST_CASE("wav.dat: other types are read or skipped; children and a versioned type are fine", "[library][wavdat]")
{
    Tree t;
    t.name("SampleAdjunctData2").count(4);
    t.name("bar").intVar(2);
    t.name("bpm").doubleVar(120.5);
    t.name("sampleNum").stringVar("x"); // not a number: left at 0
    t.name("extra").u8(1).u8(1).u8(2);  // true
    t.count(1).name("Child").count(1).name("k").intVar(7).count(0);
    const auto w = parseWavDat(t.b);
    REQUIRE(w);
    CHECK(w.value() == WavDat {2.0, 120.5, 0});
}

TEST_CASE("wav.dat: not a sidecar, damaged or too large", "[library][wavdat]")
{
    Tree other;
    other.name("ProjectData").count(0).count(0);
    CHECK_FALSE(parseWavDat(other.b));

    auto good = encodeWavDat({1.0, 100.0, 0});
    for (std::size_t cut = 0; cut < good.size(); ++cut) // every truncation is an error, never a short read
        CHECK_FALSE(parseWavDat(std::span(good).first(cut)));
    good.push_back(std::byte {0}); // trailing bytes
    CHECK_FALSE(parseWavDat(good));

    Tree huge;
    huge.name("SampleAdjunctData").u8(4).u8(0xff).u8(0xff).u8(0xff).u8(0x7f); // a property count far above the data
    CHECK_FALSE(parseWavDat(huge.b));

    CHECK_FALSE(parseWavDat(std::vector<std::byte>(kMaxWavDatBytes + 1)));
}
