// The offline glyph atlases (resources/atlas, gui/render/GlyphAtlas.h): every shipped scale loads; corrupt,
// truncated, foreign or other-scale files are rejected and leave the atlas unchanged; the tables cover the charset
// (gui/render/Charset.h) with '?' for code points outside it; text metrics are sane.
#include "unit/gui/RenderFixtures.h"

#include "gui/render/Charset.h"
#include "gui/render/GlyphAtlas.h"

#include <catch_amalgamated.hpp>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
std::vector<char> readAll(const std::string& p)
{
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
std::string writeTemp(const std::vector<char>& bytes, const char* name)
{
    const std::string p = std::string(APP_ARTIFACT_DIR) + "/" + name;
    std::ofstream(p, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return p;
}
} // namespace

TEST_CASE("render atlas: every shipped scale loads with the charset and sane metrics", "[render][atlas]")
{
    for (const float scale : gui::GlyphAtlas::kScales)
    {
        INFO("scale " << scale);
        const auto& a = rendertest::atlas(scale);
        CHECK(a.scale() == scale);
        CHECK(a.width() == (scale < 0.8f ? 1024 : 2048));
        CHECK(a.glyphCount() > 3000);
        for (int s = 0; s < static_cast<int>(gui::TextStyleId::Count); ++s)
        {
            const auto st = static_cast<gui::TextStyleId>(s);
            const auto& m = a.metrics(st);
            CHECK(m.sizePx > 8.0f * scale);
            CHECK(m.ascent > 0.0f);
            CHECK(m.xHeight > 0.0f);
            for (char32_t cp = 0x21; cp < 0x7F; ++cp) // printable ASCII: real glyphs with ink, distinct from '?'
            {
                const auto* g = a.find(st, cp);
                CHECK(g->advance > 0.0f);
                if (cp != U'?')
                    CHECK(g != a.find(st, U'?'));
            }
            for (char32_t cp : gui::fonts::kSymbols)
                CHECK(a.find(st, cp) != a.find(st, 0x1F600)); // every symbol present (U+1F600 is not: falls back)
            CHECK(a.find(st, 0x1F600) == a.find(st, U'?'));
        }
        CHECK(a.measure(gui::TextStyleId::Body, "ab") ==
              a.find(gui::TextStyleId::Body, U'a')->advance + a.find(gui::TextStyleId::Body, U'b')->advance);
    }
}

TEST_CASE("render atlas: corrupt, truncated, foreign and other-scale files are rejected", "[render][atlas]")
{
    const std::string good = rendertest::atlasDir() + "/" + gui::GlyphAtlas::fileName(0.625f);
    CHECK(gui::GlyphAtlas::fileName(0.625f) == "atlas-inter-4.1-0.625.bin");
    CHECK(gui::GlyphAtlas::fileName(1.0f) == "atlas-inter-4.1-1.bin");
    const auto bytes = readAll(good);
    REQUIRE(bytes.size() > 1000);
    std::string error;
    gui::GlyphAtlas a;
    CHECK_FALSE(a.load(good, 1.0f, error)); // written for 0.625
    CHECK_FALSE(a.loaded());
    CHECK_FALSE(a.load(rendertest::atlasDir() + "/missing.bin", 0.625f, error));
    auto flipped = bytes;
    flipped[flipped.size() / 2] = static_cast<char>(flipped[flipped.size() / 2] ^ 1);
    CHECK_FALSE(a.load(writeTemp(flipped, "atlas-flipped.bin"), 0.625f, error));
    CHECK(error.find("checksum") != std::string::npos);
    auto cut = bytes;
    cut.resize(cut.size() / 3);
    CHECK_FALSE(a.load(writeTemp(cut, "atlas-cut.bin"), 0.625f, error));
    auto foreign = bytes;
    foreign[0] = 'X';
    CHECK_FALSE(a.load(writeTemp(foreign, "atlas-foreign.bin"), 0.625f, error));
    CHECK_FALSE(a.load(writeTemp({}, "atlas-empty.bin"), 0.625f, error));
    CHECK_FALSE(a.loaded());
    REQUIRE(a.load(good, 0.625f, error));
    CHECK(a.loaded());
    CHECK(a.describe().find("1024x512 inter-4.1") == 0);
}
