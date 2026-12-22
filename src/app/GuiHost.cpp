#include "app/GuiHost.h"

#include "app/web/WebServer.h"
#include "app/SettingsValues.h"

#include "app/EngineHost.h"
#include "app/PowerHost.h"
#include "app/SurfaceHost.h"
#include "engine/EngineEvent.h"
#include "app/UiSync.h"
#include "app/views/Areas.h"
#include "deck/base/Log.h"
#include "deck/boards/sp16/Controls.h"
#include "deck/hal/Platform.h"
#include "deck/render/GlesRenderer.h"
#include "domain/TrackerEdits.h"
#include "edit/CommandBus.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/notes/NoteRouter.h"
#include "gui/EmbeddedAtlas.h"
#include "gui/core/Touch.h"
#include "gui/popups/InputSourcesView.h"
#include "gui/screens/Screens.h"
#include "gui/widgets/Logo.h"
#include "deck/os/Time.h"
#include "surface/LampRules.h"

#include <algorithm>
#include <cmath>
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
      context_(context), values_(bus)
{
    context_.bus = &bus;
    context_.engine = engine;
    if (context_.settings == nullptr) // the application's (shared with its subsystems), else the GUI's own
        context_.settings = &settings_;
    context_.settings->attachProject(&bus);
    values_.setFallback(&router_.values()); // the areas' keys (UiRouter::addValues), then the UTILITY settings
    router_.setValuesFallback(context_.settings);
    // P1 one pool: PLAYBACK / AMP ENVELOPE edit the selected pool instrument (tracker.currentInstrument).
    values_.setInstrument([s = context_.settings]() { return static_cast<int>(s->get("tracker.currentInstrument", 0)); });
    // DESIGN-v2 §2b: the LFO page from the INSTRUMENT MENU edits that instrument's LFO.
    values_.setMenuInstrument([this]() { return shell_ ? shell_->state().fxInstrument : -1; });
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
    cfg.log = [](const std::string& line) { DECK_LOG_DEBUG("gui", "%s", line.c_str()); };
    cfg.commands = [this](const gui::UiCommand& c) {
        if (router_.command(c))
            return true;
        if (! router_.hasCommand(c.id))
            DECK_LOG_INFO("gui", "command %.*s (%d, %d, %d): not implemented yet", static_cast<int>(c.id.size()),
                         c.id.data(), c.a, c.b, c.c);
        return false;
    };
    cfg.views = [this](std::string_view name) { return router_.view(name); };
    shell_ = std::make_unique<gui::Shell>(std::move(cfg));
    context_.host = shell_.get();
    surface_ = std::make_unique<SurfaceHost>(*shell_, bus, engine, context_.settings, context_.platform);
    registerAreas(router_, context_);
    // Fork 0.10.0: MEASURE's result (the engine's MidiLatency, popped with the other engine events) goes to the
    // tracker part: SEND EARLY, the MIDI page's LATENCY line, a toast.
    surface_->engineEvent = [this](const engine::EngineEvent& e)
    {
        if (e.kind == engine::EngineEvent::Kind::MidiLatency)
            router_.command({"trk.latency", e.instrument, e.hits, e.tenthsMs});
    };
    shell_->open("track.tracker"); // fork, tracker-first: the tracker is home (P4: the only mode)
}

GuiHost::~GuiHost() = default;

bool GuiHost::admit(const hal::ControlEvent& e, double nowMs)
{
    if (context_.power == nullptr)
        return true;
    using K = hal::ControlEvent::Kind;
    if (e.kind == K::Touch)
    {
        if (e.value == gui::touch::kDown)
        {
            swallowTouch_ = ! context_.power->operation(nowMs);
            return ! swallowTouch_;
        }
        if (swallowTouch_) // the rest of the touch that woke the screen
        {
            if (e.value == gui::touch::kUp)
                swallowTouch_ = false;
            return false;
        }
        return true;
    }
    if (e.kind == K::Release)
    {
        if (e.control == swallowControl_)
        {
            swallowControl_ = hal::kNoControl;
            return false; // the release of the press that woke the screen
        }
        return true;
    }
    if (e.kind == K::Pressure)
        return e.control != swallowControl_;
    if (! context_.power->operation(nowMs))
    {
        if (e.kind == K::Press)
            swallowControl_ = e.control;
        return false; // the operation that ends the screen saver does nothing else (manual p.43)
    }
    return true;
}

void GuiHost::setSplash(double ms, std::string version)
{
    splashMs_ = std::max(0.0, ms);
    splashEndMs_ = -1;
    splashVersion_ = std::move(version);
}

void GuiHost::endSplashSoon(double nowMs) noexcept
{
    constexpr double kFadeMs = 150;
    if (splashOn_)
        splashEndMs_ = std::min(splashEndMs_, nowMs + kFadeMs);
}

void GuiHost::control(const hal::ControlEvent& e, double nowMs)
{
    endSplashSoon(nowMs);
    if (! admit(e, nowMs))
        return;
    surface_->control(e, nowMs); // the physical UI decides what reaches the engine and the shell
}

void GuiHost::touch(const hal::TouchEvent& t, double nowMs)
{
    endSplashSoon(nowMs);
    hal::ControlEvent e;
    e.kind = hal::ControlEvent::Kind::Touch;
    e.control = sp16::Control::Screen;
    e.value = t.kind == hal::TouchEvent::Kind::Down ? gui::touch::kDown
              : t.kind == hal::TouchEvent::Kind::Move ? gui::touch::kDrag
                                                      : gui::touch::kUp;
    e.x = static_cast<std::int16_t>(t.x);
    e.y = static_cast<std::int16_t>(t.y);
    e.timeNs = t.timeNs;
    e.source = hal::kSourceVirtual;
    if (! admit(e, nowMs))
        return;
    shell_->dispatch(e, nowMs);
}

bool GuiHost::ensureRenderer(hal::RenderSurface& surface, std::string& error)
{
    if (renderer_ && surface.size() == surfaceSize_)
        return true;
    surfaceSize_ = surface.size();
    // The largest canvas scale with an offline atlas that fits the surface.
    const float scale = surfaceSize_.width >= 1280 && surfaceSize_.height >= 768 ? 1.0f : 0.625f;
    gui::registerEmbeddedAtlas(); // the atlases inside the program (the unit: 0.625; the desktop: 0.625 + 1.0)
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
        DECK_LOG_INFO("gui", "%s", renderer_->describe().c_str());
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
    DECK_LOG_INFO("gui", "canvas %d x %d (atlas %.3f) in a %d x %d surface", canvasW_, canvasH_,
                 static_cast<double>(scale), surfaceSize_.width, surfaceSize_.height);
    return true;
}

void GuiHost::syncPadInstruments(bool trackerMode, int current)
{
    if (engine_ == nullptr)
        return;
    const auto& p = bus_.project();
    const auto& kit = p.song.kit;
    using engine::notes::NoteRouter;
    for (int i = 0; i < static_cast<int>(padSent_.size()); ++i)
    {
        int want = -1; // step mode: the tracks' own sounds
        if (i == NoteRouter::kSliceArea) // SLICE pads: the selected instrument's AREA (SET SLICE)
            want = trackerMode && current >= 0 && current < static_cast<int>(p.instruments.size())
                       ? std::max(0, p.instruments[static_cast<std::size_t>(current)].slices.windowOffset)
                       : 0;
        else if (trackerMode)
        {
            if (i == NoteRouter::kKeysInstrument)
                want = current; // KEYS: the selected instrument
            else
                want = i < static_cast<int>(kit.size()) && kit[static_cast<std::size_t>(i)] >= 0
                           ? kit[static_cast<std::size_t>(i)]
                           : i; // KIT: pad n plays slot n unless the kit says otherwise
        }
        auto& sent = padSent_[static_cast<std::size_t>(i)];
        if (sent != want && engine_->bridge().control(engine::bridge::ControlId::PadInstrument, static_cast<float>(want),
                                                      false, i))
            sent = want;
    }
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
        // Fork (TRACKER scopes, setting tracker.scope): the engine fills them only while TRACKER shows them.
        const bool scopes = context_.settings != nullptr && context_.settings->get("tracker.scope", 0) >= 0.5f &&
                            shell_->current().id == "track.tracker";
        engine_->engine().setScopes(scopes);
        auto& feeds = shell_->feeds();
        if (scopes)
        {
            const auto s = engine_->engine().trackScopes();
            static_assert(gui::ScopeSnapshot::kPoints == engine::TrackScopes::kPoints);
            for (std::size_t t = 0; t < s.wave.size(); ++t)
                feeds.scopesToFill().wave[t] = s.wave[t];
            feeds.setScopesLive(s.serial != 0);
        }
        else
            feeds.setScopesLive(false);
    }
    fillUiState(state, bus_.project(), live ? &feed : nullptr);
    // P2 POOL: the context bar's INSTRUMENT chip (the selected slot, its label).
    if (context_.settings != nullptr)
    {
        const int slot = std::max(0, static_cast<int>(context_.settings->get("tracker.currentInstrument", 0)));
        const auto& list = bus_.project().instruments;
        state.pool = slot;
        state.poolName.set(domain::trackerInstrumentLabel(bus_.project(), slot));
        state.poolPlugin = slot < static_cast<int>(list.size()) && list[static_cast<std::size_t>(slot)].isPlugin();
        state.poolMidi = slot < static_cast<int>(list.size()) && list[static_cast<std::size_t>(slot)].isMidi(); // 0.10.0
        // P4: the STEP / BAR lamps show the pool on every screen; TRACKER and JAM publish their own state.
        const auto id = shell_->current().id;
        if (id != "track.tracker" && id != "track.jam")
        {
            constexpr int kSlots = 64;
            std::uint64_t loaded = 0, plugins = 0, midi = 0;
            for (int i = 0; i < kSlots && i < static_cast<int>(list.size()); ++i)
                if (const auto& ins = list[static_cast<std::size_t>(i)]; ins.used())
                {
                    loaded |= std::uint64_t {1} << i;
                    if (ins.isPlugin())
                        plugins |= std::uint64_t {1} << i;
                    if (ins.isMidi())
                        midi |= std::uint64_t {1} << i; // 0.10.0: green
                }
            state.screenStepPage = std::clamp(static_cast<int>(context_.settings->get("tracker.slotPage", 0)), 0, 3);
            state.screenStepSelected = slot < kSlots ? slot : -1;
            state.screenStepLoaded = loaded;
            state.screenStepPlugins = plugins;
            state.screenStepMidi = midi;
            state.screenStepQueued = -1;
        }
    }
    else
        state.pool = -1;
    if (context_.settings != nullptr)
        syncSongPlace(state, bus_.project(), live ? &feed : nullptr, *context_.settings);
    syncPadInstruments(state.pool >= 0, state.pool);
    // WEB DISPLAY's input (0.2.0): touches go to the screen, keys / pads / knobs as the panel's would.
    bool webInput = false;
    if (web_ != nullptr)
        for (const auto& in : web_->takeInput())
        {
            webInput = true;
            if (in.kind == web::WebInput::Kind::Key || in.kind == web::WebInput::Kind::ReleaseKeys)
            {
                webEvents_.clear();
                const auto t = base::os::monotonicNs();
                if (in.kind == web::WebInput::Kind::ReleaseKeys)
                    webKeys_.releaseAll(t, webEvents_);
                else if (in.code == 0)
                    webKeys_.modifiers(in.mods, t, webEvents_);
                else
                    webKeys_.key(in.code, in.mods, in.down, in.repeat, t, webEvents_);
                for (const auto& e : webEvents_)
                    control(e, nowMs);
                continue;
            }
            if (in.kind == web::WebInput::Kind::Touch)
            {
                hal::TouchEvent t;
                t.kind = in.touch == 'd' ? hal::TouchEvent::Kind::Down : in.touch == 'm' ? hal::TouchEvent::Kind::Move
                                                                                     : hal::TouchEvent::Kind::Up;
                t.x = static_cast<int>(std::lround(static_cast<float>(in.x) / gui::touch::kToCanvas));
                t.y = static_cast<int>(std::lround(static_cast<float>(in.y) / gui::touch::kToCanvas));
                t.timeNs = base::os::monotonicNs();
                touch(t, nowMs);
            }
            else
            {
                auto e = in.control;
                e.timeNs = base::os::monotonicNs();
                control(e, nowMs);
            }
        }
    const bool input = surface_->frame(nowMs, live ? &feed : nullptr) || webInput;
    router_.frame(nowMs);
    if (context_.power != nullptr)
        context_.power->frame(nowMs, live ? &feed : nullptr);
    // SCREEN SAVER: one dark frame, then nothing until an operation wakes the screen (redrawn in full).
    const bool blank = context_.power != nullptr && context_.power->dimmed();
    if (blank && blanked_)
        return false;
    const bool unblank = ! blank && blanked_;
    const bool moving = live && feed.playing;
    const bool webWants = web_ != nullptr && web_->takeFrameRequest(); // a browser just connected
    // The start-up splash: from the first frame for splashMs_, the last 300 ms fading out.
    if (splashMs_ > 0 && splashEndMs_ < 0)
        splashEndMs_ = nowMs + splashMs_;
    const bool splash = splashMs_ > 0 && nowMs < splashEndMs_;
    const bool splashGone = splashOn_ && ! splash; // one full frame to take it off
    if (splashMs_ > 0 && ! splash)
        splashMs_ = 0;
    if (! blank && ! unblank && ! shell_->dirty(nowMs) && ! moving && ! input && ! webWants && ! splash &&
        ! splashGone && drawn_ > 0)
        return false;
    std::string error;
    if (! ensureRenderer(surface, error))
    {
        if (! atlasFailed_)
            DECK_LOG_ERROR("gui", "renderer: %s", error.c_str());
        atlasFailed_ = true;
        return false;
    }
    dl_.clear();
    if (blank)
        dl_.fill({0, 0, 1280, 768}, 0xFF000000u); // lint-ok: the canvas
    else
        shell_->frame(dl_, nowMs);
    if (splash && ! blank)
    {
        constexpr double kFadeMs = 300;
        gui::logo::drawSplash(dl_, splashVersion_,
                              static_cast<float>(std::clamp((splashEndMs_ - nowMs) / kFadeMs, 0.0, 1.0)));
    }
    splashOn_ = splash && ! blank;
    if (web_ != nullptr) // 0.7.0: stamped with the engine frame being heard now (the browser audio's sync)
        web_->publish(dl_, live ? static_cast<std::int64_t>(feed.blocks) * engine::kBlockFrames - feed.leadFrames : -1);
    if (unblank || splashGone)
        renderer_->invalidate();
    blanked_ = blank;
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
void GuiHost::setWebDisplay(web::WebServer* w)
{
    web_ = w;
    // The browser's keys go through the same key map as a keyboard on the unit / desktop, with the user's KEYBOARD MAP.
    auto* bindings = context_.platform != nullptr ? context_.platform->keyBindings() : nullptr;
    webKeys_.setResolver(dynamic_cast<sp16::keyboard::KeyResolver*>(bindings));
    if (w == nullptr)
    {
        surface_->setLampSink(nullptr);
        return;
    }
    // The page's panel lights as the unit's (0.2.0): the lamps the page draws, resolved (blink / pulse / level), at most
    // 15 times a second, sent only when they change.
    surface_->setLampSink([this, last = -1e12](const surface::LampFrame& f, double nowMs) mutable {
        if (web_ == nullptr || nowMs - last < 1000.0 / 15.0)
            return;
        last = nowMs;
        std::string text = "L";
        char item[48];
        for (std::size_t i = 0; i < sp16::kControlCount; ++i)
        {
            const auto& info = sp16::kControls[i];
            if (info.lamp == hal::LampKind::None || ! info.reference)
                continue;
            const auto out = surface::resolve(f.lamps[i], nowMs);
            const auto scale = [&](std::uint32_t c) { return (c * out.level + 127) / 255; };
            const std::uint32_t rgb = scale((out.rgb >> 16) & 0xFF) << 16 | scale((out.rgb >> 8) & 0xFF) << 8 | scale(out.rgb & 0xFF);
            std::snprintf(item, sizeof item, " %.*s:%06x", static_cast<int>(info.name.size()), info.name.data(), rgb);
            text += item;
        }
        web_->publishLamps(std::move(text));
    });
}
} // namespace app

