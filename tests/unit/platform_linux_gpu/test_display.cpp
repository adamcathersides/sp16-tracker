// The desktop window's surfaces, on a real X display. Skipped (passes without checks) when there is no display.
#include "base/os/Process.h"
#include "platform/shared/linux/display/EglSurface.h"
#include "platform/shared/linux/display/X11Window.h"

#include <catch_amalgamated.hpp>

using namespace platform::shared;

namespace
{
std::unique_ptr<linux_x11::X11Window> openTestWindow()
{
    if (! base::os::environment("DISPLAY"))
        return nullptr;
    linux_x11::X11WindowOptions o;
    o.managed = true;
    o.width = 160;
    o.height = 96;
    o.title = "freesp16 test";
    auto w = linux_x11::X11Window::open(o);
    return w ? std::move(w.value()) : nullptr;
}
} // namespace

TEST_CASE("x11 soft surface presents")
{
    auto window = openTestWindow();
    if (! window)
        SKIP("no X display");
    auto surface = linux_x11::makeX11SoftSurface(*window);
    REQUIRE(surface.ok());
    auto* fb = surface.value()->backBuffer();
    REQUIRE(fb != nullptr);
    REQUIRE(fb->size == hal::Size {160, 96});
    static_cast<std::uint32_t*>(fb->pixels)[0] = 0x00FF0000u;
    surface.value()->present({});
}

TEST_CASE("egl surface clears and reads back through the GLES2 table")
{
    auto window = openTestWindow();
    if (! window)
        SKIP("no X display");
    auto surface = linux_gl::makeEglSurface(*window, linux_gl::kMesa);
    if (! surface)
        SKIP("no GLES2 driver: " + surface.error().detail);
    REQUIRE(std::string(linux_gl::loadedFlavour()) == "mesa");
    auto& s = *surface.value();
    REQUIRE(s.backend() == hal::RenderBackend::Gles2);
    REQUIRE(s.makeCurrent());
    const auto* gl = s.gles();
    REQUIRE(gl != nullptr);
    REQUIRE(gl->complete());
    gl->viewport(0, 0, 160, 96);
    gl->clearColor(1.0f, 0.5f, 0.0f, 1.0f);
    gl->clear(hal::gl::kColorBufferBit);
    std::uint8_t px[4] = {};
    gl->readPixels(10, 10, 1, 1, hal::gl::kRgba, hal::gl::kUnsignedByte, px);
    REQUIRE(gl->getError() == hal::gl::kNoError);
    REQUIRE(px[0] == 255);
    REQUIRE(int(px[1]) == Catch::Approx(128).margin(1));
    REQUIRE(px[2] == 0);
    s.present({});

    // A second flavour is refused in the same process.
    REQUIRE_FALSE(linux_gl::makeEglSurface(*window, linux_gl::kVivanteX11).ok());
}
