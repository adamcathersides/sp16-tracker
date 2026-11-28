// The Wayland window of the Linux desktop (plan §13.2 "Display and input"): an xdg-shell toplevel of fixed size
// (minimum = maximum), title and app id "freesp16", server-side decorations through xdg-decoration when the
// compositor offers them (KDE, wlroots; GNOME draws none: the window then has no title bar), and the wl_shm software
// surface. LinuxPlatform picks it when WAYLAND_DISPLAY is set (display=wayland forces it, display=x11 keeps the X11
// window, which also runs under XWayland). Everything happens on the UI thread: the platform's pumpEvents() dispatches
// the connection without blocking, the soft surface's present() waits for the previous frame callback (vsync pacing,
// at most 50 ms so a hidden window does not stall the loop). The libwayland types stay out of this header.
#pragma once

#include "base/Result.h"
#include "hal/Display.h"

#include <memory>
#include <string>

struct wl_display;
struct wl_seat;
struct wl_surface;

namespace platform::linux_desktop
{
// Receives the seat while the registry is dispatched, before any seat event arrives (WaylandInput).
class WaylandSeatClient
{
public:
    virtual ~WaylandSeatClient() = default;
    virtual void seatOffered(wl_seat* seat) = 0;
};

struct WaylandWindowOptions
{
    int width = 0, height = 0;    // the fixed size of the window
    std::string title {};
    std::string appId {"freesp16"}; // matches the .desktop file (packaging/linux)
    std::string socket {};          // empty: $WAYLAND_DISPLAY
};

class WaylandWindow
{
public:
    // Connects, creates the toplevel and waits (up to 2 s) for its first configure.
    static base::Result<std::unique_ptr<WaylandWindow>> open(const WaylandWindowOptions& options,
                                                             WaylandSeatClient* seatClient = nullptr);
    ~WaylandWindow();
    WaylandWindow(const WaylandWindow&) = delete;
    WaylandWindow& operator= (const WaylandWindow&) = delete;

    hal::Size size() const noexcept;
    wl_display* display() const noexcept;
    wl_surface* surface() const noexcept;
    // Sends what is queued, reads what arrived (waiting at most timeoutMs, 0 = never blocks) and dispatches it.
    // False once the connection is broken.
    bool dispatch(int timeoutMs = 0);
    bool closeRequested() const noexcept;     // the compositor's close (title bar button, Alt+F4)
    bool serverDecorations() const noexcept;  // the compositor draws the title bar

    struct Impl;

private:
    explicit WaylandWindow(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
    friend class WaylandSoftSurface;
};

// The first output's size in logical pixels (mode / scale) without opening a window. False without a compositor.
bool waylandScreenSize(int& width, int& height, const std::string& socket = {});

// The software surface: three XRGB8888 wl_shm buffers in one memfd pool; backBuffer() hands out one the compositor
// released, present() attaches it, damages it whole, asks for a frame callback and commits.
base::Result<std::unique_ptr<hal::RenderSurface>> makeWaylandSoftSurface(WaylandWindow& window);

class WaylandDisplay final : public hal::Display
{
public:
    WaylandDisplay(WaylandWindow& window, int scale) : window_(window), scale_(scale) {}
    hal::DisplayMode mode() const noexcept override
    {
        return {window_.size(), 60.0, static_cast<double>(scale_)};
    }
    // Soft only: GLES2 on Wayland (wl_egl_window) is not there yet.
    base::Result<std::unique_ptr<hal::RenderSurface>> createSurface(hal::RenderBackend backend) override;

private:
    WaylandWindow& window_;
    int scale_;
};
} // namespace platform::linux_desktop
