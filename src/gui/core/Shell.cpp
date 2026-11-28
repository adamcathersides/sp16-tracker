#include "gui/core/Shell.h"

#include "gui/core/Layout.h"
#include "gui/core/Timing.h"
#include "gui/core/Touch.h"
#include "gui/theme/Draw.h"
#include "gui/widgets/Button.h"
#include "gui/widgets/Meter.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

namespace gui
{
namespace
{
namespace tk = ::gui::tokens;
namespace L = layout;
using Kind = hal::ControlEvent::Kind;
using hal::Control;

// Fixed-area targets (UID-305, UI-206/207): the screen ids the screens register.
constexpr std::string_view kMenuTargets[] = {"trackSetting", "mixer", "arranger", "utility"};
constexpr std::string_view kProject = "project", kSceneManager = "sceneManager", kBpmQuantize = "bpmQuantize",
                           kTrackType = "track.type", kUtility = "utility";

// UI-102, UI-403: the screen an extension jump key opens; SHIFT gives the neighbouring fixed-area screen that has no
// key of its own (SHIFT + ext.mixer = ARRANGER, SHIFT + ext.utility = TRACK SETTING). Empty = not a jump key.
std::string_view jumpTarget(Control c, bool shift) noexcept
{
    switch (c)
    {
    case Control::ExtMixer:
        return shift ? kMenuTargets[2] : kMenuTargets[1];
    case Control::ExtUtility:
        return shift ? kMenuTargets[0] : kUtility;
    case Control::ExtProject:
        return kProject;
    default:
        return {};
    }
}

const ScreenRegistry& required(const ScreenRegistry* r)
{
    static const ScreenRegistry empty {};
    return r != nullptr ? *r : empty;
}
const BodyRegistry& required(const BodyRegistry* r)
{
    static const BodyRegistry empty {};
    return r != nullptr ? *r : empty;
}

} // namespace

std::string_view ParamSource::label(std::string_view key, std::uint16_t scope, char* buf, int size) const
{
    const auto* s = spec(key);
    if (s == nullptr || s->kind != ColumnSpec::Kind::Enum || size <= 0)
        return {};
    const int n = s->formatValue(get(key, scope), buf, size);
    return n > 0 ? std::string_view(buf, static_cast<std::size_t>(std::min(n, size - 1))) : std::string_view {};
}

Shell::Shell(ShellConfig cfg)
    : screens_(required(cfg.screens)), bodies_(required(cfg.bodies)), values_(cfg.values),
      measure_(std::move(cfg.measure)), log_(std::move(cfg.log)), commands_(std::move(cfg.commands)), views_(std::move(cfg.views)), nav_(screens_)
{
    nav_.setPresenter(this);
    rail_.reserve(L::railCompactMax);
    slideList_.reserve(2048, 16384);
    state_.tracks[0].hasContent = false;
    enterScreen(0);
}

Shell::~Shell()
{
    // A body may call back into the shell from its destructor (it unbinds its strip override): destroy it first.
    body_.reset();
    meter_.reset();
}

void Shell::log(const char* fmt, ...) const
{
    if (! log_)
        return;
    char line[200];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    log_(line);
}

UiContext Shell::context(const tokens::Palette& p, double nowMs)
{
    return UiContext {p, measure_, nowMs, focus_};
}

// --- navigation ------------------------------------------------------------------------------------------------------
void Shell::enterScreen(double nowMs)
{
    seenChanges_ = nav_.changes();
    if (! nav_.hasCurrent())
        return;
    const auto& s = nav_.current();
    screenSinceMs_ = nowMs;
    screenDirection_ = nav_.lastDirection();
    stripOverride_ = nullptr;
    focus_.screen = s.id;
    focus_.stripBound = false;
    const int remembered = nav_.focusOf(s.id);
    const bool compact = s.rail.size() > L::railMax;
    rail_.clear();
    const auto rects = L::bodyRects(s.body);
    const float railWidth = rects.rail.w > 0 ? rects.rail.w : L::railW;
    for (std::size_t i = 0; i < s.rail.size() && i < L::railCompactMax; ++i)
        rail_.emplace_back(&s.rail[i], static_cast<int>(i), compact, railWidth);
    railOwner_ = nullptr;
    stripOwner_ = nullptr;
    leaveGuard_ = nullptr;
    body_.reset(); // the old body goes before the new one is made (it may unbind what the new one binds)
    const auto make = s.bodyComponent.empty() ? nullptr : bodies_.find(s.bodyComponent);
    body_ = make != nullptr ? make(s, BodyArgs {rects.content, {}, this}) : nullptr;
    railOwner_ = dynamic_cast<RailOwner*>(body_.get());
    stripOwner_ = dynamic_cast<StripOwner*>(body_.get());
    leaveGuard_ = dynamic_cast<LeaveGuard*>(body_.get());
    meter_.reset();
    if (! s.meter.empty())
        meter_ = std::make_unique<Meter>(rects.meter, s.meter, &state_, &feeds_);
    touchOwner_ = TouchOwner::None;
    dragColumn_ = -1;
    state_.bypassMode = false;  // the BYPASS mode ends with its screen (UI-221)
    state_.sceneLocked = false; // the next body says whether SCENE | PATTERN stays greyed
    state_.samplerRec = false;  // … and whether the status-row REC shows the sampler
    // Focus: the remembered one (UI-009), else the body when it has one, else the first rail item (holes skipped).
    int firstItem = -1;
    for (int i = 0; i < static_cast<int>(rail_.size()) && firstItem < 0; ++i)
        firstItem = railFocusable(i) ? i : -1;
    focus_.focused = railFocusable(remembered) ? remembered : (body_ != nullptr ? -1 : firstItem);
    boundSource_ = nullptr;
    resolveStrip();
    changedSinceFrame_ = true;
    char crumb[160];
    int n = 0;
    for (const auto t : nav_.breadcrumb())
        if (n < static_cast<int>(sizeof crumb))
            n += std::snprintf(crumb + n, sizeof crumb - static_cast<std::size_t>(n), "%s%.*s", n ? " > " : "",
                               static_cast<int>(t.size()), t.data());
    log("NAV %.*s (%s)", static_cast<int>(s.id.size()), s.id.data(), n > 0 ? crumb : "");
}

bool Shell::open(std::string_view id)
{
    // A guarded body is asked before a screen change; popups and the current screen pass.
    if (leaveGuard_ != nullptr && nav_.hasCurrent() && id != nav_.current().id && nav_.resolve(id) != nullptr &&
        ! leaveGuard_->mayLeave(id))
        return true;
    nav_.rememberFocus(focus_.focused);
    if (! nav_.open(id))
    {
        log("NAV %.*s not registered", static_cast<int>(id.size()), id.data());
        return false;
    }
    return true;
}

void Shell::back()
{
    if (! popupOpen() && leaveGuard_ != nullptr && ! leaveGuard_->mayLeave({}))
        return;
    if (! popupOpen())
        nav_.rememberFocus(focus_.focused);
    nav_.back();
}

void Shell::home()
{
    if (! popupOpen() && leaveGuard_ != nullptr && nav_.hasCurrent() && nav_.current().id != Navigator::kRoot &&
        ! leaveGuard_->mayLeave(Navigator::kRoot))
        return;
    nav_.rememberFocus(focus_.focused);
    nav_.home();
}

void Shell::selectTrack(int t)
{
    if (t < 1 || t > base::kTracks || t == state_.selectedTrack)
        return;
    state_.selectedTrack = t; // screens follow the selection (UI-205, UI-405)
    changedSinceFrame_ = true;
}

void Shell::bindStrip(const StripSpec* strip)
{
    stripOverride_ = strip;
    focus_.stripBound = strip != nullptr;
    resolveStrip();
}

void Shell::showToast(std::string_view text)
{
    toast_.text.set(text);
    toast_.since = nowMs_;
    toast_.shown = true;
    changedSinceFrame_ = true;
    log("TOAST %.*s", static_cast<int>(text.size()), text.data());
}

// --- strip binding ---------------------------------------------------------------------------------------------------
void Shell::resolveStrip()
{
    if (! nav_.hasCurrent())
        return;
    const void* source = stripOverride_ != nullptr ? static_cast<const void*>(stripOverride_)
                                                   : static_cast<const void*>(&nav_.current());
    if (source == boundSource_)
        return;
    boundSource_ = source;
    bound_.fill(nullptr);
    boundKey_.fill({});
    touchedMs_.fill(-1e9);
    const auto& strip = stripOverride_ != nullptr ? *stripOverride_ : nav_.current().strip;
    for (std::size_t n = 0; n < bound_.size(); ++n)
    {
        boundKey_[n] = strip.columns[n];
        const auto* own = stripOwner_ != nullptr && ! strip.columns[n].empty() ? stripOwner_->stripSpec(strip.columns[n])
                                                                                : nullptr;
        bound_[n] = own != nullptr                                       ? own
                    : strip.columns[n].empty() || values_ == nullptr ? nullptr
                                                                     : values_->spec(strip.columns[n]);
    }
    groupMask_ = strip.groupMask;
    tab_.set(strip.tab);
}

void Shell::turnEncoder(int n0, int detents, double nowMs)
{
    if (n0 < 0 || n0 >= base::kKnobs || values_ == nullptr)
        return;
    const auto n = static_cast<std::size_t>(n0);
    const auto* spec = bound_[n];
    const auto key = boundKey_[n];
    const auto& col = strip_.model().columns[n];
    if (spec == nullptr || col.disabled || col.readOnly || detents == 0)
        return; // an empty or disabled column ignores its encoder (UI-002/003)
    const auto scope = state_.trackScope();
    if (stripOwner_ != nullptr && stripOwner_->stripTurn(n0, *spec, detents, state_.shift))
    {
        touchedMs_[n] = nowMs;
        strip_.lastTouchMs = nowMs;
        changedSinceFrame_ = true;
        log("INPUT knob%d %+d (%.*s, screen)", n0 + 1, detents, static_cast<int>(key.size()), key.data());
        return;
    }
    float v = values_->get(key, scope);
    if (state_.stepHeld > 0)
    {
        if (! spec->lockable)
            return; // greyed while a step is held (UI-204)
        values_->lockOf(key, scope, state_.stepHeld, v);
        values_->setLock(key, scope, state_.stepHeld, spec->step(v, detents, state_.shift));
    }
    else
        values_->set(key, scope, spec->step(v, detents, state_.shift));
    touchedMs_[n] = nowMs;
    strip_.lastTouchMs = nowMs;
    changedSinceFrame_ = true;
    float now = values_->get(key, scope);
    if (state_.stepHeld > 0)
        values_->lockOf(key, scope, state_.stepHeld, now);
    char buf[32];
    const int len = std::clamp(spec->formatValue(now, buf, sizeof buf), 0, static_cast<int>(sizeof buf) - 1);
    log("INPUT knob%d %+d (%.*s = %.*s%s)", n0 + 1, detents, static_cast<int>(key.size()), key.data(), len, buf,
        state_.stepHeld > 0 ? " lock" : "");
}

void Shell::updateStripModel(double nowMs)
{
    resolveStrip();
    auto& m = strip_.model();
    m.stepHeld = state_.stepHeld;
    m.groupMask = groupMask_;
    // "{track}" in a tab is the selected track's number (HOME: "TRACK {track}" → "TRACK 1").
    const auto t = tab_.view();
    if (const auto at = t.find("{track}"); at != std::string_view::npos)
    {
        tabShown_.format("%.*s%d%.*s", static_cast<int>(at), t.data(), state_.selectedTrack,
                         static_cast<int>(t.size() - at - 7), t.data() + at + 7);
        m.tab = tabShown_.view();
    }
    else
        m.tab = t;
    const auto scope = state_.trackScope();
    for (std::size_t n = 0; n < m.columns.size(); ++n)
    {
        auto& c = m.columns[n];
        c = {};
        const auto* spec = bound_[n];
        if (spec == nullptr)
            continue;
        const auto key = boundKey_[n];
        c.spec = spec;
        c.value = values_->get(key, scope);
        if (state_.stepHeld > 0)
        {
            float lock = 0;
            if (values_->lockOf(key, scope, state_.stepHeld, lock))
            {
                c.locked = true;
                c.value = lock;
            }
            c.disabled = ! spec->lockable;
        }
        if (values_->columnDisabled(key, scope))
            c.disabled = true;
        c.touched = nowMs - touchedMs_[n] < timing::recentlyTouchedMs;
        c.fine = state_.shift;
        if (stripOwner_ != nullptr)
            stripOwner_->stripColumn(static_cast<int>(n), c);
    }
}

// The status row's MUTE badge detail: the current scene's tracks' MUTE MODE — one name when they agree, else the split.
std::string_view Shell::muteModeSummary()
{
    if (state_.padMuteView != UiState::PadMuteView::Mute || values_ == nullptr ||
        values_->spec("track.muteMode") == nullptr)
        return {};
    int steps = 0;
    for (int t = 1; t <= base::kTracks; ++t)
        steps += values_->get("track.muteMode", state_.trackScope(t)) >= 0.5f ? 1 : 0;
    if (steps == 0)
        return "STOP SOUND";
    if (steps == base::kTracks)
        return "STOP STEPS";
    muteModeText_.format("SOUND %d \xC2\xB7 STEPS %d", base::kTracks - steps, steps); // ·
    return muteModeText_.view();
}

void Shell::updateFrameModels(double nowMs)
{
    const auto& s = nav_.current();
    statusRow_.set({nav_.breadcrumb(), state_.playing, state_.recArmed || state_.samplerRec, state_.midiInAtMs,
                    state_.midiOutAtMs, state_.syncBadge, state_.syncLost, {}, false,
                    state_.padMuteView, muteModeSummary()});
    drawnPadMuteView_ = state_.padMuteView;
    ContextBarModel cb = contextBar_.model();
    cb.kind = s.contextBar;
    bool projectPage = false;
    for (const auto id : nav_.path())
        projectPage |= id == kProject;
    cb.back =
        s.contextBar == ContextBarKind::TrackContext || s.contextBar == ContextBarKind::TrackTypeBypass || projectPage;
    cb.bpm = state_.bpm.view();
    cb.quantize = state_.quantize.view();
    sceneText_.format("%02d", state_.scene);
    patternText_.format("%02d", state_.pattern);
    cb.scene = sceneText_.view();
    cb.pattern = patternText_.view();
    cb.position = state_.position.view();
    cb.playing = state_.playing;
    cb.sceneSelected = s.id == kSceneManager;
    cb.sceneDimmed = state_.sceneLocked; // UI-206
    cb.menuSelected = -1;
    for (const auto id : nav_.path())
        for (int i = 0; i < 4; ++i) // lint-ok: the four fixed-area menu targets
            if (id == kMenuTargets[i])
                cb.menuSelected = i;
    const auto& tr = state_.selected();
    cb.track = state_.selectedTrack;
    cb.trackName = tr.name;
    cb.typeBadge = tr.typeBadge;
    // TRACK MENU (UI-225): the type's full name; the badges stay short.
    cb.trackType = tr.typeBadge == "SMPL"   ? std::string_view("SAMPLE")
                   : tr.typeBadge == "AS-1" ? std::string_view("TORAIZ AS-1")
                                            : tr.typeBadge;
    cb.stretchBadge = tr.hasContent ? tr.stretchBadge : std::string_view {};
    cb.loopGlyph = tr.hasContent ? tr.loopGlyph : std::string_view {};
    cb.missing = tr.missing;
    cb.bypass = state_.bypassMode;
    if (nowMs - pressedAtMs_ > tk::motionFastMs)
        cb.pressed = -1; // pressed state for motion.fast (UID-156)
    contextBar_.set(cb);

    // Rail items: toggles and options show their bound parameter; a RailOwner body refines the state.
    const auto scope = state_.trackScope();
    for (std::size_t i = 0; i < rail_.size(); ++i)
    {
        auto& item = rail_[i];
        auto& st = item.state();
        if (isRailHole(*item.spec()))
            continue;
        st.focused = focus_.focused == static_cast<int>(i) && ! popupOpen();
        const auto key = item.spec()->binds;
        const auto* spec = key.empty() || values_ == nullptr ? nullptr : values_->spec(key);
        st.disabled = ! item.spec()->opens.empty() && nav_.resolve(item.spec()->opens) == nullptr &&
                      ! popupKnown(item.spec()->opens);
        if (spec != nullptr)
        {
            st.on = values_->get(key, scope) >= 0.5f;
            if (item.spec()->kind == RailItemSpec::Kind::Option)
                st.value = values_->label(key, scope, railText_[i].data(), static_cast<int>(railText_[i].size()));
        }
        if (railOwner_ != nullptr)
            railOwner_->railState(static_cast<int>(i), *item.spec(), st);
    }
    updateStripModel(nowMs);
}

void Shell::frame(DrawList& dl, double nowMs)
{
    nowMs_ = nowMs;
    if (nav_.changes() != seenChanges_)
        enterScreen(nowMs);
    if (! nav_.hasCurrent())
        return;
    feeds_.poll(nowMs, &state_);
    updateFrameModels(nowMs);

    const auto& base = theme::palette(state_.dark);
    auto ctx = context(base, nowMs);
    dl.fill(L::canvas, base.bg);

    // Body, with the screen push/pop transition: cross-fade + 16 lpx slide in the direction of travel (motion.slow).
    const double slowMs = state_.reduceMotion ? 0 : tk::motionSlowMs;
    const float t = theme::ease(theme::progress(nowMs, screenSinceMs_, slowMs));
    const auto bodyPalette = t < 1 ? theme::faded(base, t) : base;
    UiContext bodyCtx {bodyPalette, measure_, nowMs, focus_};
    // During the transition the body is built into a scratch list and re-appended shifted by the slide offset (the
    // DrawList has no transform); otherwise it is built in place.
    const float slide =
        t < 1 && screenDirection_ != 0 ? L::screenSlide * (1 - t) * static_cast<float>(screenDirection_) : 0;
    auto& target = slide != 0 ? slideList_ : dl;
    if (slide != 0)
        slideList_.clear();
    for (std::size_t i = 0; i < rail_.size(); ++i)
    {
        const auto& item = rail_[i];
        if (isRailHole(*item.spec()))
            continue;
        if (railOwner_ == nullptr ||
            ! railOwner_->railDraw(static_cast<int>(i), *item.spec(), item.state(), target, bodyCtx))
            item.build(target, bodyCtx);
    }
    if (meter_)
        meter_->build(target, bodyCtx);
    if (body_)
        body_->build(target, bodyCtx);
    if (slide != 0)
        for (const auto& c : slideList_.commands())
        {
            const RectF r {c.rect.x + slide, c.rect.y, c.rect.w, c.rect.h};
            if (c.op == DrawCmd::Op::Fill)
                dl.fill(r, c.argb, c.radius);
            else if (c.op == DrawCmd::Op::Stroke)
                dl.stroke(r, c.argb, c.strokeWidth, c.radius);
            else
                dl.text(r.x, r.y, c.align, c.style, c.argb, slideList_.textOf(c));
        }

    // The frame regions never animate (UID-015: static chrome).
    statusRow_.build(dl, ctx);
    contextBar_.build(dl, ctx);
    strip_.build(dl, ctx);
    changedSinceFrame_ = false;
}

bool Shell::dirty(double nowMs) const
{
    if (changedSinceFrame_ || nowMs - screenSinceMs_ < tk::motionSlowMs + 20 || strip_.dirty(nowMs) ||
        statusRow_.dirty(nowMs) || state_.padMuteView != drawnPadMuteView_)
        return true;
    return (body_ && body_->dirty(nowMs)) || (meter_ && meter_->dirty(nowMs));
}

// --- input -----------------------------------------------------------------------------------------------------------
void Shell::interruptAnimations() noexcept
{
    screenSinceMs_ = -1e9; // UID-065: input applies immediately and every running transition jumps to its end
}

bool Shell::railFocusable(int i) const noexcept
{
    return i >= 0 && i < static_cast<int>(rail_.size()) && ! isRailHole(*rail_[static_cast<std::size_t>(i)].spec());
}

RectF Shell::railRect(int i) const noexcept
{
    const auto& item = rail_[static_cast<std::size_t>(i)];
    RectF r = item.bounds();
    if (railOwner_ != nullptr)
        railOwner_->railRect(i, *item.spec(), r);
    return r;
}

void Shell::moveRailFocus(int d)
{
    const int n = static_cast<int>(rail_.size());
    int first = -1, last = -1;
    for (int i = 0; i < n; ++i)
        if (railFocusable(i))
        {
            first = first < 0 ? i : first;
            last = i;
        }
    if (first < 0 || d == 0)
        return;
    if (focus_.focused < 0)
    {
        focus_.focused = d > 0 ? first : last;
        return;
    }
    // Holes are skipped; past the last item a RailOwner body may take the focus (its first element).
    const int step = d > 0 ? 1 : -1;
    int i = focus_.focused;
    for (int k = 0; k < std::abs(d); ++k)
    {
        int next = i + step;
        while (next >= 0 && next < n && ! railFocusable(next))
            next += step;
        if (next < 0 || next >= n)
        {
            if (step > 0 && railOwner_ != nullptr && railOwner_->railFocusEnter(std::abs(d) - k))
            {
                focus_.focused = -1;
                return;
            }
            break;
        }
        i = next;
    }
    focus_.focused = i;
}

void Shell::activateRail(int i, float x, float y)
{
    if (! railFocusable(i))
        return;
    const auto& spec = *rail_[static_cast<std::size_t>(i)].spec();
    focus_.focused = i;
    const auto key = spec.binds;
    const auto* p = key.empty() || values_ == nullptr ? nullptr : values_->spec(key);
    log("INPUT rail %.*s", static_cast<int>(spec.label.size()), spec.label.data());
    if (railOwner_ != nullptr && railOwner_->railActivate(i, spec, x, y))
        return; // the screen's own action (RailOwner)
    const auto scope = state_.trackScope();
    switch (spec.kind)
    {
    case RailItemSpec::Kind::Button:
        if (! spec.opens.empty())
            open(spec.opens);
        break;
    case RailItemSpec::Kind::Toggle:
        if (p != nullptr)
            values_->set(key, scope, values_->get(key, scope) >= 0.5f ? p->minValue : p->maxValue);
        else if (! spec.opens.empty())
            open(spec.opens);
        break;
    case RailItemSpec::Kind::Option:
        if (! spec.opens.empty())
            open(spec.opens);
        else if (p != nullptr && p->kind == ColumnSpec::Kind::Enum)
            presentEnum(key, scope);
        break;
    }
}

void Shell::contextAction(ContextBar::Item item)
{
    auto cb = contextBar_.model();
    cb.pressed = item;
    contextBar_.set(cb);
    pressedAtMs_ = nowMs_;
    const auto current = nav_.current().id;
    switch (item)
    {
    case ContextBar::SlotA:
        if (cb.back)
            back();
        else
            open(kProject);
        break;
    case ContextBar::Bpm:
    case ContextBar::Quantize:
        open(kBpmQuantize);
        break;
    case ContextBar::Scene:
    case ContextBar::Pattern:
        if (current == kSceneManager)
            back(); // a tap on the lit SCENE | PATTERN closes SCENE MANAGER (UI-408)
        else
            open(kSceneManager);
        break;
    case ContextBar::Menu0:
    case ContextBar::Menu1:
    case ContextBar::Menu2:
    case ContextBar::Menu3:
    {
        const auto target = kMenuTargets[item - ContextBar::Menu0];
        if (item == ContextBar::Menu0 && target == current)
            home();
        else if (target != current)
            open(target);
        break;
    }
    case ContextBar::TrackType:
        open(kTrackType);
        break;
    case ContextBar::Bypass: // UI-221: a mode toggle, not a parameter
        state_.bypassMode = ! state_.bypassMode;
        log("INPUT bypass mode %s", state_.bypassMode ? "on" : "off");
        break;
    default:
        break;
    }
}

void Shell::handleTouch(const hal::ControlEvent& e, UiContext& ctx)
{
    const float x = touch::x(e), y = touch::y(e);
    if (e.value == touch::kDrag)
    {
        ++touchDrags_;
        if (dragColumn_ >= 0) // vertical drag on a column = turning, 8 lpx per detent (UI-123)
        {
            const float pixels = (dragY_ - y) / touch::kToCanvas; // logical px; ±1e-3 absorbs the ×1.6 rounding
            const int detents = static_cast<int>(pixels / 8 + (pixels > 0 ? 1e-3f : -1e-3f));
            if (detents != 0)
            {
                updateStripModel(nowMs_);
                turnEncoder(dragColumn_, detents, nowMs_);
                dragY_ -= static_cast<float>(detents) * 8 * touch::kToCanvas;
            }
            return;
        }
        if (touchOwner_ == TouchOwner::Body && body_) // the body that took the down follows the finger (UI-209)
            body_->handle(e, ctx);
        return;
    }
    if (e.value == touch::kUp)
    {
        static constexpr const char* owners[] = {"none", "frame", "strip", "body"};
        if (touchDrags_ > 0)
            log("INPUT touch up %.0f,%.0f (%s, %d drags%s)", static_cast<double>(x), static_cast<double>(y),
                owners[static_cast<int>(touchOwner_)], touchDrags_, dragColumn_ >= 0 ? ", column" : "");
        touchDrags_ = 0;
        dragColumn_ = -1;
        touchOwner_ = TouchOwner::None;
        if (body_)
            body_->handle(e, ctx);
        return;
    }
    if (e.value != touch::kDown)
        return;
    touchOwner_ = TouchOwner::Frame;
    touchY_ = y;
    touchDrags_ = 0;
    dragColumn_ = -1;
    if (y >= L::stripY)
    {
        touchOwner_ = TouchOwner::Strip;
        dragColumn_ = strip_.columnAt(x, y);
        dragY_ = y;
        return;
    }
    if (y >= L::contextY && y < L::bodyY)
    {
        contextAction(contextBar_.hit(x, y));
        return;
    }
    for (int i = 0; i < static_cast<int>(rail_.size()); ++i)
        if (railFocusable(i) && contains(railRect(i), x, y))
        {
            activateRail(i, x, y); // buttons, toggles and selectors act on the first tap (UID-155)
            return;
        }
    if (body_ && y >= L::bodyY)
    {
        if (focus_.focused >= 0 && ! rail_.empty())
            focus_.focused = -1;
        touchOwner_ = TouchOwner::Body;
        body_->handle(e, ctx);
    }
}

void Shell::dragColumn(int column0)
{
    if (column0 < 0 || column0 >= base::kKnobs || touchOwner_ != TouchOwner::Body)
        return;
    dragColumn_ = column0; // the rest of this touch turns the column (UID-163)
    dragY_ = touchY_;
}

bool Shell::jumpKey(Control c)
{
    std::string_view target = jumpTarget(c, state_.shift);
    if (c == Control::ExtBrowse)
    {
        // BROWSE of the selected track (UI-403); a track that has no BROWSE (THRU, MIDI) opens its TRACK MENU.
        const bool sample = values_ == nullptr || values_->spec("track.type") == nullptr ||
                            std::lround(values_->get("track.type", state_.trackScope())) == 0;
        target = sample ? std::string_view("track.browse") : std::string_view("track.menu");
    }
    if (target.empty())
        return false;
    const auto name = hal::nameOf(c);
    log("INPUT key %s%.*s -> %.*s", state_.shift ? "shift+" : "", static_cast<int>(name.size()), name.data(),
        static_cast<int>(target.size()), target.data());
    if (nav_.current().id != target)
        open(target);
    else
        dismissAll(); // the screen is already shown: the key still closes its popups (as HOME does)
    return true;
}

bool Shell::toggleRailFocus()
{
    // SHIFT + sel.push moves the one focus (UID-150) between a screen's body and its rail.
    if (! body_)
        return false;
    int first = -1;
    for (int i = 0; i < static_cast<int>(rail_.size()) && first < 0; ++i)
        first = railFocusable(i) ? i : -1;
    if (first < 0)
        return false;
    focus_.focused = focus_.focused >= 0 ? -1 : first;
    log("INPUT rail focus %s", focus_.focused >= 0 ? "on" : "off");
    return true;
}

void Shell::dispatch(const hal::ControlEvent& e, double nowMs)
{
    nowMs_ = std::max(nowMs_, nowMs);
    if (nav_.changes() != seenChanges_)
        enterScreen(nowMs_);
    if (! nav_.hasCurrent())
        return;
    changedSinceFrame_ = true;
    interruptAnimations();
    auto ctx = context(theme::palette(state_.dark), nowMs_);

    if (e.control == Control::Shift && (e.kind == Kind::Press || e.kind == Kind::Release))
    {
        state_.shift = e.kind == Kind::Press;
        return;
    }
    if (hal::isStep(e.control) && (e.kind == Kind::Press || e.kind == Kind::Release))
    {
        const int n = hal::indexOf(e.control);
        if (e.kind == Kind::Press)
            state_.stepHeld = n;
        else if (state_.stepHeld == n)
            state_.stepHeld = 0; // releasing the step returns to normal at once (UID-166)
        if (body_)
            body_->handle(e, ctx);
        return;
    }
    if (e.control == Control::Home && e.kind == Kind::Press)
    {
        if (state_.shift)
        {
            open(kUtility); // SHIFT + HOME = UTILITY (UI-120)
            return;
        }
        log("INPUT home");
        home();
        return;
    }
    if (e.kind == Kind::Press && jumpKey(e.control))
        return;
    if (e.kind == Kind::Press && e.control == Control::ExtTap && state_.shift)
    {
        if (! popupOpen())
        {
            log("INPUT key shift+ext.tap -> %.*s", static_cast<int>(kBpmQuantize.size()), kBpmQuantize.data());
            open(kBpmQuantize);
        }
        return; // SHIFT + TAP never taps
    }
    if (popupHandle(e, ctx))
        return;

    switch (e.kind)
    {
    case Kind::Press:
        if (hal::isPad(e.control))
        {
            const int n = hal::indexOf(e.control);
            state_.tracks[static_cast<std::size_t>((n - 1) & (base::kTracks - 1))].lastHitMs = nowMs_;
            log("INPUT pad%d down velocity=%d", n, e.value);
            if (! (body_ && body_->handle(e, ctx)))
                selectTrack(n); // default pad mode: pads play and select (home.md)
            return;
        }
        if (e.control == Control::Back)
        {
            log("INPUT back");
            back();
            return;
        }
        if (e.control == Control::SelectorPush)
        {
            const bool bodyShiftPush = focus_.focused < 0 && railOwner_ != nullptr && railOwner_->ownsShiftPush();
            if (state_.shift && ! bodyShiftPush && toggleRailFocus())
                return;
            if (focus_.focused >= 0 && focus_.focused < static_cast<int>(rail_.size()))
                activateRail(focus_.focused);
            else if (body_)
                body_->handle(e, ctx);
            return;
        }
        if (body_)
            body_->handle(e, ctx);
        return;
    case Kind::Turn:
        if (hal::isKnob(e.control))
        {
            updateStripModel(nowMs_);
            turnEncoder(hal::indexOf(e.control) - 1, e.value, nowMs_);
            return;
        }
        if (e.control == Control::Selector)
        {
            // The rotary moves the screen's one focus (UID-150): within the rail while it holds the focus, else the
            // body; a body that does not use the rotary hands it to the rail.
            if (focus_.focused >= 0 || ! (body_ && body_->handle(e, ctx)))
                moveRailFocus(e.value);
            return;
        }
        if (body_)
            body_->handle(e, ctx);
        return;
    case Kind::Touch:
        if (touch::isTouch(e))
            handleTouch(e, ctx);
        return;
    default:
        if (body_)
            body_->handle(e, ctx);
        return;
    }
}
} // namespace gui
