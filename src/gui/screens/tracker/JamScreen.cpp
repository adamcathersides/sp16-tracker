// LIVE (was JAM; renamed by Developer 2026-12-11) (fork, tracker-first P3, DESIGN-v2 §2a; Developer 2026-12-08): the
// groovebox page — the HOME key toggles TRACKER ↔ LIVE. The 16 pads as a 4 × 4 grid laid out as on the unit (pad 1 bottom-left), each tile showing
// what its pad plays now:
//   KIT     (PLAY / TRACK pad modes) the pad's kit instrument on its track (pad n = track n: its colour, mute, FX)
//   KEYS    (SCALE)  the selected instrument on the selected track, chromatic / by scale
//   SLICES  (SLICE)  the selected instrument's slices from its AREA
// The pads play through the surface as everywhere (the screen only watches them: kSharePads); a hit flashes its tile.
// Hold a pad + STEP n: that pad plays slot n of the BAR page from now on (trk.kitAssign, one undo step). STEP alone
// QUEUES pattern n of the BAR bank (P3c, Developer 2026-12-08): it starts where the playing pass ends (trk.queue); the
// playing pattern's STEP again goes back to the ARRANGEMENT (the order list). BAR 1–4 = the bank (slots / patterns 16
// each). Patterns are numbered 00–255 as on ARRANGER / TRACKER (STEP 1 of BAR 1 = PAT 00).
// MODE (Developer 2026-12-11: "switch between LIVE and ARRANGEMENT"): the header's chip shows ARRANGEMENT / LIVE; a
// tap on it or SELECT push switches — to LIVE looping the pattern the arrangement plays now (stopped: the one TRACKER
// edits), back to ARRANGEMENT where the looping pattern ends (stopped: at once). ARRANGER's MODE does the same.
// The STEP lamps: the playing pattern white, the queued one blinking, patterns with notes dim in their ARRANGER
// COLOUR (amber without one; Developer 2026-12-12). Reads the views
// "tracker" (names, kinds, kit, the live / queued patterns) and "arranger" (the mode, the arrangement's pattern).
#include "gui/screens/tracker/ArrangerView.h"
#include "gui/screens/tracker/TrackerView.h"

#include "deck/boards/sp16/Controls.h"
#include "gui/core/Layout.h"
#include "gui/core/Owners.h"
#include "gui/core/Touch.h"
#include "gui/core/UiState.h"
#include "gui/screens/Screens.h"
#include "gui/theme/Draw.h"
#include "gui/theme/Theme.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace gui::screens
{
namespace
{
namespace L = layout;
namespace tk = ::gui::tokens;
using Kind = hal::ControlEvent::Kind;

constexpr RectF kArea {16, L::contentTop, 1248, L::contentH};
constexpr float kHeadH = 36, kFootH = 32, kGap = 8;
constexpr int kCols = 4, kRows = 4;
constexpr int kSlotsPerPage = core::kTracks, kSlotPages = 4, kMaxSlot = kSlotsPerPage * kSlotPages - 1;
constexpr double kFlashMs = 160;
constexpr RectF kModeChip {kArea.x + kArea.w - 300, kArea.y + 3, 300, kHeadH - 6}; // tap: ARRANGEMENT ↔ LIVE
constexpr std::string_view kSetInstrument = "tracker.currentInstrument", kSetSlotPage = "tracker.slotPage";
constexpr int kModePlay = 0, kModeMute = 2, kModeSlice = 3, kModeScale = 4; // = domain::PadMode

class JamBody final : public Widget
{
public:
    explicit JamBody(const BodyArgs& a) noexcept : host_(a.host)
    {
        if (host_ == nullptr)
            return;
        current_ = std::clamp(setting(kSetInstrument, 0), 0, kMaxSlot);
        page_ = std::clamp(setting(kSetSlotPage, current_ / kSlotsPerPage), 0, kSlotPages - 1);
        publishSlots();
    }

    RectF bounds() const noexcept override { return kArea; }

    void build(DrawList& dl, const UiContext& ctx) const override
    {
        const auto& p = ctx.palette;
        const auto& v = view();
        if (host_ != nullptr)
        {
            current_ = std::clamp(setting(kSetInstrument, current_), 0, kMaxSlot); // chosen on TRACKER / POOL
            publishSlots(); // the playing / queued pattern move with the transport
        }
        const auto* st = host_ != nullptr ? &host_->state() : nullptr;
        const int mode = st != nullptr ? st->padMode : kModePlay;
        const bool keys = mode == kModeScale, slices = mode == kModeSlice, mute = mode == kModeMute;
        char head[96];
        const auto ins = [&](int i) {
            return i >= 0 && i < TrackerView::kInstruments ? v.instrumentNames[static_cast<std::size_t>(i)].data() : "";
        };
        if (keys)
            std::snprintf(head, sizeof head, "KEYS  \xC2\xB7  INS %02d %s  \xC2\xB7  TRACK %02d", current_ + 1,
                          ins(current_)[0] != 0 ? ins(current_) : "(empty)", st != nullptr ? st->selectedTrack : 1);
        else if (slices)
            std::snprintf(head, sizeof head, "SLICES  \xC2\xB7  INS %02d %s  \xC2\xB7  TRACK %02d", current_ + 1,
                          ins(current_)[0] != 0 ? ins(current_) : "(empty)", st != nullptr ? st->selectedTrack : 1);
        else if (mute)
            std::snprintf(head, sizeof head, "MUTE  \xC2\xB7  the pads mute their tracks");
        else
            std::snprintf(head, sizeof head, "KIT  \xC2\xB7  pad n plays its instrument on track n");
        dl.text(kArea.x + 8, kArea.y + kHeadH / 2, Align::Left, TextStyleId::Title, p.text1, head);
        dl.text(kModeChip.x - 12, kArea.y + kHeadH / 2, Align::Right, TextStyleId::Caption, p.text2,
                "TRACK \xC2\xB7 SLICE \xC2\xB7 SCALE keys switch");
        {
            // The mode chip: ARRANGEMENT (the order list) or LIVE (a pattern loops); a tap / SELECT push switches.
            const auto& a = arranger();
            const bool live = a.live >= 0;
            char chip[64];
            if (live)
                std::snprintf(chip, sizeof chip, "LIVE  \xC2\xB7  PAT %02d  \xE2\x86\x92  ARRANGEMENT", a.live);
            else
                std::snprintf(chip, sizeof chip, "ARRANGEMENT  \xE2\x86\x92  LIVE");
            dl.fill(kModeChip, live ? p.warn : p.surface3, tk::radiusS);
            dl.text(kModeChip.x + kModeChip.w / 2, kModeChip.y + kModeChip.h / 2, Align::Centre, TextStyleId::Caption,
                    live ? p.surface1 : p.text1, chip);
        }

        const double now = ctx.nowMs;
        for (int pad = 0; pad < core::kPads; ++pad)
        {
            const RectF r = tile(pad);
            const int track = pad + 1;
            const auto* summary = st != nullptr ? &st->tracks[static_cast<std::size_t>(pad)] : nullptr;
            const bool flash = summary != nullptr && now - summary->lastHitMs < kFlashMs && ! keys && ! slices;
            const bool held = pad == held_;
            dl.fill(r, held ? p.accentWeak : flash ? p.surface3 : p.surface2, tk::radiusM);
            if (held)
                dl.stroke(r, p.accent, 2, tk::radiusM);
            char line1[48], line2[48];
            std::uint32_t ink = p.text1;
            if (keys || slices)
            {
                // The selected instrument on the selected track: the pad's note / slice.
                const int area = v.instrumentPlay[static_cast<std::size_t>(current_)].area;
                if (slices)
                    std::snprintf(line1, sizeof line1, "SLICE %d", area * core::kPads + pad + 1);
                else
                    std::snprintf(line1, sizeof line1, "+%d", pad);
                std::snprintf(line2, sizeof line2, "INS %02d", current_ + 1);
                dl.fill({r.x, r.y, 6, r.h}, theme::trackColour(st != nullptr ? st->selectedTrack : 1), tk::radiusXs);
            }
            else
            {
                const int i = v.kit[static_cast<std::size_t>(pad)];
                const bool has = ins(i)[0] != 0;
                std::snprintf(line1, sizeof line1, "%02d  %s", i + 1, has ? ins(i) : "EMPTY");
                std::snprintf(line2, sizeof line2, "PAD %d  \xC2\xB7  TRACK %02d%s", pad + 1, track,
                              summary != nullptr && summary->muted ? "  \xC2\xB7  MUTED" : "");
                ink = has ? p.text1 : p.text3;
                dl.fill({r.x, r.y, 6, r.h}, theme::trackColour(track, summary != nullptr && summary->muted), tk::radiusXs);
            }
            dl.text(r.x + 20, r.y + r.h * 0.40f, Align::Left, TextStyleId::Title, ink, line1);
            dl.text(r.x + 20, r.y + r.h * 0.74f, Align::Left, TextStyleId::Caption, p.text2, line2);
        }

        char foot[192];
        if (held_ >= 0)
            std::snprintf(foot, sizeof foot, "PAD %d held  \xC2\xB7  press a STEP key: that slot of BAR %d plays on it",
                          held_ + 1, page_ + 1);
        else
        {
            char playing[24], queued[32];
            if (v.livePlaying >= 0)
                std::snprintf(playing, sizeof playing, "PAT %02d", v.livePlaying);
            else
                std::snprintf(playing, sizeof playing, "ARRANGEMENT");
            if (v.liveQueued >= 0)
                std::snprintf(queued, sizeof queued, "  \xE2\x86\x92  %02d next", v.liveQueued);
            else if (v.liveQueued == -1)
                std::snprintf(queued, sizeof queued, "  \xE2\x86\x92  ARRANGEMENT next");
            else
                queued[0] = 0;
            std::snprintf(foot, sizeof foot,
                          "%s%s  \xC2\xB7  STEP = queue PAT %02d-%02d  \xC2\xB7  PUSH = mode  \xC2\xB7  hold a pad + STEP = its sound",
                          playing, queued, page_ * kSlotsPerPage, page_ * kSlotsPerPage + kSlotsPerPage - 1);
        }
        dl.text(kArea.x + 8, kArea.y + kArea.h - kFootH / 2, Align::Left, TextStyleId::Caption,
                held_ >= 0 ? p.accent : p.text2, foot);
    }

    bool handle(const hal::ControlEvent& e, UiContext&) override
    {
        if (host_ == nullptr)
            return false;
        if (sp16::isPad(e.control) && (e.kind == Kind::Press || e.kind == Kind::Release))
        {
            const int pad = sp16::indexOf(e.control) - 1;
            if (e.kind == Kind::Press)
                held_ = pad;
            else if (held_ == pad)
                held_ = -1;
            return false; // the surface plays it (kSharePads)
        }
        if (sp16::isStep(e.control) && e.kind == Kind::Press)
        {
            const int slot = std::clamp(page_ * kSlotsPerPage + sp16::indexOf(e.control) - 1, 0, kMaxSlot);
            char text[64];
            if (held_ >= 0) // hold a pad + STEP: the pad plays that slot
            {
                host_->command({"trk.kitAssign", held_, slot, 0});
                const auto& name = view().instrumentNames[static_cast<std::size_t>(slot)];
                std::snprintf(text, sizeof text, "PAD %d \xE2\x86\x92 INS %02d %s", held_ + 1, slot + 1,
                              name[0] != 0 ? name.data() : "(empty)");
            }
            else // STEP alone: queue that pattern (the playing one again: back to the song)
            {
                const bool back = slot == view().livePlaying;
                host_->command({"trk.queue", back ? -1 : slot, 0, 0});
                if (back)
                    std::snprintf(text, sizeof text, "ARRANGEMENT next");
                else
                    std::snprintf(text, sizeof text, "LIVE  \xC2\xB7  PAT %02d next", slot);
            }
            host_->showToast(text);
            publishSlots();
            return true;
        }
        if (sp16::isStep(e.control) && e.kind == Kind::Release)
            return true;
        if (e.control == sp16::Control::SelectorPush && e.kind == Kind::Press)
        {
            toggleMode();
            return true;
        }
        if (touch::isTouch(e) && e.value == touch::kDown && contains(kModeChip, touch::x(e), touch::y(e)))
        {
            toggleMode();
            return true;
        }
        if (e.kind == Kind::Press && e.control >= sp16::Control::Bar1 && e.control <= sp16::Control::Bar4)
        {
            page_ = static_cast<int>(e.control) - static_cast<int>(sp16::Control::Bar1);
            store(kSetSlotPage, page_);
            publishSlots();
            return true;
        }
        return false;
    }

    int heldPad() const noexcept { return held_; }

private:
    const TrackerView& view() const
    {
        static const TrackerView none {};
        const auto* v = host_ != nullptr ? host_->viewAs<TrackerView>("tracker") : nullptr;
        return v != nullptr ? *v : none;
    }
    const ArrangerView& arranger() const
    {
        static const ArrangerView none {};
        const auto* a = host_ != nullptr ? host_->viewAs<ArrangerView>("arranger") : nullptr;
        return a != nullptr ? *a : none;
    }
    // ARRANGEMENT → LIVE looping the arrangement's pattern now; LIVE → ARRANGEMENT (where the loop ends; stopped: at once).
    void toggleMode()
    {
        const auto& a = arranger();
        const bool toLive = a.live < 0;
        if (! host_->command({"trk.queue", toLive ? a.songPattern : -1, 0, 0}))
            return;
        char text[48];
        const char* when = host_->state().playing ? " next" : "";
        if (toLive)
            std::snprintf(text, sizeof text, "LIVE  \xC2\xB7  PAT %02d%s", a.songPattern, when);
        else
            std::snprintf(text, sizeof text, "ARRANGEMENT%s", when);
        host_->showToast(text);
        publishSlots();
    }
    // Pad 1 bottom-left, pad 16 top-right (as on the unit).
    static RectF tile(int pad) noexcept
    {
        const float top = kArea.y + kHeadH, h = (kArea.h - kHeadH - kFootH - kGap * (kRows - 1)) / kRows;
        const float w = (kArea.w - kGap * (kCols - 1)) / kCols;
        const int col = pad % kCols, row = kRows - 1 - pad / kCols;
        return {kArea.x + (w + kGap) * static_cast<float>(col), top + (h + kGap) * static_cast<float>(row), w, h};
    }
    int setting(std::string_view key, int fallback) const
    {
        if (host_ == nullptr || host_->values().spec(key) == nullptr)
            return fallback;
        return static_cast<int>(std::lround(host_->values().get(key, 0)));
    }
    void store(std::string_view key, int value)
    {
        if (host_ != nullptr && host_->values().spec(key) != nullptr)
            host_->values().set(key, 0, static_cast<float>(value));
    }
    // The STEP / BAR lamps (SurfaceHost reads them on JAM): the patterns of the bank — playing white, queued
    // blinking, with notes dim in their COLOUR (amber without one).
    void publishSlots() const
    {
        auto& st = host_->state();
        const auto& v = view();
        st.screenStepPage = page_;
        st.screenStepSelected = v.livePlaying;
        st.screenStepLoaded = v.patternUsed;
        st.screenStepPlugins = 0;
        st.screenStepMidi = 0;
        st.screenStepQueued = v.liveQueued;
        st.screenStepColours = v.patternColour; // patterns with notes light dim in their COLOUR (Developer 2026-12-12)
    }

    ScreenHost* host_ = nullptr;
    mutable int current_ = 0; // the selected instrument (KEYS / SLICES)
    int page_ = 0;
    int held_ = -1; // the pad held (hold + STEP assigns), −1 = none
};

std::unique_ptr<Widget> makeJamBody(const ScreenSpec&, const BodyArgs& a)
{
    return std::make_unique<JamBody>(a);
}
} // namespace

void registerJam(ScreenRegistry& screens, BodyRegistry& bodies)
{
    bodies.add("Jam", &makeJamBody);
    screens.add(ScreenSpec {.id = "track.jam",
                            .title = "LIVE",
                            .parent = "home",
                            .body = BodyTemplate::Grid,
                            .contextBar = ContextBarKind::Menu,
                            .rail = {},
                            .bodyComponent = "Jam",
                            .strip = {"LIVE", {"", "", "", "", "", ""}, 0}});
}
} // namespace gui::screens
