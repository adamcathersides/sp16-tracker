#include "deck/platforms/pi5/display/KmsDisplay.h"

#include "deck/base/Log.h"
#include "deck/os/DynLib.h"
#include "deck/platforms/pi5/display/KmsModes.h"
#include "deck/platforms/shared/linux/display/EglSurface.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <vector>

namespace deck::platform::pi5
{
struct KmsDisplay::State
{
    int fd = -1;
    std::string device;
    std::uint32_t connector = 0, crtc = 0;
    drmModeModeInfo mode {};
    drmModeCrtc* saved = nullptr; // the CRTC as the console had it
    std::string backlight;        // /sys/class/backlight/<name>
    int backlightMax = 0;

    ~State()
    {
        if (saved != nullptr)
            drmModeFreeCrtc(saved);
        if (fd >= 0)
            ::close(fd);
    }
};

namespace
{
// libgbm, loaded at run time (Mesa; no build dependency): the few calls a scan-out surface needs.
struct GbmDevice;
struct GbmSurface;
struct GbmBo;
union GbmBoHandle
{
    void* ptr;
    std::int32_t s32;
    std::uint32_t u32;
    std::int64_t s64;
    std::uint64_t u64;
};
constexpr std::uint32_t kGbmFormatXrgb8888 = 0x34325258; // fourcc 'XR24'
constexpr std::uint32_t kGbmBoUseScanout = 1u << 0, kGbmBoUseRendering = 1u << 2;

struct Gbm
{
    base::os::DynLib lib;
    GbmDevice* (*createDevice)(int) = nullptr;
    void (*destroyDevice)(GbmDevice*) = nullptr;
    GbmSurface* (*createSurface)(GbmDevice*, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) = nullptr;
    void (*destroySurface)(GbmSurface*) = nullptr;
    GbmBo* (*lockFront)(GbmSurface*) = nullptr;
    void (*release)(GbmSurface*, GbmBo*) = nullptr;
    std::uint32_t (*stride)(GbmBo*) = nullptr;
    GbmBoHandle (*handle)(GbmBo*) = nullptr;

    bool load()
    {
        auto l = base::os::DynLib::open("libgbm.so.1", true);
        if (! l)
            return false;
        lib = std::move(l.value());
        createDevice = lib.function<GbmDevice* (*)(int)>("gbm_create_device");
        destroyDevice = lib.function<void (*)(GbmDevice*)>("gbm_device_destroy");
        createSurface = lib.function<GbmSurface* (*)(GbmDevice*, std::uint32_t, std::uint32_t, std::uint32_t,
                                                     std::uint32_t)>("gbm_surface_create");
        destroySurface = lib.function<void (*)(GbmSurface*)>("gbm_surface_destroy");
        lockFront = lib.function<GbmBo* (*)(GbmSurface*)>("gbm_surface_lock_front_buffer");
        release = lib.function<void (*)(GbmSurface*, GbmBo*)>("gbm_surface_release_buffer");
        stride = lib.function<std::uint32_t (*)(GbmBo*)>("gbm_bo_get_stride");
        handle = lib.function<GbmBoHandle (*)(GbmBo*)>("gbm_bo_get_handle");
        return createDevice && destroyDevice && createSurface && destroySurface && lockFront && release && stride &&
               handle;
    }
};

// Waits for the page flip of `fd` to complete (≤ 100 ms: a missed event never blocks the UI loop for good).
void waitFlip(int fd, bool& pending)
{
    drmEventContext ctx {};
    ctx.version = 2;
    ctx.page_flip_handler = [](int, unsigned, unsigned, unsigned, void* data) { *static_cast<bool*>(data) = false; };
    while (pending)
    {
        pollfd p {fd, POLLIN, 0};
        if (::poll(&p, 1, 100) <= 0)
        {
            pending = false;
            return;
        }
        drmHandleEvent(fd, &ctx);
    }
}

// Puts `fb` on the screen: the first frame with SetCrtc (it also sets the mode), then page flips on vsync.
bool show(KmsDisplay::State& s, std::uint32_t fb, bool& modeSet, bool& pending)
{
    if (! modeSet)
    {
        if (drmModeSetCrtc(s.fd, s.crtc, fb, 0, 0, &s.connector, 1, &s.mode) != 0)
            return false;
        modeSet = true;
        return true;
    }
    pending = true;
    if (drmModePageFlip(s.fd, s.crtc, fb, DRM_MODE_PAGE_FLIP_EVENT, &pending) != 0)
    {
        pending = false;
        return drmModeSetCrtc(s.fd, s.crtc, fb, 0, 0, &s.connector, 1, &s.mode) == 0;
    }
    waitFlip(s.fd, pending);
    return true;
}

class KmsSoftSurface final : public hal::RenderSurface
{
public:
    explicit KmsSoftSurface(KmsDisplay::State& s) : s_(s) {}
    ~KmsSoftSurface() override
    {
        for (auto& b : buffers_)
        {
            if (b.map != nullptr)
                ::munmap(b.map, b.size);
            if (b.fb != 0)
                drmModeRmFB(s_.fd, b.fb);
            if (b.handle != 0)
            {
                drm_mode_destroy_dumb d {};
                d.handle = b.handle;
                drmIoctl(s_.fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
            }
        }
    }
    KmsSoftSurface(const KmsSoftSurface&) = delete;
    KmsSoftSurface& operator= (const KmsSoftSurface&) = delete;

    base::Result<void> create()
    {
        for (auto& b : buffers_)
        {
            drm_mode_create_dumb c {};
            c.width = s_.mode.hdisplay;
            c.height = s_.mode.vdisplay;
            c.bpp = 32;
            if (drmIoctl(s_.fd, DRM_IOCTL_MODE_CREATE_DUMB, &c) != 0)
                return base::Result<void>::failure("Cannot allocate a screen buffer", std::strerror(errno));
            b.handle = c.handle;
            b.size = c.size;
            b.stride = c.pitch;
            if (drmModeAddFB(s_.fd, c.width, c.height, 24, 32, c.pitch, c.handle, &b.fb) != 0)
                return base::Result<void>::failure("Cannot use a screen buffer", std::strerror(errno));
            drm_mode_map_dumb m {};
            m.handle = c.handle;
            if (drmIoctl(s_.fd, DRM_IOCTL_MODE_MAP_DUMB, &m) != 0)
                return base::Result<void>::failure("Cannot map a screen buffer", std::strerror(errno));
            b.map = ::mmap(nullptr, b.size, PROT_READ | PROT_WRITE, MAP_SHARED, s_.fd, static_cast<off_t>(m.offset));
            if (b.map == MAP_FAILED)
            {
                b.map = nullptr;
                return base::Result<void>::failure("Cannot map a screen buffer", std::strerror(errno));
            }
            std::memset(b.map, 0, b.size);
        }
        return {};
    }

    hal::RenderBackend backend() const noexcept override { return hal::RenderBackend::Soft; }
    hal::Size size() const noexcept override { return {s_.mode.hdisplay, s_.mode.vdisplay}; }
    hal::FrameBuffer* backBuffer() noexcept override
    {
        auto& b = buffers_[static_cast<std::size_t>(back_)];
        frame_.pixels = b.map;
        frame_.strideBytes = static_cast<int>(b.stride);
        frame_.size = size();
        frame_.format = hal::PixelFormat::Xrgb8888;
        return &frame_;
    }
    void present(std::span<const hal::Rect>) override
    {
        if (show(s_, buffers_[static_cast<std::size_t>(back_)].fb, modeSet_, pending_))
            back_ ^= 1;
    }

private:
    struct Buffer
    {
        std::uint32_t handle = 0, fb = 0, stride = 0;
        std::uint64_t size = 0;
        void* map = nullptr;
    };
    KmsDisplay::State& s_;
    Buffer buffers_[2];
    int back_ = 0;
    bool modeSet_ = false, pending_ = false;
    hal::FrameBuffer frame_;
};

// The GLES2 surface: EGL renders into a GBM surface; after each swap its front buffer goes on the screen.
class KmsGlesSurface final : public hal::RenderSurface
{
public:
    explicit KmsGlesSurface(KmsDisplay::State& s) : s_(s) {}
    ~KmsGlesSurface() override
    {
        inner_.reset(); // EGL first: it renders into the GBM surface
        for (auto& [bo, fb] : fbs_)
            drmModeRmFB(s_.fd, fb);
        if (shown_ != nullptr)
            gbm_.release(surface_, shown_);
        if (surface_ != nullptr)
            gbm_.destroySurface(surface_);
        if (device_ != nullptr)
            gbm_.destroyDevice(device_);
    }
    KmsGlesSurface(const KmsGlesSurface&) = delete;
    KmsGlesSurface& operator= (const KmsGlesSurface&) = delete;

    base::Result<void> create()
    {
        using R = base::Result<void>;
        if (! gbm_.load())
            return R::failure("No GBM (libgbm.so.1)", "Mesa's GBM is needed for GLES2 on the screen");
        device_ = gbm_.createDevice(s_.fd);
        if (device_ == nullptr)
            return R::failure("Cannot start GBM on the card", s_.device);
        surface_ = gbm_.createSurface(device_, s_.mode.hdisplay, s_.mode.vdisplay, kGbmFormatXrgb8888,
                                      kGbmBoUseScanout | kGbmBoUseRendering);
        if (surface_ == nullptr)
            return R::failure("Cannot create a GBM surface", s_.device);
        shared::linux_gl::EglTarget t;
        t.nativeDisplay = device_;
        t.nativeWindow = reinterpret_cast<std::uintptr_t>(surface_);
        t.size = [this] { return hal::Size {s_.mode.hdisplay, s_.mode.vdisplay}; };
        t.nativeVisual = kGbmFormatXrgb8888;
        t.afterSwap = [this] { flip(); };
        auto inner = shared::linux_gl::makeEglSurface(t, shared::linux_gl::kMesa);
        if (! inner)
            return R::failure(inner.error().message, inner.error().detail);
        inner_ = std::move(inner.value());
        return {};
    }

    hal::RenderBackend backend() const noexcept override { return hal::RenderBackend::Gles2; }
    hal::Size size() const noexcept override { return inner_->size(); }
    bool makeCurrent() noexcept override { return inner_->makeCurrent(); }
    const hal::Gles2Api* gles() const noexcept override { return inner_->gles(); }
    void present(std::span<const hal::Rect> damage) override { inner_->present(damage); }

private:
    void flip()
    {
        GbmBo* bo = gbm_.lockFront(surface_);
        if (bo == nullptr)
            return;
        auto it = fbs_.find(bo);
        if (it == fbs_.end())
        {
            std::uint32_t fb = 0;
            if (drmModeAddFB(s_.fd, s_.mode.hdisplay, s_.mode.vdisplay, 24, 32, gbm_.stride(bo), gbm_.handle(bo).u32,
                             &fb) != 0)
            {
                gbm_.release(surface_, bo);
                return;
            }
            it = fbs_.emplace(bo, fb).first;
        }
        show(s_, it->second, modeSet_, pending_);
        if (shown_ != nullptr)
            gbm_.release(surface_, shown_);
        shown_ = bo;
    }

    KmsDisplay::State& s_;
    Gbm gbm_;
    GbmDevice* device_ = nullptr;
    GbmSurface* surface_ = nullptr;
    GbmBo* shown_ = nullptr;
    std::unordered_map<GbmBo*, std::uint32_t> fbs_;
    std::unique_ptr<hal::RenderSurface> inner_;
    bool modeSet_ = false, pending_ = false;
};

// The first connected connector of `fd`, its CRTC and the mode to use; false when the card drives no screen.
bool pick(KmsDisplay::State& s, int wantWidth, int wantHeight)
{
    drmModeRes* res = drmModeGetResources(s.fd);
    if (res == nullptr)
        return false;
    bool found = false;
    for (int i = 0; i < res->count_connectors && ! found; ++i)
    {
        drmModeConnector* c = drmModeGetConnector(s.fd, res->connectors[i]);
        if (c == nullptr)
            continue;
        if (c->connection == DRM_MODE_CONNECTED && c->count_modes > 0)
        {
            std::vector<KmsMode> modes;
            for (int m = 0; m < c->count_modes; ++m)
                modes.push_back({c->modes[m].hdisplay, c->modes[m].vdisplay, static_cast<int>(c->modes[m].vrefresh),
                                 (c->modes[m].type & DRM_MODE_TYPE_PREFERRED) != 0});
            const int chosen = chooseKmsMode(modes, wantWidth, wantHeight);
            // The CRTC: the encoder's current one, else the first this connector's encoders can drive.
            std::uint32_t crtc = 0;
            if (drmModeEncoder* e = c->encoder_id != 0 ? drmModeGetEncoder(s.fd, c->encoder_id) : nullptr)
            {
                crtc = e->crtc_id;
                drmModeFreeEncoder(e);
            }
            for (int k = 0; k < c->count_encoders && crtc == 0; ++k)
                if (drmModeEncoder* e = drmModeGetEncoder(s.fd, c->encoders[k]))
                {
                    for (int j = 0; j < res->count_crtcs && crtc == 0; ++j)
                        if ((e->possible_crtcs >> j & 1u) != 0)
                            crtc = res->crtcs[j];
                    drmModeFreeEncoder(e);
                }
            if (chosen >= 0 && crtc != 0)
            {
                s.connector = c->connector_id;
                s.crtc = crtc;
                s.mode = c->modes[chosen];
                found = true;
            }
        }
        drmModeFreeConnector(c);
    }
    drmModeFreeResources(res);
    return found;
}
} // namespace

KmsDisplay::KmsDisplay(std::unique_ptr<State> state) : state_(std::move(state)) {}

KmsDisplay::~KmsDisplay()
{
    restore();
}

base::Result<std::unique_ptr<KmsDisplay>> KmsDisplay::open(const std::string& device, int wantWidth, int wantHeight)
{
    using R = base::Result<std::unique_ptr<KmsDisplay>>;
    std::vector<std::string> candidates;
    if (! device.empty())
        candidates.push_back(device);
    else
        for (int i = 0; i < 4; ++i)
            candidates.push_back("/dev/dri/card" + std::to_string(i));
    std::string why = "no /dev/dri/card*";
    for (const auto& path : candidates)
    {
        auto s = std::make_unique<State>();
        s->fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
        if (s->fd < 0)
        {
            if (errno != ENOENT)
                why = path + ": " + std::strerror(errno);
            continue;
        }
        s->device = path;
        if (! pick(*s, wantWidth, wantHeight))
        {
            why = path + ": no connected screen";
            continue;
        }
        if (drmSetMaster(s->fd) != 0 && errno != EBUSY && errno != EINVAL)
        {
            why = path + ": not the DRM master (a desktop session owns the screen?)";
            continue;
        }
        s->saved = drmModeGetCrtc(s->fd, s->crtc);
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator("/sys/class/backlight", ec))
        {
            std::ifstream max(entry.path() / "max_brightness");
            int value = 0;
            if (max >> value && value > 0)
            {
                s->backlight = entry.path().string();
                s->backlightMax = value;
                break;
            }
        }
        return std::unique_ptr<KmsDisplay>(new KmsDisplay(std::move(s)));
    }
    return R::failure("No screen through DRM/KMS", why);
}

hal::DisplayMode KmsDisplay::mode() const noexcept
{
    hal::DisplayMode m;
    m.size = {state_->mode.hdisplay, state_->mode.vdisplay};
    m.refreshHz = state_->mode.vrefresh > 0 ? static_cast<double>(state_->mode.vrefresh) : 60.0;
    return m;
}

base::Result<std::unique_ptr<hal::RenderSurface>> KmsDisplay::createSurface(hal::RenderBackend backend)
{
    using R = base::Result<std::unique_ptr<hal::RenderSurface>>;
    if (backend == hal::RenderBackend::Gles2)
    {
        auto surface = std::make_unique<KmsGlesSurface>(*state_);
        if (auto made = surface->create(); ! made)
            return R::failure(made.error().message, made.error().detail);
        return std::unique_ptr<hal::RenderSurface>(std::move(surface));
    }
    auto surface = std::make_unique<KmsSoftSurface>(*state_);
    if (auto made = surface->create(); ! made)
        return R::failure(made.error().message, made.error().detail);
    return std::unique_ptr<hal::RenderSurface>(std::move(surface));
}

void KmsDisplay::setBacklight(float level01)
{
    if (state_->backlight.empty())
        return;
    const float level = level01 < 0.0f ? 0.0f : (level01 > 1.0f ? 1.0f : level01);
    std::ofstream out(state_->backlight + "/brightness");
    out << static_cast<int>(level * static_cast<float>(state_->backlightMax) + 0.5f);
}

void KmsDisplay::restore() noexcept
{
    State& s = *state_;
    if (s.saved != nullptr && s.saved->mode_valid)
        drmModeSetCrtc(s.fd, s.saved->crtc_id, s.saved->buffer_id, s.saved->x, s.saved->y, &s.connector, 1,
                       &s.saved->mode);
}

std::string KmsDisplay::describe() const
{
    return state_->device + " " + std::to_string(state_->mode.hdisplay) + "x" + std::to_string(state_->mode.vdisplay) +
           "@" + std::to_string(state_->mode.vrefresh) + (state_->backlight.empty() ? "" : ", backlight");
}
} // namespace deck::platform::pi5
