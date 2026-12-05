// The unit's screen (see Imx6Display.h).
#include "deck/platforms/sp16/display/Imx6Display.h"

#include "deck/base/Log.h"
#include "deck/os/DynLib.h"
#include "deck/platforms/shared/Settings.h"
#include "deck/platforms/shared/linux/display/EglSurface.h"
#include "deck/platforms/sp16/io/DeviceId.h"
#include "deck/platforms/sp16/io/ScreenMath.h"

#include <fcntl.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>

namespace deck::platform::imx6
{
namespace gl = shared::linux_gl;

namespace
{
constexpr unsigned long kBacklightIoctl = 0x40047000UL; // _IOW('p', 0, int): the level, 0…255
constexpr int kBacklightIoctlMax = 255;

constexpr gl::GlDriver kVivanteFb {"vivante-fb", "libGAL-fb.so", "libEGL-fb.so", "libGLESv2-fb.so.2.0.0"};

int readInt(const std::string& path, int fallback)
{
    std::ifstream in(path);
    int v = fallback;
    if (in >> v)
        return v;
    return fallback;
}

// The -fb flavour's window system: a display per frame buffer, a window on it.
struct FbApi
{
    base::os::DynLib gal, egl; // the -fb flavour, kept loaded (makeEglSurface opens the same libraries again)
    void* (*getDisplayByIndex)(int) = nullptr;
    void (*getDisplayGeometry)(void*, int*, int*) = nullptr;
    void* (*createWindow)(void*, int, int, int, int) = nullptr;
};

FbApi& fbApi()
{
    static FbApi api;
    return api;
}

// The soft surface: the GUI's XRGB8888 back buffer, converted into the mapped RGB565 frame buffer on present(). When
// the frame buffer already has two pages (yres_virtual ≥ 2 × yres, the mode is never changed), present() converts into
// the page not shown and pans to it (FBIOPAN_DISPLAY, at the vertical blank): no tearing. That page last got the frame
// before the previous one, so it takes this frame's damage and the previous frame's.
class FbSoftSurface final : public hal::RenderSurface
{
public:
    FbSoftSurface(int fd, void* map, std::size_t mapBytes, int strideBytes, hal::Size size, const fb_var_screeninfo* flip)
        : fd_(fd), map_(static_cast<std::uint16_t*>(map)), mapBytes_(mapBytes), stridePixels_(strideBytes / 2), size_(size),
          pixels_(static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height))
    {
        back_.pixels = pixels_.data();
        back_.strideBytes = size.width * 4;
        back_.size = size;
        back_.format = hal::PixelFormat::Xrgb8888;
        if (flip != nullptr)
        {
            var_ = *flip;
            flip_ = true;
            previous_.reserve(64);
            current_.reserve(64);
        }
    }
    ~FbSoftSurface() override { ::munmap(map_, mapBytes_); }

    hal::RenderBackend backend() const noexcept override { return hal::RenderBackend::Soft; }
    hal::Size size() const noexcept override { return size_; }
    hal::FrameBuffer* backBuffer() noexcept override { return &back_; }
    void present(std::span<const hal::Rect> damage) override
    {
        const hal::Rect whole {0, 0, size_.width, size_.height};
        const std::span<const hal::Rect> rects = damage.empty() ? std::span<const hal::Rect>(&whole, 1) : damage;
        if (! flip_)
        {
            int arg = 0;
            (void) ::ioctl(fd_, FBIO_WAITFORVSYNC, &arg); // best effort: copy right after the vertical blank
            for (const auto& r : rects)
                convert(r, 0);
            return;
        }
        const int page = 1 - shown_;
        for (const auto& r : rects)
            convert(r, page);
        for (const auto& r : previous_) // what this page missed while the other one was shown
            convert(r, page);
        var_.xoffset = 0;
        var_.yoffset = static_cast<unsigned>(page * size_.height);
        if (::ioctl(fd_, FBIOPAN_DISPLAY, &var_) != 0)
        {
            flip_ = false; // the driver refuses: one page from now on, drawn in full once
            convert(whole, 0);
            return;
        }
        shown_ = page;
        current_.assign(rects.begin(), rects.end()); // reserved: no allocation for a usual frame
        previous_.swap(current_);
    }

private:
    void convert(const hal::Rect& r, int page) noexcept
    {
        const int x0 = std::clamp(r.x, 0, size_.width), x1 = std::clamp(r.x + r.width, 0, size_.width);
        const int y0 = std::clamp(r.y, 0, size_.height), y1 = std::clamp(r.y + r.height, 0, size_.height);
        std::uint16_t* base = map_ + static_cast<std::size_t>(page) * static_cast<std::size_t>(size_.height) *
                                         static_cast<std::size_t>(stridePixels_);
        for (int y = y0; y < y1; ++y)
            io::toRgb565(pixels_.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(size_.width) +
                             static_cast<std::size_t>(x0),
                         base + static_cast<std::size_t>(y) * static_cast<std::size_t>(stridePixels_) + x0, x1 - x0);
    }

    int fd_;
    std::uint16_t* map_; // the frame buffer: RGB565, line_length / 2 pixels per row
    std::size_t mapBytes_;
    int stridePixels_;
    hal::Size size_;
    std::vector<std::uint32_t> pixels_;
    hal::FrameBuffer back_;
    fb_var_screeninfo var_ {};
    bool flip_ = false;
    int shown_ = 0;                             // the page on screen
    std::vector<hal::Rect> previous_, current_; // the last frame's damage (the page not shown missed it)
};
} // namespace

Imx6Display::Imx6Display(const hal::PlatformSettings& settings)
    : fbDevice_(shared::setting(settings, "fb_device", "/dev/fb0")),
      backlightDir_(shared::setting(settings, "backlight", "/dev/backlight"))
{
    fb_ = ::open(fbDevice_.c_str(), O_RDWR | O_CLOEXEC);
    const auto which = shared::setting(settings, "display");
    if (which == "x11" || (which.empty() && fb_ < 0 && std::getenv("DISPLAY") != nullptr))
    {
        shared::linux_x11::X11WindowOptions o; // unmanaged: borderless, covering the screen, no cursor
        o.threads = true; // the emulator's shim sends the touches from a thread of its own
        auto w = shared::linux_x11::X11Window::open(o);
        if (w)
        {
            window_ = std::move(w.value());
            size_ = window_->size();
            note_ = "X11 window";
        }
        else
            note_ = "no X11 window: " + w.error().message;
    }
    fb_var_screeninfo var {};
    if (fb_ >= 0 && ::ioctl(fb_, FBIOGET_VSCREENINFO, &var) == 0 && var.xres > 0 && var.yres > 0)
        size_ = {static_cast<int>(var.xres), static_cast<int>(var.yres)};
    if (backlightDir_.starts_with("/dev/"))
    {
        backlightFd_ = ::open(backlightDir_.c_str(), O_RDWR | O_CLOEXEC);
        if (backlightFd_ >= 0 && ! io::isCharDevice(backlightFd_, io::kBacklightNumber))
        {
            DECK_LOG_WARN("display", "backlight: %s is not the backlight device (156:0)", backlightDir_.c_str());
            ::close(backlightFd_);
            backlightFd_ = -1;
        }
        backlightMax_ = backlightFd_ >= 0 ? kBacklightIoctlMax : 0;
    }
    else if (io::isUnsafeBacklightPath(backlightDir_))
        DECK_LOG_WARN("display", "backlight: %s is refused (the kernel oopses on it)", backlightDir_.c_str());
    else if (backlightDir_ != "none")
        backlightMax_ = readInt(backlightDir_ + "/max_brightness", 0);
}

Imx6Display::~Imx6Display()
{
    window_.reset();
    restore(); // whoever runs next (the boot menu, the stock application) finds page 0 shown
    if (fb_ >= 0)
        ::close(fb_);
    if (backlightFd_ >= 0)
        ::close(backlightFd_);
}

std::string Imx6Display::describe() const
{
    return (window_ ? std::string("X11") : fbDevice_) + " " + std::to_string(size_.width) + "x" + std::to_string(size_.height) +
           (note_.empty() ? "" : " (" + note_ + ")") + (backlightMax_ > 0 ? ", backlight" : ", no backlight");
}

base::Result<std::unique_ptr<hal::RenderSurface>> Imx6Display::createSurface(hal::RenderBackend backend)
{
    if (window_)
    {
        if (backend == hal::RenderBackend::Gles2)
            return gl::makeEglSurface(*window_, gl::kVivanteX11);
        return shared::linux_x11::makeX11SoftSurface(*window_);
    }
    if (backend == hal::RenderBackend::Gles2)
        return createGles2();
    return createSoft();
}

base::Result<std::unique_ptr<hal::RenderSurface>> Imx6Display::createGles2()
{
    using R = base::Result<std::unique_ptr<hal::RenderSurface>>;
    // Two pages when the frame buffer has room: eglSwapBuffers pans between them instead of copying.
    fb_var_screeninfo var {};
    if (fb_ >= 0 && ::ioctl(fb_, FBIOGET_VSCREENINFO, &var) == 0 && var.yres_virtual >= 2 * var.yres)
        ::setenv("FB_MULTI_BUFFER", "2", 0);
    auto& api = fbApi();
    if (! api.egl.loaded())
    {
        auto gal = base::os::DynLib::open(kVivanteFb.gal);
        if (! gal)
            return R::failure("The graphics driver is missing", gal.error().detail);
        api.gal = std::move(gal.value());
        auto egl = base::os::DynLib::open(kVivanteFb.egl);
        if (! egl)
            return R::failure("The graphics driver is missing", egl.error().detail);
        api.egl = std::move(egl.value());
        api.getDisplayByIndex = api.egl.function<void* (*)(int)>("fbGetDisplayByIndex");
        api.getDisplayGeometry = api.egl.function<void (*)(void*, int*, int*)>("fbGetDisplayGeometry");
        api.createWindow = api.egl.function<void* (*)(void*, int, int, int, int)>("fbCreateWindow");
    }
    if (api.getDisplayByIndex == nullptr || api.createWindow == nullptr)
        return R::failure("The graphics driver has no frame buffer windows", kVivanteFb.egl);
    void* display = api.getDisplayByIndex(0);
    int w = size_.width, h = size_.height;
    if (display != nullptr && api.getDisplayGeometry != nullptr)
        api.getDisplayGeometry(display, &w, &h);
    void* window = display != nullptr ? api.createWindow(display, 0, 0, w, h) : nullptr;
    if (window == nullptr)
        return R::failure("Cannot open the frame buffer for GLES2", fbDevice_);
    gl::EglTarget target;
    target.nativeDisplay = display;
    target.nativeWindow = reinterpret_cast<std::uintptr_t>(window);
    const hal::Size size {w, h};
    target.size = [size] { return size; };
    target.rgb565 = true;
    auto s = gl::makeEglSurface(target, kVivanteFb);
    if (s)
        note_ = std::string("GLES2 ") + kVivanteFb.flavour + (std::getenv("FB_MULTI_BUFFER") ? ", 2 pages" : "");
    return s;
}

base::Result<std::unique_ptr<hal::RenderSurface>> Imx6Display::createSoft()
{
    using R = base::Result<std::unique_ptr<hal::RenderSurface>>;
    if (fb_ < 0)
        return R::failure("No frame buffer", fbDevice_);
    fb_var_screeninfo var {};
    fb_fix_screeninfo fix {};
    if (::ioctl(fb_, FBIOGET_VSCREENINFO, &var) != 0 || ::ioctl(fb_, FBIOGET_FSCREENINFO, &fix) != 0)
        return R::failure("Cannot read the frame buffer's mode", fbDevice_);
    if (var.bits_per_pixel != 16)
        return R::failure("The frame buffer is not RGB565", std::to_string(var.bits_per_pixel) + " bits per pixel");
    restore(); // draw on page 0
    void* map = ::mmap(nullptr, fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_, 0);
    if (map == MAP_FAILED)
        return R::failure("Cannot map the frame buffer", fbDevice_);
    // Two pages only when the frame buffer already has them (the mode is left as the system set it).
    const std::size_t page = static_cast<std::size_t>(fix.line_length) * var.yres;
    const bool twoPages = var.yres == static_cast<unsigned>(size_.height) && var.yres_virtual >= 2 * var.yres &&
                          fix.smem_len >= 2 * page;
    note_ = twoPages ? "soft RGB565, 2 pages" : "soft RGB565";
    return std::unique_ptr<hal::RenderSurface>(std::make_unique<FbSoftSurface>(
        fb_, map, fix.smem_len, static_cast<int>(fix.line_length), size_, twoPages ? &var : nullptr));
}

void Imx6Display::setBacklight(float level01)
{
    level_ = std::clamp(level01, 0.0f, 1.0f);
    if (backlightMax_ <= 0 || dimmed_)
        return;
    writeBacklight(io::backlightValue(level_, backlightMax_));
}

void Imx6Display::writeBacklight(int value) noexcept
{
    if (backlightFd_ >= 0)
    {
        if (::ioctl(backlightFd_, kBacklightIoctl, &value) != 0)
            DECK_LOG_WARN("display", "backlight: level %d: %s", value, std::strerror(errno));
        return;
    }
    std::ofstream out(backlightDir_ + "/brightness");
    out << value << '\n';
    if (! out)
        DECK_LOG_WARN("display", "backlight: cannot write %s/brightness", backlightDir_.c_str());
}

void Imx6Display::setDimmed(bool on)
{
    constexpr float kDimLevel = 0.1f;
    if (backlightMax_ <= 0)
        return;
    dimmed_ = on;
    writeBacklight(io::backlightValue(on ? kDimLevel * level_ : level_, backlightMax_));
}

void Imx6Display::restore() noexcept
{
    if (fb_ < 0)
        return;
    fb_var_screeninfo var {};
    if (::ioctl(fb_, FBIOGET_VSCREENINFO, &var) != 0 || (var.xoffset == 0 && var.yoffset == 0))
        return;
    var.xoffset = 0;
    var.yoffset = 0;
    (void) ::ioctl(fb_, FBIOPAN_DISPLAY, &var);
}
} // namespace deck::platform::imx6
