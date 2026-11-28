#include "app/GuiHost.h"

#include "app/EngineHost.h"
#include "app/UiSync.h"
#include "app/views/Areas.h"
#include "base/Log.h"
#include "edit/CommandBus.h"
#include "gui/core/Touch.h"
#include "gui/render/GlesRenderer.h"
#include "gui/screens/Screens.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace app
{
// The renderer's pixels: an offscreen canvas-sized buffer (persistent, so damage tracking holds), copied centred into
// the surface's back buffer at present.
class GuiHost::Presenter final : public gui::PixelPresenter
{
public:
    Presenter(int w, int h) : w_(w), h_(h), px_(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0u) {}
    int width() const noexcept override { return w_; }
    int height() const noexcept override { return h_; }
    std::uint32_t* pixels() noexcept override { return px_.data(); }
    int stridePixels() const noexcept override { return w_; }
    bool present() override { return blit(); }
    std::string describe() const override { return "offscreen canvas → surface"; }
    void setSurface(hal::RenderSurface* s) noexcept { surface_ = s; }
    const std::vector<std::uint32_t>& canvas() const noexcept { return px_; }

private:
    bool blit()
    {
        if (surface_ == nullptr)
            return false;
        auto* fb = surface_->backBuffer();
        if (fb == nullptr || fb->pixels == nullptr || fb->format != hal::PixelFormat::Xrgb8888)
            return false;
        const int W = fb->size.width, H = fb->size.height;
        const int ox = (W - w_) / 2, oy = (H - h_) / 2;
        const std::uint32_t bg = px_.empty() ? 0u : px_[0]; // the canvas background fills the letterbox
        for (int y = 0; y < H; ++y)
        {
            auto* row = static_cast<std::uint32_t*>(
                static_cast<void*>(static_cast<std::uint8_t*>(fb->pixels) + static_cast<std::ptrdiff_t>(y) * fb->strideBytes));
            const int sy = y - oy;
            if (sy < 0 || sy >= h_)
            {
                std::fill(row, row + W, bg);
                continue;
            }
            const int x0 = std::max(0, ox), x1 = std::min(W, ox + w_);
            std::fill(row, row + x0, bg);
            if (x1 > x0)
                std::memcpy(row + x0, px_.data() + static_cast<std::size_t>(sy) * static_cast<std::size_t>(w_) + (x0 - ox),
                            sizeof(std::uint32_t) * static_cast<std::size_t>(x1 - x0));
            std::fill(row + std::max(x1, x0), row + W, bg);
        }
        surface_->present({});
        return true;
    }
    int w_, h_;
    std::vector<std::uint32_t> px_;
    hal::RenderSurface* surface_ = nullptr;
};

GuiHost::GuiHost(edit::CommandBus& bus, EngineHost* engine, std::string atlasDir, std::filesystem::path settingsFile,
                 AppContext context)
    : bus_(bus), engine_(engine), atlasDir_(std::move(atlasDir)), settings_(std::move(settingsFile)),
      context_(context), values_(bus, &pattern_)
{
    context_.bus = &bus;
    context_.engine = engine;
    context_.settings = &settings_;
    values_.setFallback(&router_.values()); // the areas' keys (UiRouter::addValues), then the UTILITY settings
    router_.setValuesFallback(&settings_);
    gui::screens::registerAll(screens_, bodies_);
    gui::screens::registerPopups(popups_);
    gui::ShellConfig cfg;
    cfg.popups = &popups_;
    cfg.screens = &screens_;
    cfg.bodies = &bodies_;
    cfg.values = &values_;
    cfg.measure = [this](gui::TextStyleId s, std::string_view t) {
        // Canvas lpx: the atlas measures surface pixels at its scale. Before the atlas exists: a rough width.
        return atlas_.loaded() ? atlas_.measure(s, t) / atlas_.scale() : 9.0f * static_cast<float>(t.size());
    };
    cfg.log = [](const std::string& line) { APP_LOG_DEBUG("gui", "%s", line.c_str()); };
    cfg.commands = [this](const gui::UiCommand& c) {
        if (router_.command(c))
            return true;
        if (! router_.hasCommand(c.id))
            APP_LOG_INFO("gui", "command %.*s (%d, %d, %d): not implemented yet", static_cast<int>(c.id.size()),
                         c.id.data(), c.a, c.b, c.c);
        return false;
    };
    cfg.views = [this](std::string_view name) { return router_.view(name); };
    shell_ = std::make_unique<gui::Shell>(std::move(cfg));
    context_.host = shell_.get();
    registerAreas(router_, context_);
}

GuiHost::~GuiHost() = default;

void GuiHost::control(const hal::ControlEvent& e, double nowMs)
{
    using Kind = hal::ControlEvent::Kind;
    if (engine_ != nullptr)
    {
        auto& b = engine_->bridge();
        if (hal::isPad(e.control) && (e.kind == Kind::Press || e.kind == Kind::Release))
        {
            // Default pad mode (home.md): pad n plays track n of the current scene.
            engine::notes::LiveNote n;
            n.pad = static_cast<std::int8_t>(hal::indexOf(e.control) - 1);
            n.track = static_cast<std::uint8_t>(n.pad);
            n.velocity = e.kind == Kind::Press ? static_cast<std::uint8_t>(std::clamp<int>(e.value, 1, 127)) : 0;
            b.postNote(n);
        }
        else if (e.kind == Kind::Press && e.control == hal::Control::Play)
            b.transport(engine_->feed().playing ? engine::TransportCmd::Pause : engine::TransportCmd::Play);
        else if (e.kind == Kind::Press && e.control == hal::Control::Stop)
            b.transport(engine::TransportCmd::Stop);
    }
    shell_->dispatch(e, nowMs);
}

void GuiHost::touch(const hal::TouchEvent& t, double nowMs)
{
    hal::ControlEvent e;
    e.kind = hal::ControlEvent::Kind::Touch;
    e.control = hal::Control::Screen;
    e.value = t.kind == hal::TouchEvent::Kind::Down ? gui::touch::kDown
              : t.kind == hal::TouchEvent::Kind::Move ? gui::touch::kDrag
                                                      : gui::touch::kUp;
    e.x = static_cast<std::int16_t>(t.x);
    e.y = static_cast<std::int16_t>(t.y);
    e.timeNs = t.timeNs;
    e.source = hal::kSourceVirtual;
    shell_->dispatch(e, nowMs);
}

bool GuiHost::ensureRenderer(hal::RenderSurface& surface, std::string& error)
{
    if (renderer_ && surface.size() == surfaceSize_)
        return true;
    surfaceSize_ = surface.size();
    // The largest canvas scale with an offline atlas that fits the surface.
    const float scale = surfaceSize_.width >= 1280 && surfaceSize_.height >= 768 ? 1.0f : 0.625f;
    if (! atlas_.loaded() || atlas_.scale() != scale)
        if (! atlas_.loadFrom(atlasDir_, scale, error))
            return false;
    canvasW_ = static_cast<int>(1280 * scale + 0.5f); // lint-ok: the canvas size
    canvasH_ = static_cast<int>(768 * scale + 0.5f);  // lint-ok: the canvas size
    if (surface.backend() == hal::RenderBackend::Gles2)
    {
        presenter_ = nullptr;
        renderer_ = gui::makeGlesRenderer(surface, atlas_, error);
        if (! renderer_)
            return false;
        APP_LOG_INFO("gui", "%s", renderer_->describe().c_str());
        return true;
    }
    auto presenter = std::make_unique<Presenter>(canvasW_, canvasH_);
    presenter_ = presenter.get();
    renderer_ = gui::makeCpuRenderer(gui::makeSoftRasterizer(atlas_), std::move(presenter), &atlas_);
    if (! renderer_)
    {
        error = "no software renderer";
        return false;
    }
    renderer_->setDamageTracking(false); // the window copy is full anyway; skipping idle frames saves the CPU
    APP_LOG_INFO("gui", "canvas %d x %d (atlas %.3f) in a %d x %d surface", canvasW_, canvasH_,
                 static_cast<double>(scale), surfaceSize_.width, surfaceSize_.height);
    return true;
}

bool GuiHost::frame(hal::RenderSurface& surface, double nowMs)
{
    auto& state = shell_->state();
    engine::UiFeed feed {};
    const bool live = engine_ != nullptr;
    if (live)
    {
        engine_->collect();
        feed = engine_->feed();
        supplyFeeds(shell_->feeds(), feed);
    }
    fillUiState(state, bus_.project(), live ? &feed : nullptr);
    pattern_ = state.pattern - 1;
    router_.frame(nowMs);
    const bool moving = live && feed.playing;
    if (! shell_->dirty(nowMs) && ! moving && drawn_ > 0)
        return false;
    std::string error;
    if (! ensureRenderer(surface, error))
    {
        if (! atlasFailed_)
            APP_LOG_ERROR("gui", "renderer: %s", error.c_str());
        atlasFailed_ = true;
        return false;
    }
    dl_.clear();
    shell_->frame(dl_, nowMs);
    if (presenter_ != nullptr)
        presenter_->setSurface(&surface);
    gui::FrameTiming timing;
    renderer_->render(dl_, timing);
    ++drawn_;
    return true;
}

bool GuiHost::writeScreenshot(const std::string& path) const // rt-ok: message thread, on request
{
    if (! renderer_ || drawn_ == 0)
        return false;
    // Soft: the canvas; GLES2: the whole surface, read back from the GPU.
    std::vector<std::uint32_t> gpu;
    int w = canvasW_, h = canvasH_;
    const std::vector<std::uint32_t>* px = nullptr;
    if (presenter_ != nullptr)
        px = &presenter_->canvas();
    else
    {
        if (! renderer_->readPixels(gpu))
            return false;
        w = renderer_->width();
        h = renderer_->height();
        px = &gpu;
    }
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (f == nullptr)
        return false;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    std::vector<unsigned char> row(static_cast<std::size_t>(w) * 3);
    bool ok = true;
    for (int y = 0; y < h && ok; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const std::uint32_t c = (*px)[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
            row[static_cast<std::size_t>(x) * 3 + 0] = static_cast<unsigned char>(c >> 16);
            row[static_cast<std::size_t>(x) * 3 + 1] = static_cast<unsigned char>(c >> 8);
            row[static_cast<std::size_t>(x) * 3 + 2] = static_cast<unsigned char>(c);
        }
        ok = std::fwrite(row.data(), 1, row.size(), f) == row.size();
    }
    return std::fclose(f) == 0 && ok;
}
} // namespace app
