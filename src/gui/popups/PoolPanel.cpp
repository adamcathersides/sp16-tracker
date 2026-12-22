// POOL (fork, tracker-first P2, DESIGN-v2 §2a): the instrument pool as a panel docked on the right of the body, over
// any screen — opened by the context bar's INSTRUMENT chip (tracker mode) or open("pool"). The 64 slots 01–64 (the
// STEP × BAR keys' slots) with a SMP / PLUG badge and the name; the selected slot (tracker.currentInstrument) is the
// current row (accent + ✓). SELECT turns the focus; push, or a tap on the focused row, makes it the selected slot and
// closes. Buttons act on the focused slot: LOAD (BROWSE into it: LOAD INSTRUMENT), EDIT (its INSTRUMENT MENU; an
// empty slot: LOAD), DUP (a copy in the next empty slot: trk.instDuplicate), CLEAR (a second tap confirms:
// trk.instClear). BACK, ✕, a tap outside or the SCENE key (tracker mode; its lamp is lit while open) closes. Reads the view "tracker" (TrackerView: names, kinds, states).
#include "core/Limits.h"
#include "deck/boards/sp16/Controls.h"
#include "gui/core/Layout.h"
#include "gui/core/Popup.h"
#include "gui/core/ScreenHost.h"
#include "gui/core/UiState.h"
#include "gui/popups/Popups.h"
#include "gui/screens/tracker/TrackerView.h"
#include "gui/theme/Draw.h"
#include "gui/widgets/Button.h"
#include "gui/widgets/ListRow.h"
#include "gui/widgets/Scrollbar.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

namespace gui::popups
{
namespace
{
namespace L = layout;
namespace tk = ::gui::tokens;
using Kind = hal::ControlEvent::Kind;

constexpr int kSlots = 64; // 01–64: STEP 1–16 × BAR 1–4
constexpr float kW = 464, kTitleH = 48, kButtonsH = 72, kRowH = 44;
constexpr RectF kPanel {L::canvasW - kW - 8, L::bodyY + 8, kW, L::bodyH - 16};
constexpr int kVisible = static_cast<int>((kPanel.h - kTitleH - kButtonsH) / kRowH);
constexpr int kButtons = 4;
enum Action : int
{
    kLoad,
    kEdit,
    kDup,
    kClear
};
constexpr std::string_view kLabels[kButtons] = {"LOAD", "EDIT", "DUP", "CLEAR"};
constexpr std::string_view kSetInstrument = "tracker.currentInstrument";

class PoolPanel final : public PopupWidget
{
public:
    explicit PoolPanel(ScreenHost& h) : PopupWidget(PopupSpec::Kind::List), host_(h)
    {
        current_ = std::clamp(static_cast<int>(std::lround(h.values().get(kSetInstrument, 0))), 0, kSlots - 1);
        focus_ = current_;
        scrollToFocus();
        h.state().poolOpen = true;
    }
    ~PoolPanel() override { host_.state().poolOpen = false; }
    void cancel() override { close(); }

    RectF bounds() const noexcept override { return place(kPanel); }

    void build(DrawList& dl, const UiContext& ctx) const override
    {
        const auto& p = ctx.palette;
        const auto b = bounds();
        const auto* v = view();
        draw::panel(dl, p, b);
        char title[48];
        std::snprintf(title, sizeof title, "POOL  \xC2\xB7  %d / %d USED", used(v), kSlots);
        draw::titleBand(dl, p, b, kTitleH, title, false, true, true);
        for (int i = 0; i < kVisible && first_ + i < kSlots; ++i)
        {
            const int slot = first_ + i;
            const RectF rr {b.x, b.y + kTitleH + kRowH * static_cast<float>(i), b.w, kRowH};
            const bool has = holds(v, slot);
            ListRowModel m;
            m.label = has ? std::string_view(v->instrumentNames[static_cast<std::size_t>(slot)].data()) : "\xE2\x80\x94";
            m.zebra = slot;
            m.focused = slot == focus_;
            m.current = slot == current_;
            m.labelX = 120;
            ListRow::draw(dl, ctx, rr, m);
            char number[12];
            std::snprintf(number, sizeof number, "%02d", (slot + 1) % 100);
            const float cy = rr.y + kRowH / 2;
            dl.text(rr.x + 24, cy, Align::Left, TextStyleId::BodyStrong, has ? p.text1 : p.text3, number);
            if (has)
            {
                const auto kind = v->instrumentKind[static_cast<std::size_t>(slot)];
                const bool plugin = kind == screens::TrackerView::InstrumentKind::Plugin;
                const bool midi = kind == screens::TrackerView::InstrumentKind::Midi; // 0.10.0
                const bool missing = v->instrumentState[static_cast<std::size_t>(slot)] == 3;
                dl.fill({rr.x + 60, cy - 12, 48, 24},
                        midi ? theme::mix(p.surface3, p.play, 0.35f) : plugin ? p.accentWeak : p.surface3, tk::radiusXs);
                dl.text(rr.x + 84, cy, Align::Centre, TextStyleId::Label, missing ? p.warn : p.text2,
                        missing ? "MISS" : midi ? "MIDI" : plugin ? "PLUG" : "SMP");
            }
        }
        if (kSlots > kVisible)
            Scrollbar::draw(dl, ctx, {b.x + b.w - 8, b.y + kTitleH + 4, 4, kRowH * kVisible - 8},
                            {static_cast<float>(kSlots), static_cast<float>(kVisible), static_cast<float>(first_)});
        const bool has = holds(v, focus_);
        for (int k = 0; k < kButtons; ++k)
        {
            ButtonModel bm;
            bm.label = k == kClear && armedClear_ == focus_ ? std::string_view("SURE?") : kLabels[k];
            bm.style = k == kClear ? ButtonStyle::Destructive : k == kLoad ? ButtonStyle::Primary : ButtonStyle::Plain;
            bm.disabled = (k == kDup || k == kClear) && ! has;
            Button::draw(dl, ctx, button(k), bm);
        }
    }

    bool handle(const hal::ControlEvent& e, UiContext&) override
    {
        if (e.control == sp16::Control::Selector && e.kind == Kind::Turn)
        {
            moveFocus(e.value);
            return true;
        }
        if (e.control == sp16::Control::SelectorPush && e.kind == Kind::Press)
        {
            select(focus_);
            return true;
        }
        if (e.control == sp16::Control::Back && e.kind == Kind::Press)
        {
            cancel();
            return true;
        }
        if (touch::isTouch(e) && e.value == touch::kDown)
        {
            const float x = touch::x(e), y = touch::y(e);
            const auto b = bounds();
            if (! contains(b, x, y))
            {
                cancel();
                return true;
            }
            if (y < b.y + kTitleH)
            {
                if (x >= b.x + b.w - 28 - kRowH / 2) // ✕
                    cancel();
                return true;
            }
            for (int k = 0; k < kButtons; ++k)
                if (contains(button(k), x, y))
                {
                    act(static_cast<Action>(k));
                    return true;
                }
            if (x >= b.x + b.w - kRowH / 2) // the scrollbar: a page up / down
            {
                moveFocus(y < b.y + kTitleH + kRowH * kVisible / 2 ? -kVisible : kVisible);
                return true;
            }
            const int r = static_cast<int>((y - b.y - kTitleH) / kRowH);
            if (r >= 0 && r < kVisible && first_ + r < kSlots)
            {
                const int slot = first_ + r;
                if (slot == focus_)
                    select(slot);
                else
                    focus(slot);
            }
            return true;
        }
        return false; // pads, steps, transport and the encoders keep working behind (UID-913)
    }

    bool textKey(TextKey k) override
    {
        switch (k)
        {
        case TextKey::Up: moveFocus(-1); return true;
        case TextKey::Down: moveFocus(1); return true;
        case TextKey::PageUp: moveFocus(-kVisible); return true;
        case TextKey::PageDown: moveFocus(kVisible); return true;
        case TextKey::Home: moveFocus(-kSlots); return true;
        case TextKey::End: moveFocus(kSlots); return true;
        case TextKey::Return: select(focus_); return true;
        case TextKey::Escape: cancel(); return true;
        default: return false;
        }
    }

    int focused() const noexcept { return focus_; }

private:
    const screens::TrackerView* view() const { return host_.viewAs<screens::TrackerView>("tracker"); }
    static bool holds(const screens::TrackerView* v, int slot) noexcept
    {
        return v != nullptr && slot >= 0 && slot < screens::TrackerView::kInstruments &&
               v->instrumentNames[static_cast<std::size_t>(slot)][0] != 0;
    }
    static int used(const screens::TrackerView* v) noexcept
    {
        int n = 0;
        for (int i = 0; i < kSlots; ++i)
            n += holds(v, i) ? 1 : 0;
        return n;
    }
    RectF button(int k) const noexcept
    {
        const auto b = bounds();
        constexpr float gap = 8, inset = 12;
        const float w = (b.w - 2 * inset - gap * (kButtons - 1)) / kButtons;
        return {b.x + inset + (w + gap) * static_cast<float>(k), b.y + b.h - kButtonsH + 8, w, kButtonsH - 20};
    }
    void focus(int slot)
    {
        focus_ = std::clamp(slot, 0, kSlots - 1);
        armedClear_ = -1;
        scrollToFocus();
    }
    void moveFocus(int detents) { focus(focus_ + detents); }
    void scrollToFocus()
    {
        if (focus_ - 1 < first_)
            first_ = std::max(0, focus_ - 1);
        if (focus_ + 1 >= first_ + kVisible)
            first_ = std::min(kSlots - kVisible, focus_ + 2 - kVisible);
        first_ = std::clamp(first_, 0, std::max(0, kSlots - kVisible));
    }
    void store(int slot)
    {
        current_ = slot;
        host_.values().set(kSetInstrument, 0, static_cast<float>(slot));
    }
    void close()
    {
        closed = true;
        host_.state().poolOpen = false;
    }
    // The selected slot: what the pads play and new notes get (as its STEP key).
    void select(int slot)
    {
        store(slot);
        close();
    }
    void act(Action a)
    {
        const int slot = focus_;
        const bool has = holds(view(), slot);
        switch (a)
        {
        case kLoad:
            store(slot);
            host_.state().browseInstrument = slot;
            close();
            host_.open("track.browseInstrument");
            return;
        case kEdit:
            store(slot);
            close();
            if (has)
                host_.open("instrument.menu"); // DESIGN-v2 §2b: the TRACK MENU of the instrument
            else
            {
                host_.state().browseInstrument = slot;
                host_.open("track.browseInstrument");
            }
            return;
        case kDup:
            if (! has)
                return;
            if (host_.command({"trk.instDuplicate", slot, kSlots, 0}))
            {
                char text[48];
                std::snprintf(text, sizeof text, "INS %02d copied", slot + 1);
                host_.showToast(text);
            }
            else
                host_.showToast("No empty slot to copy into");
            return;
        case kClear:
            if (! has)
                return;
            if (armedClear_ != slot) // the first tap asks
            {
                armedClear_ = slot;
                return;
            }
            armedClear_ = -1;
            host_.command({"trk.instClear", slot, 0, 0});
            return;
        }
    }

    ScreenHost& host_;
    int current_ = 0, focus_ = 0, first_ = 0;
    int armedClear_ = -1; // CLEAR asked once on this slot: the next tap clears it
};

std::unique_ptr<PopupWidget> makePool(const PopupSpec&, ScreenHost& h)
{
    return std::make_unique<PoolPanel>(h);
}
} // namespace

void registerPoolPanel(PopupRegistry& r)
{
    r.add({.kind = PopupSpec::Kind::List, .id = "pool", .title = "POOL", .create = &makePool});
}
} // namespace gui::popups
