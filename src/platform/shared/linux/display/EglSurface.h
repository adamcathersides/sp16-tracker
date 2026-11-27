// A GLES2 render surface on an X11 window through EGL, from exactly one driver flavour loaded at run time (Mesa on the
// desktop; the Vivante GC2000's -x11 flavour on the unit, whose flavours share sonames and must never be mixed in one
// process). Nothing links libEGL/libGLESv2: the libraries are opened with dlopen and the hal::Gles2Api table is
// resolved from them (replacing v1's gldispatch stubs).
#pragma once

#include "hal/Display.h"
#include "platform/shared/linux/display/X11Window.h"

#include <memory>

namespace platform::shared::linux_gl
{
struct GlDriver
{
    const char* flavour; // ≤ 15 characters, logged; one flavour per process
    const char* gal;     // loaded first with RTLD_GLOBAL (Vivante GAL); may be null
    const char* egl;
    const char* gles;
};
inline constexpr GlDriver kMesa {"mesa", nullptr, "libEGL.so.1", "libGLESv2.so.2"};
inline constexpr GlDriver kVivanteX11 {"vivante-x11", "libGAL-x11.so", "libEGL-x11.so", "libGLESv2-x11.so.2.0.0"};

// Creates the context and the window surface (vsync on). The context is current on the calling thread afterwards;
// call makeCurrent() on the render thread before drawing.
base::Result<std::unique_ptr<hal::RenderSurface>> makeEglSurface(linux_x11::X11Window& window, const GlDriver& driver);

// The flavour loaded in this process (nullptr before the first makeEglSurface).
const char* loadedFlavour() noexcept;
} // namespace platform::shared::linux_gl
