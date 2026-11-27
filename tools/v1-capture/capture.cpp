// One-off capture against the v1 build (feat/external-audio-interface e971b41): the glyph atlases v1 builds with
// JUCE, and the soft renderer's output of the reference DrawList, as raw files for v2's pixel goldens.
#include "tests/unit/render/RenderFixtures.h"
#include "ui/render/GlyphAtlas.h"
#include "ui/render/Renderer.h"

#include <juce_events/juce_events.h>

#include <cstdio>
#include <string>

int main(int argc, char** argv)
{
    if (argc < 2)
        return 2;
    const std::string out = argv[1];
    juce::ScopedJuceInitialiser_GUI gui;
    struct Size
    {
        int w, h;
    };
    for (const Size s : {Size{800, 480}, Size{1280, 768}, Size{1024, 600}})
    {
        const float scale = ui::CanvasTransform::fit(s.w, s.h).scale;
        ui::GlyphAtlas atlas;
        std::string error;
        if (! atlas.build(scale, error))
        {
            std::fprintf(stderr, "build %s\n", error.c_str());
            return 1;
        }
        const std::string ap = out + "/" + ui::GlyphAtlas::cacheFileName(scale);
        if (! atlas.save(ap, error))
        {
            std::fprintf(stderr, "save %s\n", error.c_str());
            return 1;
        }
        std::printf("ATLAS %s %s\n", ap.c_str(), atlas.describe().c_str());
        for (int variant = 0; variant < 3; ++variant)
            for (int damage = 0; damage < 2; ++damage)
            {
                auto r = ui::makeCpuRenderer(ui::makeSoftRasterizer(atlas), ui::makeMemoryPresenter(s.w, s.h),
                                             &atlas);
                r->setDamageTracking(damage != 0);
                ui::FrameTiming t;
                std::vector<std::uint32_t> px;
                // damage on: frame of variant 0 first, then the variant (a partial redraw)
                if (damage != 0)
                {
                    ui::DrawList first;
                    rendertest::referenceList(first, 0);
                    r->render(first, t);
                }
                ui::DrawList dl;
                rendertest::referenceList(dl, variant);
                r->render(dl, t);
                r->readPixels(px);
                const std::string p = out + "/reference-" + std::to_string(s.w) + "x" + std::to_string(s.h) + "-v" +
                                      std::to_string(variant) + (damage != 0 ? "-damage" : "") + ".rgba";
                std::FILE* f = std::fopen(p.c_str(), "wb");
                std::fwrite(px.data(), 4, px.size(), f);
                std::fclose(f);
                std::printf("FRAME %s\n", p.c_str());
            }
    }
    return 0;
}
