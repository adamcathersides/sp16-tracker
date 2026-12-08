// The Frame area's views and commands (app/views/Areas.h): MIXER (bus FX names, the bus page), ANALOG FILTER (afs.*),
// edit.undo / redo and the scene follow-up (fork, P4: ARRANGER / SCENE MANAGER went),
// BPM/QUANTIZE; PROJECT (app/views/frame/ProjectViews.cpp) and RENDER AUDIO (app/views/frame/RenderViews.cpp). The
// edits are domain:: operations through the CommandBus; this file only translates UiCommand ↔ domain and fills views.
#include "app/AudioHost.h"
#include "app/EngineHost.h"
#include "app/MidiHost.h"
#include "app/SettingsValues.h"
#include "app/UiRouter.h"
#include "app/views/Areas.h"
#include "app/views/frame/FrameParts.h"
#include "domain/FrameOps.h"
#include "domain/InputBpm.h"
#include "domain/SceneOps.h"
#include "edit/CommandBus.h"
#include "edit/Commands.h"
#include "engine/scene/SceneImage.h"
#include "gui/core/TouchStripView.h"
#include "gui/core/UiState.h"
#include "gui/screens/bpmquantize/BpmQuantizeView.h"
#include "gui/screens/mixer/Afs.h"
#include "gui/screens/mixer/MixerView.h"
#include "model/Project.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace app
{
namespace
{
namespace sc = domain::scenes;
using gui::UiCommand;
using SwitchMsg = engine::bridge::SwitchMsg;
using SwitchOp = engine::bridge::SwitchOp;

std::size_t at(int i) noexcept { return static_cast<std::size_t>(i); }

// The ANALOG FILTER SLOT's keys (gui/screens/mixer/Afs.h) and the unit's filter board. ACTIVE, INSERT TRACK and INSERT
// ORDER are the model's analog filter send of the current scene (domain::frame::afsOf; the engine reads them from the
// scene images: engine::scene::afsConfigOf). DRIVE and HP CUTOFF follow the panel's pots (kept for the session, as on
// the reference: the pots are the values): DRIVE goes to the engine, HP CUTOFF to the board's DAC. afs.ping asks the
// engine to measure the loop; afs.latency is its last result. frame(): the board's filter select (on the send /
// return loop, whatever ACTIVE: the engine sends MASTER or a track round it), its limiter (on, as the stock firmware
// sets it at start) and the HP CUTOFF CV; on a computer, the interface pairs of AFS SEND / AFS RETURN (UTILITY ›
// OUTPUT CHANNEL MAP).
class AfsValues final : public gui::ParamSource
{
public:
    explicit AfsValues(AppContext& c) noexcept : c_(c) {}
    const gui::ColumnSpec* spec(std::string_view key) const override { return gui::screens::afsColumn(key); }
    float get(std::string_view key, std::uint16_t) const override
    {
        const auto& a = domain::frame::afsOf(c_.bus->project(), scene());
        const auto cfg = engine::scene::afsConfigOf(a);
        if (key == "afs.active")
            return a.enabled ? 1.0f : 0.0f;
        if (key == "afs.insertTrack")
            return static_cast<float>(cfg.track + 1);
        if (key == "afs.insertOrder")
            return cfg.postFx ? 1.0f : 0.0f;
        if (key == "afs.processor")
            return 0.0f; // EXTERNAL: the analog filter itself (no digital model)
        if (key == "afs.latency")
            return c_.engine != nullptr ? static_cast<float>(c_.engine->feed().afsLatency) : 0.0f;
        if (key == "afs.loop") // 1 = the send and the return are there
            return c_.engine != nullptr && c_.engine->feed().afsLoop ? 1.0f : 0.0f;
        if (const auto it = memory_.find(key); it != memory_.end())
            return it->second;
        const auto* p = gui::screens::afsParam(key);
        return p != nullptr ? p->defaultValue : 0.0f;
    }
    void set(std::string_view key, std::uint16_t, float value) override
    {
        const auto* p = gui::screens::afsParam(key);
        if (p == nullptr)
            return;
        value = std::clamp(value, p->column.minValue, p->column.maxValue);
        const int v = static_cast<int>(value + 0.5f);
        if (key == "afs.ping")
        {
            if (c_.engine != nullptr)
                c_.engine->bridge().control(engine::bridge::ControlId::AfsPing, 0.0f);
            memory_[std::string(key)] = value;
            return;
        }
        if (key == "afs.latency" || key == "afs.processor" || key == "afs.loop")
            return; // a measurement / a fact, not a setting
        if (key == "afs.drive" || key == "afs.hpCutoff")
        {
            memory_[std::string(key)] = value;
            if (key == "afs.drive" && c_.engine != nullptr)
                c_.engine->bridge().control(engine::bridge::ControlId::AfsDrive, static_cast<float>(v));
            return;
        }
        auto a = domain::frame::afsOf(c_.bus->project(), scene());
        const auto cfg = engine::scene::afsConfigOf(a);
        const auto order = [&a](bool post) {
            a.routeMode = post ? model::AfsRouteMode::Post : model::AfsRouteMode::Pre;
            a.sendMode = post ? 1 : 0; // the stock send mode (PreFx / PostFx) says the same
        };
        if (key == "afs.active")
        {
            a.enabled = v != 0;
            if (a.enabled && a.routeMode == model::AfsRouteMode::Off)
                a.routeMode = a.sendTrack < 0 ? model::AfsRouteMode::Master
                                              : (cfg.postFx ? model::AfsRouteMode::Post : model::AfsRouteMode::Pre);
        }
        else if (key == "afs.insertTrack")
        {
            a.sendTrack = v - 1;
            if (v == 0)
                a.routeMode = model::AfsRouteMode::Master;
            else
                order(cfg.postFx);
        }
        else if (key == "afs.insertOrder")
        {
            if (cfg.track < 0)
                return; // MASTER has no order (the row is greyed)
            order(v != 0);
        }
        else
            return; // LP CUTOFF / RESONANCE: analog pots only, nothing reads them
        c_.bus->execute(domain::frame::setAfs(c_.bus->project(), scene(), a));
    }

    // Every UI frame: the board and the computer's loop pairs follow.
    void frame()
    {
        if (c_.engine == nullptr)
            return;
        if (auto* board = c_.analogLoop)
        {
            if (! limiterSet_)
            {
                board->selectLoop();
                board->setLimiter(true);
                limiterSet_ = true;
            }
            board->setHighpassCv(static_cast<std::uint16_t>(std::lround(get("afs.hpCutoff", 0))));
        }
        else if (c_.settings != nullptr && c_.audio != nullptr) // the desktop's AFS SEND / AFS RETURN pairs
            c_.audio->setLoopPairs(static_cast<int>(std::lround(c_.settings->get("audio.out.afsSend", 0))),
                                   static_cast<int>(std::lround(c_.settings->get("audio.in.afsReturn", 0))));
    }

private:
    int scene() const
    {
        const auto* st = c_.state();
        return st != nullptr ? (st->scene - 1) & (core::kScenes - 1) : c_.bus->project().settings.currentScene;
    }
    AppContext& c_;
    std::map<std::string, float, std::less<>> memory_;
    bool limiterSet_ = false;
};

struct FrameState
{
    explicit FrameState(AppContext& c) : ctx(c), afs(c) {}
    AppContext& ctx;

    std::uint64_t seenBlocks = 0;
    int requestedScene = -1, requestedPattern = -1; // a switch posted to the engine, not yet seen in its feed
    edit::Subscription opened;

    gui::screens::MixerView mixer;
    int busPage = 0;
    gui::screens::BpmQuantizeView bpm;
    std::unique_ptr<domain::InputBpm> inputBpm; // AUDIO INPUT BPM: made on the panel's first read
    double nowMs = 0;                           // the last UI frame's time
    int rememberedQuantize = domain::frame::kRecordQuantizeDefault;
    AfsValues afs;

    const model::Project& project() const { return ctx.bus->project(); }
    bool run(std::unique_ptr<edit::Command> c) { return ctx.bus->execute(std::move(c)); } // false: none, or refused
    // The current scene / pattern (0-based): the UI's (which follows the engine), else the model's.
    std::pair<int, int> current() const
    {
        if (const auto* st = ctx.state())
            return {(st->scene - 1) & (core::kScenes - 1), (st->pattern - 1) & (core::kPatterns - 1)};
        return {project().settings.currentScene, project().settings.currentPattern};
    }
    bool playing() const { return ctx.engine != nullptr && ctx.engine->feed().playing; }

    // Once per frame: the model's selection follows the switches the engine made (queued ones, the arranger's).
    void follow()
    {
        if (ctx.engine == nullptr)
            return;
        const auto feed = ctx.engine->feed();
        if (feed.blocks == seenBlocks)
            return; // the engine is not running: nothing new
        seenBlocks = feed.blocks;
        if (requestedScene >= 0)
        {
            if (feed.scene != requestedScene || feed.pattern != requestedPattern)
            {
                if (feed.playing || feed.pendingScene >= 0)
                    return; // still on its way
            }
            requestedScene = requestedPattern = -1;
        }
        run(sc::setCurrent(project(), feed.scene, feed.pattern));
    }
    // A project was opened: the engine starts from its saved selection.
    void opened_(const edit::ChangeSet& changes)
    {
        if (changes.touches(edit::Structure::Project))
            selectSaved();
    }
    void selectSaved()
    {
        if (ctx.engine == nullptr || playing())
            return;
        const auto& s = project().settings;
        SwitchMsg m;
        m.op = SwitchOp::Request;
        m.scene = static_cast<std::uint8_t>(s.currentScene & (core::kScenes - 1));
        m.pattern = static_cast<std::uint8_t>(s.currentPattern & (core::kPatterns - 1));
        if (ctx.engine->bridge().post(m))
        {
            requestedScene = m.scene;
            requestedPattern = m.pattern;
        }
    }

    // ---- views

    const gui::screens::MixerView* mixerView()
    {
        const auto& scene = project().scenes[at(current().first)];
        mixer.sendFx = domain::frame::effectName(scene.sendFx.type);
        mixer.masterFx = domain::frame::effectName(scene.masterFx.type);
        mixer.busPage = busPage;
        return &mixer;
    }

    const gui::screens::BpmQuantizeView* bpmView()
    {
        bpm.recordQuantize = domain::frame::recordQuantizeIndex(project().settings.padQuantize, rememberedQuantize);
        if (! inputBpm)
            inputBpm = std::make_unique<domain::InputBpm>(ctx.engine != nullptr ? &ctx.engine->engine() : nullptr);
        inputBpm->poll(nowMs);
        const auto reading = inputBpm->reading();
        bpm.audioValid = reading.valid;
        bpm.audioBpm = static_cast<float>(reading.bpm);
        bpm.audioSync = ctx.midi != nullptr && ctx.midi->audioSync().running();
        if (bpm.audioSync)
        {
            const auto st = ctx.midi->audioSync().status();
            bpm.syncState = static_cast<int>(st.state);
            bpm.syncBpm = st.bpm;
            bpm.barMarked = st.bar;
        }
        return &bpm;
    }
};

// The scene follow-up (the model's selection follows the engine) and undo / redo. Fork, P4: the ARRANGER and SCENE
// MANAGER views and their arranger.* / scene.* / pattern.* / steps.* / track.* edits went with the screens.
void registerFrameCore(UiRouter& r, const std::shared_ptr<FrameState>& s)
{
    r.addFrame([s](double now) {
        s->nowMs = now;
        if (s->inputBpm)
            s->inputBpm->idle(now); // the panel closed: the tap goes off
        s->follow();
    });
    s->selectSaved(); // the project opened before the GUI (resume)
    s->opened = s->ctx.bus->subscribe([w = std::weak_ptr<FrameState>(s)](const edit::ChangeSet& c) {
        if (auto st = w.lock())
            st->opened_(c);
    });

    r.addCommand("edit.undo", [s](const UiCommand&) { return s->ctx.bus->undo(); });
    r.addCommand("edit.redo", [s](const UiCommand&) { return s->ctx.bus->redo(); });
}

void registerMixerAndTransport(UiRouter& r, const std::shared_ptr<FrameState>& s)
{
    r.addView("mixer", [s] { return static_cast<const void*>(s->mixerView()); });
    r.addCommand("mixer.busPage", [s](const UiCommand& c) {
        s->busPage = c.a != 0 ? 1 : 0;
        return true;
    });
    r.addValues("afs.", &s->afs);
    r.addFrame([s](double) { s->afs.frame(); });

    r.addView("bpmQuantize", [s] { return static_cast<const void*>(s->bpmView()); });
    r.addCommand("seq.recordQuantize", [s](const UiCommand& c) {
        if (c.a < 0 || c.a >= domain::frame::kRecordQuantizeCount)
            return false;
        s->rememberedQuantize = c.a;
        const auto unit = domain::frame::recordQuantizeUnit(c.a);
        if (s->project().settings.padQuantize != unit)
            s->ctx.bus->execute(std::make_unique<edit::SetParam>(params::ParamId::ProjectPadQuantize,
                                                                 core::Scope::project(), static_cast<double>(unit)));
        return true;
    });
    r.addCommand("transport.metronome", [s](const UiCommand& c) {
        s->bpm.metronome = c.a != 0;
        if (s->ctx.engine != nullptr)
            s->ctx.engine->bridge().control(engine::bridge::ControlId::Metronome, 0.0f, s->bpm.metronome);
        return true;
    });
    r.addCommand("sync.beatOne", [s](const UiCommand&) { // AUDIO IN sync: the beat heard now is beat 1
        if (s->ctx.midi == nullptr || ! s->ctx.midi->audioSync().running())
            return false;
        s->ctx.midi->audioSync().markDownbeat();
        return true;
    });
    r.addCommand("transport.nudge", [s](const UiCommand& c) {
        if (s->ctx.engine == nullptr)
            return false;
        return s->ctx.engine->bridge().control(engine::bridge::ControlId::Nudge,
                                               static_cast<float>(std::clamp(c.a, -1, 1)));
    });
}
} // namespace

namespace
{
// The screens that take the touch strip from the ribbon while their STRIP is on, in the engine's order
// (EngineBridge, ControlId::RibbonStrip): the first one on has it. `also`: a second switch it needs (XFADER ON).
struct StripTaker
{
    std::string_view label, key, also;
};
constexpr StripTaker kStripTakers[] = {{"XFADER", "xf.strip", "xf.enabled"}, {"XY FX", "xy.strip", {}}};
static_assert(std::size(kStripTakers) <= gui::TouchStripView::kMaxOwners);

// View "touchStrip": the takers whose STRIP is on (the status row's STRIP chips).
void registerTouchStrip(UiRouter& router)
{
    auto view = std::make_shared<gui::TouchStripView>();
    router.addView(gui::kTouchStripView, [view, &router] {
        auto& values = router.values();
        const auto on = [&values](std::string_view key) {
            return key.empty() || (values.spec(key) != nullptr && values.get(key, 0) >= 0.5f);
        };
        view->count = 0;
        for (const auto& t : kStripTakers)
            if (values.spec(t.key) != nullptr && on(t.key) && on(t.also))
                view->owners[static_cast<std::size_t>(view->count++)] = t.label;
        return static_cast<const void*>(view.get());
    });
}
} // namespace

void registerFrameArea(UiRouter& router, AppContext& context)
{
    if (context.bus == nullptr)
        return;
    auto state = std::make_shared<FrameState>(context);
    registerFrameCore(router, state);
    registerMixerAndTransport(router, state);
    frame::registerProjectViews(router, context);
    frame::registerRenderViews(router, context);
    frame::registerXfaderViews(router, context);
    frame::registerXyFxViews(router, context);
    registerTouchStrip(router);
}
} // namespace app
