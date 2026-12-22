// The CHANNEL menu and the INSTRUMENT MENU (fork, DESIGN-v2 §2b): freesp16's TRACK MENU panel (07-ui-design/screens/
// track-menu.md; UI-220…225, UID-650…666) on a track as a mixer channel or on the selected pool instrument.
//   - CHANNEL menu ("channel.menu", from the MIXER or a TRACKER header): the identity block (the track's number in its
//     colour, MUTED while muted, the MUTE MODE button toggling track.muteMode between SOUND = STOP SOUND and STEPS =
//     STOP STEPS, the name row) and the track's FX1 → FX2 → MIXER cards.
//   - INSTRUMENT MENU ("instrument.menu", from STEP again / POOL EDIT): the slot, SMP / PLUG, the name; a sample's
//     PLAYBACK → AMP ENVELOPE → FX1 → FX2 and LFO (its own FX / LFO: UiState::fxInstrument), header PHRASES · LIVE
//     SAMPLING · BROWSE · SAMPLING/EDIT; a plug-in's PLUGIN card (its page) and LOAD; a MIDI slot's (0.10.0) MIDI card
//     (its page), its own FX1 → FX2 and LFO (they run on its audio return), PHRASES and LOAD.
//   - First tap / rotary focus binds the strip to the focused item (UI-223, UID-155), the second tap or a push opens
//     it; BACK from a module page returns with the focus on that module (UI-009).
//   - A bypassed card is dimmed and opens like any other (fork; the stock unit does not open it, the manual p.36).
//   - Track name: the name row (the track's own name, else "TRACK nn") ends in a pencil. A tap on the row, or the
//     rotary on it and a push, opens the TRACK NAME dialog (≤ 16 characters, empty = no name of its own; the view
//     track.name, one undo step).
// The FX slots and the sample overview come through views (fx.slots, samples).
#include "deck/boards/sp16/Controls.h"
#include "gui/screens/effects/FxView.h"
#include "gui/screens/playback/SampleView.h"
#include "gui/screens/trackmenu/TrackNameView.h"

#include "gui/core/Feeds.h"
#include "gui/core/Layout.h"
#include "gui/core/Owners.h"
#include "gui/core/Popup.h"
#include "gui/core/Touch.h"
#include "gui/screens/Screens.h"
#include "gui/screens/TrackInfo.h"
#include "gui/theme/Draw.h"
#include "gui/theme/Glyphs.h"
#include "gui/widgets/Button.h"
#include "gui/widgets/ModuleCard.h"
#include "gui/widgets/TrackTile.h"

#include "params/Display.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>

namespace gui::screens
{
namespace
{
namespace tk = ::gui::tokens;
namespace L = layout;
namespace env = ::params::display::ampenv;
using Kind = hal::ControlEvent::Kind;
using Thumb = ModuleCardModel::Thumb;
constexpr int kCards = core::kKnobs; // the six module slots (one per knob column)

constexpr float kActionX[] = {584, 752, 920, 1088};
constexpr RectF kMuteMode {456, 170, 112, 28}; // the identity row's MUTE MODE button (≥ 44 lpx hit, kMuteModeHit)
constexpr RectF kMuteModeHit {448, 160, 128, 48};
// The name row: the item under the badges, the pencil at its right end; the focus ring is 4 lpx outside it,
// the hit area reaches down to the separator (the MUTE MODE button's hit area, checked first, keeps its overlap).
constexpr RectF kNameRow {28, 208, 544, 32}, kNameHit {24, 206, 552, 48};
constexpr RectF actionRect(int slot) noexcept
{
    return {kActionX[slot], 168, 160, 72};
}

// --- strips bound on focus (track-menu.md "Knob strip") ---
constexpr StripSpec kPlaybackStrip {"PLAYBACK",
                                    {"playback.pitch", "playback.start", "playback.loopStart", "playback.length",
                                     "playback.loop", "track.triggerMode"}};
constexpr StripSpec kAmpStrip {"AMP ENVELOPE",
                               {"env.velocity", "env.attack", "env.hold", "env.release", "track.triggerMode", "env.entryVelocity"}};
constexpr StripSpec kLfoStrip {"LFO", {"lfo.speed", "lfo.depth", "lfo.phase", "", "", ""}}, kMixerStrip {"MIXER", {}};
constexpr StripSpec kBrowseStrip {"BROWSE", {}}, kLiveStrip {"LIVE SAMPLING", {}}, kEditStrip {"SAMPLING/EDIT", {}},
    kMuteModeStrip {"MUTE MODE", {"track.muteMode", "", "", "", "", ""}}, kNameStrip {"TRACK NAME", {}};

// --- the six slots and four header actions (track-menu.md "The six slots per track type") ---
struct Card
{
    std::string_view id, title;
    Thumb thumb;
    std::string_view opens;
    const StripSpec* strip;
    bool disabled = false;
};
struct Action
{
    std::string_view label {}, opens {}; // empty label = no action in this slot
    const StripSpec* strip = nullptr;
};
struct Chain
{
    std::array<Card, kCards> cards;
    std::uint8_t links; // bit n = connector after slot n
    std::array<Action, 4> actions;
    int openFocus; // item focused when the screen opens: action slot
};
constexpr Card kNoCard {};
constexpr Card kPlayback {"playback", "PLAYBACK", Thumb::Wave, "track.playback", &kPlaybackStrip};
constexpr Card kAmp {"ampEnvelope", "AMP ENVELOPE", Thumb::Envelope, "track.ampEnvelope", &kAmpStrip};
constexpr Card kFx1 {"fx1", "FX1 : NONE", Thumb::Effect, "track.fx1", nullptr};
constexpr Card kFx2 {"fx2", "FX2 : NONE", Thumb::Effect, "track.fx2", nullptr};
constexpr Card kMixer {"mixer", "MIXER", Thumb::None, {}, &kMixerStrip, true};
constexpr Card kLfo {"lfo", "LFO", Thumb::Lfo, "track.lfo", &kLfoStrip};

// The INSTRUMENT MENU: PLAYBACK / AMP ENV edit the instrument through ModelParamSource; BROWSE / SAMPLING / LIVE
// SAMPLING load into its slot; no MIXER (the track is the mixer channel). FX1 / FX2 are the instrument's own
// (UiState::fxInstrument: the FX pages edit them; the engine runs them in the lane of the track that plays it, before
// the track's FX); its LFO too (the LFO page and knobs edit it; FX1 / FX2 targets are its own).
constexpr Card kInsFx1 {"insFx1", "FX1 \xC2\xB7 COMING", Thumb::Effect, {}, nullptr, true};
constexpr Card kInsFx2 {"insFx2", "FX2 \xC2\xB7 COMING", Thumb::Effect, {}, nullptr, true};
constexpr Card kInsLfo {"insLfo", "LFO \xC2\xB7 COMING", Thumb::Lfo, {}, nullptr, true};
constexpr Card kInsPlugin {"insPlugin", "PLUGIN", Thumb::Keys, "track.instrument", nullptr};
constexpr Card kInsMidi {"insMidi", "MIDI", Thumb::Keys, "track.instrument", nullptr}; // 0.10.0: its page
// The CHANNEL menu: the track as a mixer channel — its own FX1 / FX2 and its MIXER settings.
constexpr Chain kChannelChain {{kNoCard, kNoCard, kFx1, kFx2, kMixer, kNoCard}, 0b0100, {}, 6};
constexpr Chain kInstrumentChains[3] = {
    // A sample instrument.
    {{kPlayback, kAmp, kFx1, kFx2, kNoCard, kLfo},
     0b0111,
     {Action {"PHRASES", "track.instrument", nullptr},
      Action {"LIVE SAMPLING", "sampling.live", &kLiveStrip}, // the take into the slot
      Action {"BROWSE", "track.browse", &kBrowseStrip},
      Action {"SAMPLING/EDIT", "sampling.edit", &kEditStrip}},
     2},
    // A plug-in instrument: its page (OUT TRK, the plug-in's parameters) from the PLUGIN card.
    {{kInsPlugin, kInsFx1, kInsFx2, kNoCard, kNoCard, kInsLfo},
     0b0011,
     {Action {"PHRASES", "track.instrument", nullptr}, Action {}, Action {"LOAD", "track.browseInstrument", nullptr},
      Action {}},
     4},
    // A MIDI instrument (0.10.0, design §6.5 / §6.6): its page from the MIDI card; its own FX1 / FX2 and LFO run on
    // its audio return (the instrument FX pages, as a sample's); no PLAYBACK / SET SLICE / AMP ENV / SAMPLING.
    {{kInsMidi, kFx1, kFx2, kNoCard, kNoCard, kLfo},
     0b0011,
     {Action {"PHRASES", "track.instrument", nullptr}, Action {}, Action {"LOAD", "track.browseInstrument", nullptr},
      Action {}},
     4},
};

// Focus items: 0–3 header actions, 4–9 cards, 10 the MUTE MODE button, 11 the name row. The rotary visits them in
// screen order: the MUTE button and the name row (left of the header actions) first.
constexpr int kCard0 = 4, kCardEnd = kCard0 + kCards, kMuteItem = kCardEnd, kNameItem = kCardEnd + 1,
              kLastItem = kNameItem;
constexpr int kFocusOrder[] = {kMuteItem, kNameItem, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9};

class TrackPanel final : public Widget
{
public:
    TrackPanel(const BodyArgs& a, bool instrument) noexcept : host_(a.host), instrument_(instrument)
    {
        if (host_ != nullptr)
        {
            lastPlugin_ = kindOf(host_->state());
            focus_ = s_returnFocus >= 0 && focusable(s_returnFocus) ? s_returnFocus : chain().openFocus;
            s_returnFocus = -1;
            boundFocus_ = -2;
        }
    }
    RectF bounds() const noexcept override { return {16, L::contentTop, 1248, L::contentH}; }

    void build(DrawList& dl, const UiContext& ctx) const override
    {
        if (host_ == nullptr)
            return;
        auto& h = *host_;
        const auto& p = ctx.palette;
        const int t = h.state().selectedTrack;
        if (instrument_ && kindOf(h.state()) != lastPlugin_)
        {
            lastPlugin_ = kindOf(h.state());
            focus_ = chain().openFocus;
        }
        // DESIGN-v2 §2b: the FX pages opened from here edit the instrument's own FX (INSTRUMENT MENU) or the track's.
        h.state().fxInstrument = instrument_ ? std::max(0, h.state().pool) : -1;
        bindFocused();
        const auto colour = instrument_ ? p.accent : theme::trackColour(padColour(h, t));
        dl.fill({16, L::contentTop, 1248, L::contentH}, p.surface1, tk::radiusM);
        dl.stroke({16, L::contentTop, 1248, L::contentH}, colour, tk::borderTrackFrame, tk::radiusM);
        draw::hline(dl, 32, 1248, 256, p.border);
        if (instrument_)
            instrumentIdentity(dl, ctx, colour);
        else
            identity(dl, ctx, t, colour);
        const auto& c = chain();
        for (int s = 0; s < 4; ++s)
            action(dl, ctx, s, c.actions[static_cast<std::size_t>(s)], focus_ == s);
        for (int s = 0; s < kCards; ++s)
            ModuleCard::draw(dl, ctx, card(s, colour));
        for (int s = 0; s < kCards - 1; ++s)
            if (c.links & (1u << s))
                ModuleCard::connector(dl, ctx, s);
    }

    bool dirty(double) const override
    {
        return host_ != nullptr && host_->feeds().position(host_->state().selectedTrack) >= 0;
    }

    bool handle(const hal::ControlEvent& e, UiContext&) override
    {
        if (host_ == nullptr)
            return false;
        if (e.control == sp16::Control::Selector && e.kind == Kind::Turn)
        {
            moveFocus(e.value);
            return true;
        }
        if (e.control == sp16::Control::SelectorPush && e.kind == Kind::Press)
        {
            activate(focus_);
            return true;
        }
        if (! touch::isTouch(e) || e.value != touch::kDown)
            return false;
        const float x = touch::x(e), y = touch::y(e);
        for (int i = 0; i <= kLastItem; ++i)
            if (focusable(i) && contains(itemRect(i), x, y))
            {
                // The name row (its dialog) opens on the first tap.
                const bool card = i >= kCard0 && i != kNameItem;
                if (card && focus_ != i) // first tap focuses and binds the strip (UI-223)
                    focus_ = i;
                else
                    activate(i); // buttons act on the first tap, cards on the second (UID-155)
                return true;
            }
        return contains(bounds(), x, y);
    }

private:
    static inline int s_returnFocus = -1; // rt-ok: message thread; the module page opened last (BACK lands on it)

    const Chain& chain() const noexcept
    {
        if (! instrument_)
            return kChannelChain;
        return kInstrumentChains[host_ != nullptr ? kindOf(host_->state()) : 0];
    }
    // The INSTRUMENT MENU's chain: 0 a sample, 1 a plug-in, 2 a MIDI slot.
    static int kindOf(const UiState& st) noexcept { return st.poolMidi ? 2 : st.poolPlugin ? 1 : 0; }
    UiState& state() const noexcept { return host_->state(); }
    static RectF itemRect(int i) noexcept
    {
        return i < kCard0           ? actionRect(i)
               : i == kMuteItem   ? kMuteModeHit
               : i == kNameItem   ? kNameHit
                                  : ModuleCard::rect(i - kCard0);
    }
    bool focusable(int i) const noexcept
    {
        const auto& c = chain();
        if (i < 0 || i > kLastItem)
            return false;
        if (i == kMuteItem || i == kNameItem)
            return ! instrument_; // an instrument has no mute mode; its name comes from its sample / plug-in
        if (i < kCard0)
            return ! c.actions[static_cast<std::size_t>(i)].label.empty();
        const auto& cd = c.cards[static_cast<std::size_t>(i - kCard0)];
        return ! cd.id.empty() && ! cd.disabled;
    }
    void moveFocus(int d)
    {
        constexpr int n = static_cast<int>(std::size(kFocusOrder));
        int at = 0; // focus_'s place in kFocusOrder
        while (at < n && kFocusOrder[at] != focus_)
            ++at;
        if (at == n)
            at = 0;
        for (int k = 0; k < std::abs(d); ++k)
        {
            int next = at;
            do
                next += d > 0 ? 1 : -1;
            while (next >= 0 && next < n && ! focusable(kFocusOrder[next]));
            if (next < 0 || next >= n)
                break;
            at = next;
        }
        focus_ = kFocusOrder[at];
    }

    static bool isFx(std::string_view id) noexcept { return id == "fx1" || id == "fx2"; }
    static FxSlot fxSlot(std::string_view id) noexcept { return id == "fx1" ? FxSlot::Fx1 : FxSlot::Fx2; }
    const FxSlotView& fxView(FxSlot s) const noexcept { return fxSlotOf(host_->viewAs<FxSlotsView>("fx.slots"), s); }

    const StripSpec* stripOf(int i) const
    {
        const auto& c = chain();
        if (i < 0)
            return nullptr;
        if (i < kCard0)
            return c.actions[static_cast<std::size_t>(i)].strip;
        if (i == kMuteItem)
            return &kMuteModeStrip;
        if (i == kNameItem)
            return &kNameStrip;
        const auto& cd = c.cards[static_cast<std::size_t>(i - kCard0)];
        if (isFx(cd.id))
            return fxStrip(fxSlot(cd.id));
        return cd.strip;
    }
    // A FX card's strip is the slot's effect's six knobs (as on the FX page, UID-125: the synced forms while SYNC is
    // on), double-buffered so a rebind is a new source for the shell.
    const StripSpec* fxStrip(FxSlot slot) const
    {
        const auto& v = fxView(slot);
        fxStripIndex_ ^= 1;
        auto& strip = fxStrips_[static_cast<std::size_t>(fxStripIndex_)];
        strip = {fxTab(slot), {}, 0};
        if (! fxIsNone(v.effect))
            strip.columns = v.columns;
        return &strip;
    }
    // A FX card follows its slot: a new effect or a SYNC change rebinds the strip while the card stays focused.
    std::uint32_t fxKey() const noexcept
    {
        if (focus_ < kCard0 || focus_ >= kCardEnd || ! isFx(chain().cards[static_cast<std::size_t>(focus_ - kCard0)].id))
            return 0;
        const auto* v = host_->viewAs<FxSlotsView>("fx.slots");
        return v == nullptr ? 0 : v->changes + 1;
    }
    void bindFocused() const
    {
        const auto key = fxKey();
        if (focus_ == boundFocus_ && key == boundFx_)
            return;
        boundFocus_ = focus_;
        boundFx_ = key;
        host_->bindStrip(stripOf(focus_));
    }
    // UI-221: the bypass of a card (a parameter or an FX slot); empty = none.
    std::string_view bypassId(int i) const noexcept
    {
        if (i < kCard0 || i >= kCardEnd)
            return {};
        const auto id = chain().cards[static_cast<std::size_t>(i - kCard0)].id;
        if (id == "playback")
            return "playback.bypass";
        if (id == "ampEnvelope")
            return "env.bypass";
        if (isFx(id))
            return id;
        if (id == "lfo")
            return "lfo.bypass";
        return {};
    }
    bool bypassedCard(int i) const
    {
        const auto id = bypassId(i);
        if (isFx(id))
            return fxView(fxSlot(id)).bypass;
        return ! id.empty() && trackFlag(*host_, id, state().selectedTrack);
    }
    void activate(int i)
    {
        if (! focusable(i))
            return;
        focus_ = i;
        const auto& c = chain();
        const int t = state().selectedTrack;
        if (i == kMuteItem) // MUTE MODE: STOP SOUND ↔ STOP STEPS
        {
            setTrackParam(*host_, "track.muteMode", t, trackFlag(*host_, "track.muteMode", t) ? 0.0f : 1.0f);
            return;
        }
        if (i == kNameItem)
        {
            askName();
            return;
        }
        if (i < kCard0)
        {
            const auto& a = c.actions[static_cast<std::size_t>(i)];
            if (a.opens == "track.browseInstrument") // LOAD INSTRUMENT into the instrument's slot
                state().browseInstrument = std::max(0, state().pool);
            if (! a.opens.empty())
                host_->open(a.opens);
            return;
        }
        // Fork (Developer, 2026-12-09): a bypassed module opens too (the stock unit refuses, the manual p.36); its page
        // and the card's dimmed look say it is bypassed.
        const auto opens = c.cards[static_cast<std::size_t>(i - kCard0)].opens;
        if (! opens.empty() && host_->open(opens))
            s_returnFocus = i; // BACK returns with the focus on this module
    }

    // TRACK NAME: the dialog of the name row (the shell's Dialog + keyboard, as SCENE NAME).
    void askName()
    {
        const int scene = state().scene - 1, track = (state().selectedTrack - 1) & (core::kTracks - 1);
        DialogRequest r;
        r.title = "TRACK NAME";
        char prompt[24]; // lint-ok: a text buffer ("TRACK 16")
        std::snprintf(prompt, sizeof prompt, "TRACK %02d", track + 1);
        r.prompt = prompt;
        r.text = std::string(state().tracks[static_cast<std::size_t>(track)].ownName);
        char hint[64];
        std::snprintf(hint, sizeof hint, "Up to %d characters. Empty = TRACK %02d.", kTrackNameMax, track + 1);
        r.hint = hint;
        r.buttons = {{"CANCEL", ButtonStyle::Plain}, {"OK", ButtonStyle::Primary}};
        r.allowEmpty = true; // OK on an empty field: the plain TRACK nn again
        r.validate = [](std::string_view t) -> std::string
        {
            int chars = 0;
            for (const char c : t)
                chars += (static_cast<unsigned char>(c) & 0xC0u) != 0x80u ? 1 : 0; // lint-ok: UTF-8 lead bytes
            return chars > kTrackNameMax ? "Too long" : std::string();
        };
        r.onResult = [h = host_, scene, track](int button, std::string_view text)
        {
            const auto* v = h->viewAs<TrackNameView>(kTrackNameView);
            if (button == 1 && v != nullptr && v->setName)
                v->setName(scene, track, text);
        };
        host_->showDialog(std::move(r));
    }

    ModuleCardModel card(int s, std::uint32_t colour) const
    {
        const auto& cd = chain().cards[static_cast<std::size_t>(s)];
        ModuleCardModel m;
        m.slot = s;
        m.colour = colour;
        if (cd.id.empty())
        {
            m.state = ModuleCardModel::State::Empty;
            return m;
        }
        m.title = cd.title;
        const auto& st = state();
        if (isFx(cd.id)) // "FX1 : DELAY" — the effect the slot holds (hardware feedback)
        {
            const auto slot = fxSlot(cd.id);
            const auto& v = fxView(slot);
            const bool none = fxIsNone(v.effect);
            auto& buf = fxTitle_[slot == FxSlot::Fx1 ? 0 : 1];
            const auto name = none ? std::string_view("NONE") : (v.name.empty() ? v.effect : v.name);
            std::snprintf(buf.data(), buf.size(), "%.*s : %.*s", static_cast<int>(fxTab(slot).size()),
                          fxTab(slot).data(), static_cast<int>(name.size()), name.data());
            m.title = buf.data();
            m.effect = none ? std::string_view {} : (v.icon.empty() ? v.effect : v.icon);
        }
        m.thumb = cd.thumb;
        m.state = cd.disabled           ? ModuleCardModel::State::Disabled
                  : focus_ == kCard0 + s ? ModuleCardModel::State::Focused
                                         : ModuleCardModel::State::Rest;
        const int t = st.selectedTrack;
        if (cd.thumb == Thumb::Wave)
        {
            view_ = sampleOf(*host_, t);
            if (! view_.empty())
            {
                m.wave = view_.overview;
                const double frames = static_cast<double>(view_.frames);
                const double start = std::clamp(static_cast<double>(trackParam(*host_, "playback.start", t)), 0.0,
                                                frames);
                const double len =
                    static_cast<double>(trackParam(*host_, "playback.length", t, static_cast<float>(frames)));
                m.waveFrom = start; // START is in frames (GRID SNAP only snaps the PLAYBACK flags)
                m.waveTo = std::min(frames, m.waveFrom + (len > 0 ? len : frames));
                const float pos = host_->feeds().position(t);
                if (pos >= 0)
                    m.playhead = static_cast<float>((static_cast<double>(pos) * frames - m.waveFrom) /
                                                    std::max(1.0, m.waveTo - m.waveFrom));
            }
        }
        else if (cd.thumb == Thumb::Envelope)
        {
            const auto ia = env::clampIndex(env::EnvStage::Attack, trackParam(*host_, "env.attack", t));
            const auto ih = env::clampIndex(env::EnvStage::Hold, trackParam(*host_, "env.hold", t, 128));
            const auto ir = env::clampIndex(env::EnvStage::Release, trackParam(*host_, "env.release", t));
            auto& e = m.envelope;
            e.attackS = env::envSeconds(env::EnvStage::Attack, ia, false, 120);
            e.holdInf = env::isInfinite(env::EnvStage::Hold, ih);
            e.releaseInf = env::isInfinite(env::EnvStage::Release, ir);
            e.holdS = e.holdInf ? 0 : env::envSeconds(env::EnvStage::Hold, ih, false, 120);
            e.releaseS = e.releaseInf ? 0 : env::envSeconds(env::EnvStage::Release, ir, false, 120);
            e.windowS = EnvelopeEditor::fitWindow(e);
        }
        m.bypassed = bypassedCard(kCard0 + s);
        return m;
    }

    // The INSTRUMENT MENU's identity block: the slot (01–64), SMP / PLUG, the name.
    void instrumentIdentity(DrawList& dl, const UiContext& ctx, std::uint32_t colour) const
    {
        const auto& p = ctx.palette;
        const auto& st = state();
        char number[8];
        std::snprintf(number, sizeof number, "%02d", (std::max(0, st.pool) + 1) % 100);
        dl.fill({32, 172, 40, 24}, colour, tk::radiusXs);
        dl.text(52, 185, Align::Centre, TextStyleId::Label, p.onAccent, number);
        const std::string_view kind = st.poolMidi ? "MIDI" : st.poolPlugin ? "PLUG" : "SMP";
        dl.fill({80, 173, 48, 22}, st.poolMidi ? theme::mix(p.surface3, p.play, 0.35f) : p.surface3, tk::radiusXs);
        dl.text(104, 185, Align::Centre, TextStyleId::Caption, p.text2, kind);
        const auto name = st.poolName.view();
        char buf[96];
        dl.text(32, 224, Align::Left, TextStyleId::Title, name.empty() ? p.text3 : p.text1,
                name.empty() ? std::string_view("EMPTY \xC2\xB7 BROWSE loads a sample here")
                             : TrackTile::middleTruncate(name, 520, TextStyleId::Title, ctx.measure, buf, sizeof buf));
    }

    // The CHANNEL menu's identity block: the track's number in its colour, MUTED while muted, MUTE MODE, the name row.
    void identity(DrawList& dl, const UiContext& ctx, int t, std::uint32_t colour) const
    {
        const auto& p = ctx.palette;
        const auto& s = state().tracks[static_cast<std::size_t>((t - 1) & (core::kTracks - 1))];
        char number[4];
        std::snprintf(number, sizeof number, "%02d", t % 100);
        dl.fill({32, 172, 40, 24}, colour, tk::radiusXs);
        dl.text(52, 185, Align::Centre, TextStyleId::Label, p.onAccent, number);
        if (s.muted)
        {
            constexpr std::string_view kMuted = "MUTED";
            const float w = (ctx.measure ? ctx.measure(TextStyleId::Caption, kMuted) : 40.0f) + 16;
            dl.fill({80, 173, w, 22}, p.surface3, tk::radiusXs);
            dl.text(80 + w / 2, 185, Align::Centre, TextStyleId::Caption, p.text2, kMuted);
        }
        muteModeButton(dl, ctx, t);
        nameRow(dl, ctx, t, s);
    }

    // The name row: the track's own name in title (else "TRACK nn" in text-3), the pencil at the right end (text-2,
    // accent while focused) and the ring.
    void nameRow(DrawList& dl, const UiContext& ctx, int t, const TrackSummary& s) const
    {
        const auto& p = ctx.palette;
        const bool focused = focus_ == kNameItem;
        constexpr float kPencil = 24, kPencilX = 540, kGap = 12;
        const float room = kPencilX - kGap - 32; // the name ends before the pencil
        char buf[96];
        if (s.ownName.empty())
        {
            std::snprintf(buf, sizeof buf, "TRACK %02d", t);
            dl.text(32, 224, Align::Left, TextStyleId::Title, p.text3, buf);
        }
        else
            dl.text(32, 224, Align::Left, TextStyleId::Title, p.text1,
                    TrackTile::middleTruncate(s.ownName, room, TextStyleId::Title, ctx.measure, buf, sizeof buf));
        glyph::draw(dl, glyph::Kind::Edit, kPencilX, 224 - kPencil / 2, kPencil, focused ? p.accent : p.text2);
        if (focused)
            draw::focusRing(dl, p, kNameRow, tk::radiusS);
    }

    // MUTE MODE: "MUTE" and the mode, SOUND (default) in text-1, STEPS in accent (the MIXER's MUTE colour); the focus
    // ring while the rotary is on it.
    void muteModeButton(DrawList& dl, const UiContext& ctx, int t) const
    {
        const auto& p = ctx.palette;
        const bool steps = trackFlag(*host_, "track.muteMode", t);
        const auto& r = kMuteMode;
        dl.fill(r, p.surface2, tk::radiusS);
        if (steps)
            dl.stroke(r, p.accent, 1, tk::radiusS);
        const float cy = r.y + r.h / 2;
        // Both in Caption while they fit the button with a 4 lpx gap; the mode alone (centred) when not.
        const auto mode = steps ? std::string_view("STEPS") : std::string_view("SOUND");
        const auto w = [&ctx](std::string_view s) { return ctx.measure ? ctx.measure(TextStyleId::Caption, s) : 0.0f; };
        if (w("MUTE") + w(mode) + 20 <= r.w)
        {
            dl.text(r.x + 8, cy, Align::Left, TextStyleId::Caption, p.text3, "MUTE");
            dl.text(r.x + r.w - 8, cy, Align::Right, TextStyleId::Caption, steps ? p.accent : p.text1, mode);
        }
        else
            dl.text(r.x + r.w / 2, cy, Align::Centre, TextStyleId::Caption, steps ? p.accent : p.text1, mode);
        if (focus_ == kMuteItem)
            draw::focusRing(dl, p, r, tk::radiusS);
    }

    void action(DrawList& dl, const UiContext& ctx, int slot, const Action& a, bool focused) const
    {
        if (a.label.empty())
            return;
        const auto r = actionRect(slot);
        Button::draw(dl, ctx, r, {a.label, ButtonStyle::Plain, false, false, focused});
        if (focused)
            ModuleCard::cornerTriangle(dl, r, ctx.palette.accent);
    }

    ScreenHost* host_;
    mutable int focus_ = 2, boundFocus_ = -2;
    mutable std::uint32_t boundFx_ = 0;
    mutable std::array<StripSpec, 2> fxStrips_ {};
    mutable int fxStripIndex_ = 0;
    mutable std::array<std::array<char, 40>, 2> fxTitle_ {};
    mutable SampleView view_ {};
    bool instrument_ = false;         // the INSTRUMENT MENU (the selected pool instrument), else the CHANNEL menu
    mutable int lastPlugin_ = 0; // the instrument kind (kindOf) the chain was focused for
};

std::unique_ptr<Widget> makeTrackPanel(const ScreenSpec& spec, const BodyArgs& a)
{
    return std::make_unique<TrackPanel>(a, spec.id == "instrument.menu");
}
} // namespace

void registerTrackMenu(ScreenRegistry& screens, BodyRegistry& bodies)
{
    bodies.add("ModuleCard", &makeTrackPanel);
    // Fork, P4: freesp16's TRACK MENU (a track's sound) went — the INSTRUMENT MENU and the CHANNEL menu remain.
    // Fork, tracker-first (DESIGN-v2 §2b): the selected track as a mixer channel (its FX1 / FX2, MIXER).
    screens.add(ScreenSpec {.id = "channel.menu",
                            .title = "CHANNEL",
                            .parent = "mixer",
                            .body = BodyTemplate::Full,
                            .contextBar = ContextBarKind::TrackContext,
                            .rail = {},
                            .bodyComponent = "ModuleCard",
                            .strip = {"CHANNEL", {}}});
    // Fork, tracker-first (DESIGN-v2 §2b): the same panel on the selected pool instrument.
    screens.add(ScreenSpec {.id = "instrument.menu",
                            .title = "INSTRUMENT MENU",
                            .parent = "home",
                            .body = BodyTemplate::Full,
                            .contextBar = ContextBarKind::TrackContext,
                            .rail = {},
                            .bodyComponent = "ModuleCard",
                            .strip = {"INSTRUMENT", {}}});
}
} // namespace gui::screens
