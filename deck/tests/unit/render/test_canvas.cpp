// The canvas size an app sets (deck::render::setCanvasSize): the surface fit and the damage follow it.
#include "deck/render/Damage.h"
#include "deck/render/Renderer.h"

#include <catch_amalgamated.hpp>

using namespace deck::render;

TEST_CASE("render canvas: the SP-16 apps' 1280 x 768 by default, the app's own when set")
{
    const auto initial = canvasSize();
    CHECK(initial.width == 1280);
    CHECK(initial.height == 768);
    CHECK(CanvasTransform::fit(800, 480).scale == Catch::Approx(0.625));

    setCanvasSize({640, 480});
    const auto t = CanvasTransform::fit(1280, 1080); // wider than 4:3: letterboxed left and right
    CHECK(t.scale == Catch::Approx(2.0));
    CHECK(t.offsetX == Catch::Approx(0));
    CHECK(t.offsetY == Catch::Approx(60));
    DamageTracker damage;
    damage.invalidate({600, 400, 100, 100}); // clipped to the canvas
    const auto clipped = damage.take();
    REQUIRE(clipped.size() == 1);
    CHECK(clipped[0].right() == Catch::Approx(640));
    CHECK(clipped[0].bottom() == Catch::Approx(480));
    damage.invalidateAll();
    const auto all = damage.take();
    REQUIRE(all.size() == 1);
    CHECK(all[0].w == Catch::Approx(640));
    CHECK(all[0].h == Catch::Approx(480));

    setCanvasSize(initial);
}
