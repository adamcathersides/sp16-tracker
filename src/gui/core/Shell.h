// The GUI shell (v1 ui/shell/Shell.h; plan §12.2): owns the frame regions (StatusRow, ContextBar, KnobStrip), the
// current screen's rail, body and meter, the navigation (Navigator), the knob-strip binding and the input dispatch.
// frame() builds one DrawList of the whole canvas; dispatch() takes control events in the hal vocabulary.
//
// The frame, in v1's order: canvas background; body (rail items, meter, body component; a screen push/pop slides and
// fades it over motion.slow); the static chrome (status row, context bar, knob strip); toasts.
//
// Message thread only. No allocation per frame after warm-up (fixed text buffers, reserved lists).
#pragma once

#include "gui/core/Feeds.h"
#include "gui/core/Layout.h"
#include "gui/core/Navigator.h"
#include "gui/core/Owners.h"
#include "gui/core/ScreenHost.h"
#include "gui/core/UiState.h"
#include "gui/widgets/ContextBar.h"
#include "gui/widgets/KnobStrip.h"
#include "gui/widgets/RailItem.h"
#include "gui/widgets/StatusRow.h"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace gui
{
struct ShellConfig
{
    const ScreenRegistry* screens = nullptr; // required
    const BodyRegistry* bodies = nullptr;    // required
    const PopupRegistry* popups = nullptr;   // the ids open() presents as popups (null: none)
    ParamSource* values = nullptr;           // required
    TextMeasure measure {};
    std::function<void(const std::string&)> log {}; // one line per navigation / input (emulator traces)
    std::function<bool(const UiCommand&)> commands {}; // the domain's command handler (UiCommand)
    std::function<const void*(std::string_view)> views {}; // ScreenHost::view (the viewmodel's structs)
};

class Shell final : public ScreenHost, private PopupPresenter
{
public:
    explicit Shell(ShellConfig);
    ~Shell() override;
    Shell(const Shell&) = delete;
    Shell& operator= (const Shell&) = delete;

    void frame(DrawList&, double nowMs);
    void dispatch(const hal::ControlEvent&, double nowMs);
    bool dirty(double nowMs) const;

    Navigator& navigator() noexcept { return nav_; }
    FocusState& focus() noexcept { return focus_; }
    const KnobStrip& strip() const noexcept { return strip_; }
    const ContextBar& contextBar() const noexcept { return contextBar_; }
    Widget* body() noexcept { return body_.get(); }
    EngineFeeds& feeds() noexcept { return feeds_; }

    // ScreenHost
    bool open(std::string_view id) override;
    void back() override;
    void home() override;
    void selectTrack(int track1Based) override;
    void bindStrip(const StripSpec*) override;
    using ScreenHost::showToast;
    void showToast(std::string_view text) override;
    void dragColumn(int column0) override;
    bool command(const UiCommand& c) override { return commands_ && commands_(c); }
    const void* view(std::string_view name) const override { return views_ ? views_(name) : nullptr; }
    UiState& state() override { return state_; }
    const EngineFeeds& feeds() const override { return feeds_; }
    ParamSource& values() override { return *values_; }
    const ScreenSpec& current() const override { return nav_.current(); }

private:
    // PopupPresenter (popups come with the popup stack; none yet)
    bool present(std::string_view) override { return false; }
    bool popupOpen() const override { return false; }
    void dismissTop() override {}
    void dismissAll() override {}
    bool popupKnown(std::string_view) const { return false; }
    void presentEnum(std::string_view key, std::uint16_t scope) { (void) key, (void) scope; }
    bool popupHandle(const hal::ControlEvent&, UiContext&) { return false; }

    APP_PRINTF_FORMAT(2, 3) void log(const char* fmt, ...) const;
    void enterScreen(double nowMs);
    void resolveStrip();
    void updateFrameModels(double nowMs);
    void updateStripModel(double nowMs);
    std::string_view muteModeSummary();
    void turnEncoder(int n0, int detents, double nowMs);
    void activateRail(int index, float x = -1, float y = -1);
    bool railFocusable(int index) const noexcept;
    RectF railRect(int index) const noexcept;
    void moveRailFocus(int detents);
    bool toggleRailFocus();
    bool jumpKey(hal::Control);
    void contextAction(ContextBar::Item);
    void handleTouch(const hal::ControlEvent&, UiContext&);
    void interruptAnimations() noexcept;
    UiContext context(const tokens::Palette&, double nowMs);

    const ScreenRegistry& screens_;
    const BodyRegistry& bodies_;
    ParamSource* values_;
    TextMeasure measure_;
    std::function<void(const std::string&)> log_;
    std::function<bool(const UiCommand&)> commands_;
    std::function<const void*(std::string_view)> views_;
    Navigator nav_;
    UiState state_ {};
    EngineFeeds feeds_ {};
    FocusState focus_ {};

    StatusRow statusRow_ {};
    ContextBar contextBar_ {};
    KnobStrip strip_ {};
    std::vector<RailItem> rail_;
    std::unique_ptr<Widget> body_, meter_;
    RailOwner* railOwner_ = nullptr;
    StripOwner* stripOwner_ = nullptr;
    LeaveGuard* leaveGuard_ = nullptr;

    std::uint32_t seenChanges_ = 0;
    double nowMs_ = 0, screenSinceMs_ = -1e9, pressedAtMs_ = -1e9;
    int screenDirection_ = 0;
    DrawList slideList_ {};
    bool changedSinceFrame_ = true;

    const StripSpec* stripOverride_ = nullptr;
    const void* boundSource_ = nullptr;
    std::array<const ColumnSpec*, base::kKnobs> bound_ {};
    std::array<std::string_view, base::kKnobs> boundKey_ {};
    std::array<double, base::kKnobs> touchedMs_ {};
    std::uint8_t groupMask_ = 0;
    FixedText<48> tab_ {}, tabShown_ {};
    FixedText<8> sceneText_ {}, patternText_ {};
    FixedText<40> muteModeText_ {};
    std::array<std::array<char, 32>, layout::railCompactMax> railText_ {};
    UiState::PadMuteView drawnPadMuteView_ = UiState::PadMuteView::None;

    enum class TouchOwner : std::uint8_t
    {
        None,
        Frame,
        Strip,
        Body
    } touchOwner_ = TouchOwner::None;
    int dragColumn_ = -1, touchDrags_ = 0;
    float dragY_ = 0, touchY_ = 0;

    struct ToastState
    {
        FixedText<96> text {};
        double since = -1e9;
        bool shown = false;
    } toast_ {};
};
} // namespace gui
