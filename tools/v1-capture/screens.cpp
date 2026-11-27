// One-off capture against the v1 build (feat/external-audio-interface e971b41): every registered v1 screen (and
// popup), opened in v1's own shell with the snapshot tests' demo data, written as a DrawList text file. v2's GUI
// snapshot tests (tests/snapshot) render these and their own frame with the same soft renderer and compare pixels.
//
// File format (one command per line, canvas lpx, floats as %.9g so they read back exactly):
//   F x y w h radius argb            fill
//   S x y w h radius width argb      stroke
//   T x y align style argb hexutf8   text (align 0 Left, 1 Centre, 2 Right; style = TextStyleId; text as hex bytes)
// First line: "# v1 <screen id> <state>".
#include "core/params/ParamRegistry.h"
#include "tests/fakes/OffscreenRenderer.h"
#include "tests/snapshot/frame/Fixture.h"
#include "ui/descriptors/PopupSpec.h"
#include "ui/descriptors/ScreenSpec.h"
#include "ui/shell/Shell.h"

#include <juce_events/juce_events.h>

#include <cstdio>
#include <memory>
#include <string>

namespace snapshot
{
// The shell measures text with the 1280 × 768 atlas, as the snapshot tests do (SnapshotTest.cpp measure()).
const ui::TextMeasure& measure()
{
    static fakes::OffscreenRenderer r;
    static const ui::TextMeasure m = [] {
        std::string error;
        if (! r.open(1280, 768, error))
            std::fprintf(stderr, "offscreen: %s\n", error.c_str());
        return r.measure();
    }();
    return m;
}
} // namespace snapshot

namespace
{
// The m1 snapshot fixture's shell: the built-in registries (every screen, widget and parameter), the demo tracks.
struct Fixture
{
    std::unique_ptr<ui::Shell> shell;
    double now = 10000;
    ui::DrawList dl;
    Fixture()
    {
        ui::ShellConfig cfg{core::builtinParams(), snapshot::measure()};
        shell = std::make_unique<ui::Shell>(std::move(cfg));
        snapshot::homeTracks(shell->state());
        settle();
    }
    ui::DrawList& settle(int frames = 2)
    {
        for (int i = 0; i < frames; ++i)
        {
            now += 1000;
            dl.clear();
            shell->frame(dl, now);
        }
        return dl;
    }
};

std::string fileName(std::string_view id, std::string_view state)
{
    std::string s(id);
    for (auto& c : s)
        if (c == '.' || c == '/' || c == ' ')
            c = '_';
    return s + (state.empty() ? "" : "-" + std::string(state)) + ".dl";
}

bool dump(const ui::DrawList& dl, const std::string& path, std::string_view id, std::string_view state)
{
    std::FILE* f = std::fopen(path.c_str(), "w");
    if (f == nullptr)
        return false;
    std::fprintf(f, "# v1 %.*s %.*s\n", static_cast<int>(id.size()), id.data(), static_cast<int>(state.size()),
                 state.data());
    for (const auto& c : dl.commands())
    {
        const auto& r = c.rect;
        switch (c.op)
        {
        case ui::DrawCmd::Op::Fill:
            std::fprintf(f, "F %.9g %.9g %.9g %.9g %.9g %08x\n", static_cast<double>(r.x), static_cast<double>(r.y),
                         static_cast<double>(r.w), static_cast<double>(r.h), static_cast<double>(c.radius), c.argb);
            break;
        case ui::DrawCmd::Op::Stroke:
            std::fprintf(f, "S %.9g %.9g %.9g %.9g %.9g %.9g %08x\n", static_cast<double>(r.x),
                         static_cast<double>(r.y), static_cast<double>(r.w), static_cast<double>(r.h),
                         static_cast<double>(c.radius), static_cast<double>(c.strokeWidth), c.argb);
            break;
        case ui::DrawCmd::Op::Text:
        {
            std::fprintf(f, "T %.9g %.9g %d %d %08x ", static_cast<double>(r.x), static_cast<double>(r.y),
                         static_cast<int>(c.align), static_cast<int>(c.style), c.argb);
            for (const char ch : dl.textOf(c))
                std::fprintf(f, "%02x", static_cast<unsigned>(static_cast<unsigned char>(ch)));
            std::fprintf(f, "\n");
            break;
        }
        }
    }
    std::fclose(f);
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2)
        return 2;
    const std::string out = argv[1];
    juce::ScopedJuceInitialiser_GUI gui;
    int written = 0;
    // Screens: a fresh shell per screen (demo tracks), opened from HOME, two settle frames.
    for (const auto& spec : ui::ScreenRegistry::builtin().all())
    {
        if (! spec.featureFlag.empty())
            continue;
        Fixture fx;
        if (spec.id != "home" && ! fx.shell->open(spec.id))
        {
            std::fprintf(stderr, "SKIP %.*s (not opened)\n", static_cast<int>(spec.id.size()), spec.id.data());
            continue;
        }
        const auto& dl = fx.settle();
        const std::string path = out + "/" + fileName(spec.id, "");
        if (dump(dl, path, spec.id, "default"))
        {
            std::printf("SCREEN %.*s %zu cmds\n", static_cast<int>(spec.id.size()), spec.id.data(),
                        dl.commands().size());
            ++written;
        }
    }
    // Popups by id, over HOME.
    for (const auto& p : ui::PopupRegistry::builtin().all())
    {
        if (! p.featureFlag.empty())
            continue;
        Fixture fx;
        if (! fx.shell->open(p.id))
            continue;
        const auto& dl = fx.settle();
        const std::string path = out + "/" + fileName("popup", p.id);
        if (dump(dl, path, p.id, "popup"))
        {
            std::printf("POPUP %.*s %zu cmds\n", static_cast<int>(p.id.size()), p.id.data(), dl.commands().size());
            ++written;
        }
    }
    std::printf("written %d\n", written);
    return 0;
}
