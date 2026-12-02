// GLES2 on the Wayland window (wl_egl_window + EGL from Mesa): clear, read back, paced swaps. On a private headless
// KWin, else the session's compositor; skipped without one or without a GLES2 driver.
#if DECK_WITH_WAYLAND
#include "deck/platforms/linux/display/WaylandWindow.h"
#include "deck/platforms/shared/linux/display/EglSurface.h"
#include "unit/platform_linux/WaylandCompositor.h"

#include <catch_amalgamated.hpp>

using namespace deck::platform::linux_desktop;

TEST_CASE("wayland egl surface clears, reads back and swaps paced", "[wayland]")
{
    test_wayland::Compositor compositor;
    if (! compositor.ok)
        SKIP("no Wayland compositor (kwin_wayland or WAYLAND_DISPLAY)");
    WaylandWindowOptions o;
    o.width = 160;
    o.height = 96;
    o.title = "decktest gl test";
    o.socket = compositor.socket;
    auto window = WaylandWindow::open(o);
    REQUIRE(window);
    WaylandDisplay display(*window.value(), 1);
    auto surface = display.createSurface(deck::hal::RenderBackend::Gles2);
    if (! surface)
        SKIP("no GLES2 on this compositor: " + surface.error().message + " (" + surface.error().detail + ")");
    auto& s = *surface.value();
    REQUIRE(s.backend() == deck::hal::RenderBackend::Gles2);
    CHECK(s.size() == deck::hal::Size {160, 96});
    REQUIRE(s.makeCurrent());
    const auto* gl = s.gles();
    REQUIRE(gl != nullptr);
    REQUIRE(gl->complete());

    constexpr int kFrames = 30;
    const auto start = deck::base::os::monotonicNs();
    for (int f = 0; f < kFrames; ++f)
    {
        gl->viewport(0, 0, 160, 96);
        gl->clearColor(1.0f, 0.5f, 0.0f, 1.0f);
        gl->clear(deck::hal::gl::kColorBufferBit);
        if (f == 0)
        {
            std::uint8_t px[4] = {};
            gl->readPixels(10, 10, 1, 1, deck::hal::gl::kRgba, deck::hal::gl::kUnsignedByte, px);
            REQUIRE(gl->getError() == deck::hal::gl::kNoError);
            CHECK(px[0] == 255);
            CHECK(int(px[1]) == Catch::Approx(128).margin(1));
            CHECK(px[2] == 0);
        }
        s.present({});
        REQUIRE(window.value()->dispatch(0));
    }
    const double seconds = static_cast<double>(deck::base::os::monotonicNs() - start) / 1e9;
    CHECK(seconds > kFrames / 240.0); // paced by frame callbacks, not free-running
    if (! compositor.socket.empty())
        CHECK(seconds < kFrames * 0.045); // and not stuck on the 50 ms fallback
    surface.value().reset();
    CHECK(window.value()->dispatch(0));
}
#endif
