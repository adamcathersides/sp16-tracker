// The Pi 5's screen without a desktop session: DRM/KMS on the V3D/VC6 display controller (/dev/dri/card*), the first
// connected connector in the mode chooseKmsMode picks.
//
//   Soft    two dumb buffers (XRGB8888), page-flipped on vsync: the GUI draws into the one not on screen
//   Gles2   a GBM surface (libgbm, loaded at run time) under Mesa's EGL; each eglSwapBuffers puts its front buffer on
//           the screen with a page flip
//
// The process needs the DRM master: no desktop session on that card (the console is fine), and the user in the
// "video" group. restore() puts back the CRTC the console had. The backlight is /sys/class/backlight/*.
//
//   drm_device=/dev/dri/card1      the card (default: the first with a connected connector)
//   display_mode=1280x720          the mode, when the screen offers it (default: its preferred one)
#pragma once

#include "deck/base/Result.h"
#include "deck/hal/Display.h"

#include <cstdint>
#include <memory>
#include <string>

namespace deck::platform::pi5
{
class KmsDisplay final : public hal::Display
{
public:
    // Opens the card and picks the connector, CRTC and mode; fails without a usable screen.
    static base::Result<std::unique_ptr<KmsDisplay>> open(const std::string& device, int wantWidth, int wantHeight);
    ~KmsDisplay() override;
    KmsDisplay(const KmsDisplay&) = delete;
    KmsDisplay& operator= (const KmsDisplay&) = delete;

    hal::DisplayMode mode() const noexcept override;
    base::Result<std::unique_ptr<hal::RenderSurface>> createSurface(hal::RenderBackend backend) override;
    void setBacklight(float level01) override;
    void restore() noexcept override;
    std::string describe() const;

    struct State; // opaque: the card's handles (libdrm types)

private:
    explicit KmsDisplay(std::unique_ptr<State> state);
    std::unique_ptr<State> state_;
};
} // namespace deck::platform::pi5
