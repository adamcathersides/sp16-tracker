#include "domain/Performer.h"

#include "edit/CommandBus.h"
#include "edit/Commands.h"
#include "engine/EngineEvent.h"
#include "engine/bridge/EngineBridge.h"
#include "engine/seq/ScenePatternSwitcher.h"
#include "model/MusicTime.h"
#include "model/Project.h"
#include "model/RibbonLaw.h"
#include "model/Scales.h"
#include "params/Params.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace domain
{
namespace
{
using engine::TransportCmd;
using engine::bridge::ControlId;
using params::ParamId;

static_assert(static_cast<int>(PadMode::Scale) == static_cast<int>(engine::notes::PadMode::Scale) &&
              static_cast<int>(PadMode::Track) == static_cast<int>(engine::notes::PadMode::Track) &&
              static_cast<int>(PadMode::Mute) == static_cast<int>(engine::notes::PadMode::Mute) &&
              static_cast<int>(PadMode::Slice) == static_cast<int>(engine::notes::PadMode::Slice));

int wrap(int v, int n) noexcept { return ((v % n) + n) % n; }
core::SceneIndex sceneOf(int s) noexcept { return core::SceneIndex {wrap(s, core::kScenes)}; }
core::TrackIndex trackOf(int t) noexcept { return core::TrackIndex {wrap(t, core::kTracks)}; }
core::Scope scopeOf(int s, int t) noexcept { return core::Scope::ofTrack(sceneOf(s), trackOf(t)); }

const model::Track& trackAt(const model::Project& p, int s, int t) noexcept
{
    return p.scenes[static_cast<std::size_t>(wrap(s, core::kScenes))].tracks[static_cast<std::size_t>(wrap(t, core::kTracks))];
}
std::unique_ptr<edit::Command> setBool(ParamId id, int s, int t, bool on)
{
    return std::make_unique<edit::SetParam>(id, scopeOf(s, t), on ? 1.0 : 0.0, edit::Coalesce::No);
}
} // namespace

Performer::Performer(edit::CommandBus& bus, engine::bridge::EngineBridge* bridge)
    : bus_(bus), bridge_(bridge), tap_(std::make_unique<model::musictime::TapTempo>())
{
}

Performer::~Performer() = default;

// ---- touch strip, MAIN VOLUME -------------------------------------------------------------------------------------

void Performer::nextStripMode() noexcept
{
    stripMode_ = static_cast<int>(model::ribbon::nextMode(static_cast<model::ribbon::Mode>(stripMode_))); // RIB-001
    stripHold_ = false; // RIB-005: a MODE change cancels HOLD (the engine's ribbon does the same)
    stripLatched_ = -1;
    if (bridge_ != nullptr)
        bridge_->control(ControlId::RibbonMode, static_cast<float>(stripMode_));
}

void Performer::toggleStripHold() noexcept
{
    stripHold_ = ! stripHold_;
    if (! stripHold_)
        stripLatched_ = -1;
    if (bridge_ != nullptr)
        bridge_->control(ControlId::RibbonHold, 0.0f, stripHold_);
}

void Performer::strip(int position, bool contact) noexcept
{
    const int p = model::ribbon::clampPosition(position);
    if (contact)
        stripPos_ = p;
    else if (stripContact_ && stripHold_)
        stripLatched_ = stripPos_; // HOLD keeps the last value and its LEDs (RIB-005)
    stripContact_ = contact;
    if (bridge_ != nullptr)
        bridge_->control(ControlId::RibbonStrip, static_cast<float>(stripPos_), contact);
}

void Performer::setStripApplyTo(int applyTo) noexcept
{
    const int v = std::clamp(applyTo, 0, static_cast<int>(model::ribbon::ApplyTo::AllTracks));
    if (v == stripApplyTo_)
        return;
    stripApplyTo_ = v;
    if (bridge_ != nullptr)
        bridge_->control(ControlId::RibbonApplyTo, static_cast<float>(v));
}

void Performer::setMainVolume(int value) noexcept
{
    const int v = std::clamp(value, 0, 1023);
    if (v == mainVolume_)
        return;
    mainVolume_ = v;
    if (bridge_ != nullptr)
        bridge_->control(ControlId::MainKnob, static_cast<float>(v));
}

int Performer::stripPosition() const noexcept
{
    return stripContact_ ? stripPos_ : (stripHold_ ? stripLatched_ : -1);
}

std::uint8_t Performer::stripLeds() const noexcept
{
    const int p = stripPosition();
    return model::ribbon::ledMask(static_cast<model::ribbon::Mode>(stripMode_), p < 0 ? 0 : p, p >= 0);
}

// ---- pads ---------------------------------------------------------------------------------------------------------

int Performer::padPress(int pad, int rawVelocity) noexcept
{
    if (pad < 0 || pad >= core::kPads || bridge_ == nullptr)
        return 0;
    const int v = padVelocity(rawVelocity, feel_);
    if (v <= 0 || direct_)
        return v;
    engine::notes::LiveNote n;
    n.pad = static_cast<std::int8_t>(pad);
    n.track = static_cast<std::uint8_t>(pad);
    n.velocity = static_cast<std::uint8_t>(v);
    return bridge_->postNote(n) ? v : 0;
}

void Performer::padRelease(int pad) noexcept
{
    if (pad < 0 || pad >= core::kPads || bridge_ == nullptr || direct_)
        return;
    engine::notes::LiveNote n;
    n.pad = static_cast<std::int8_t>(pad);
    n.track = static_cast<std::uint8_t>(pad);
    n.velocity = 0; // the engine releases the note the press started, whatever the mode is now
    bridge_->postNote(n);
}

void Performer::setPadMode(PadMode m) noexcept
{
    mode_ = m;
    if (bridge_ != nullptr)
        bridge_->control(ControlId::PadMode, static_cast<float>(silent_ ? PadMode::Mute : m)); // MUTE: no sound
}

void Performer::setPadsSilent(bool silent) noexcept
{
    if (silent == silent_)
        return;
    silent_ = silent;
    setPadMode(mode_);
}

void Performer::setSelected(int track) noexcept
{
    selected_ = wrap(track, core::kTracks);
    if (bridge_ != nullptr)
        bridge_->control(ControlId::SelectedTrack, 0.0f, false, selected_);
}

void Performer::setShift(bool held) noexcept
{
    if (held == shift_)
        return;
    shift_ = held;
    if (bridge_ != nullptr)
        bridge_->control(ControlId::Shift, 0.0f, held);
}

// ---- transport ----------------------------------------------------------------------------------------------------

void Performer::transportCmd(int kind, double value) noexcept
{
    postedAt_ = feedBlocks_;
    if (bridge_ != nullptr)
        bridge_->transport(static_cast<TransportCmd::Kind>(kind), value);
}

void Performer::play()
{
    switch (state_)
    {
    case TransportState::Stopped:
        transportCmd(TransportCmd::Play, 0.0);
        state_ = TransportState::Playing;
        break;
    case TransportState::Playing:
        transportCmd(TransportCmd::Pause, 0.0); // PLAY while playing pauses (SEQ-006)
        state_ = TransportState::Paused;
        break;
    case TransportState::Paused:
        transportCmd(TransportCmd::Continue, 0.0);
        state_ = TransportState::Playing;
        break;
    }
}

void Performer::stop()
{
    // STOP returns to step 1 and cuts loops; pressed again while stopped it cuts the remaining voices and FX tails.
    if (state_ == TransportState::Stopped)
        transportCmd(TransportCmd::HardStop, 0.0);
    else
        transportCmd(TransportCmd::Stop, 1.0);
    state_ = TransportState::Stopped;
}

std::optional<double> Performer::tap(double nowMs)
{
    const auto bpm = tap_->tap(nowMs);
    if (! bpm)
        return std::nullopt;
    const double b = model::musictime::clampBpm(*bpm);
    bus_.execute(std::make_unique<edit::SetParam>(ParamId::ProjectTempo, core::Scope::project(), b));
    return b;
}

void Performer::nudge(int direction, bool held) noexcept
{
    const int dir = direction > 0 ? 1 : (direction < 0 ? -1 : 0);
    int next = nudge_;
    if (held)
        next = dir;
    else if (nudge_ == dir)
        next = 0; // releasing the other side's key keeps the held one
    if (next == nudge_)
        return;
    nudge_ = next;
    if (bridge_ != nullptr)
        bridge_->control(ControlId::Nudge, static_cast<float>(nudge_));
}

void Performer::observe(bool playing, int scene, std::uint64_t blocks) noexcept
{
    feedBlocks_ = blocks;
    if (blocks == 0)
        return; // no engine block yet: the model's current scene / pattern count
    feedScene_ = wrap(scene, core::kScenes);
    if (blocks < postedAt_ + kSettleBlocks)
        return; // the engine may not have seen our last command yet
    if (playing && (state_ == TransportState::Stopped || state_ == TransportState::Paused))
        state_ = TransportState::Playing; // started elsewhere (MIDI START, a project open)
    else if (! playing && state_ == TransportState::Playing)
        state_ = TransportState::Stopped; // stopped elsewhere
}

// ---- scenes ------------------------------------------------------------------------------------------------------

int Performer::currentScene() const noexcept
{
    return feedScene_ >= 0 ? feedScene_ : wrap(bus_.project().settings.currentScene, core::kScenes);
}

// ---- edits --------------------------------------------------------------------------------------------------------

bool Performer::toggleMute(int scene, int track)
{
    const bool on = trackAt(bus_.project(), scene, track).mute;
    bus_.execute(setBool(ParamId::TrackMute, scene, track, ! on));
    return true;
}

bool Performer::toggleSolo(int scene, int track)
{
    const bool on = trackAt(bus_.project(), scene, track).solo;
    bus_.execute(setBool(ParamId::TrackSolo, scene, track, ! on));
    return true;
}

bool Performer::armMutes(int scene, std::uint16_t picked)
{
    const auto& p = bus_.project();
    const bool running = state_ == TransportState::Playing;
    const bool hadArmed = muteArmed();
    if (bridge_ == nullptr || ! running)
    {
        // Stopped: no pass to wait for — the picked tracks change now (one undo step).
        if (hadArmed && bridge_ != nullptr)
            bridge_->control(ControlId::MuteArm, static_cast<float>(engine::seq::kMuteArmCancelAll));
        armMute_ = armUnmute_ = 0;
        auto group = std::make_unique<edit::CommandGroup>("MUTE");
        for (int t = 0; t < core::kTracks; ++t)
            if ((picked >> t) & 1u)
                group->add(setBool(ParamId::TrackMute, scene, t, ! trackAt(p, scene, t).mute));
        if (group->empty())
            return hadArmed;
        bus_.execute(std::move(group));
        return true;
    }
    std::uint16_t mute = 0, unmute = 0;
    for (int t = 0; t < core::kTracks; ++t)
        if ((picked >> t) & 1u)
        {
            const auto bit = static_cast<std::uint16_t>(1u << t);
            // A track armed before keeps its action; a new one flips what it is now.
            const bool toUnmute =
                ((armMute_ | armUnmute_) & bit) != 0 ? (armUnmute_ & bit) != 0 : trackAt(p, scene, t).mute;
            (toUnmute ? unmute : mute) |= bit;
        }
    const auto action = [](std::uint16_t m, std::uint16_t u, int t)
    {
        return ((m >> t) & 1u) != 0   ? engine::seq::kMuteArmMute
               : ((u >> t) & 1u) != 0 ? engine::seq::kMuteArmUnmute
                                      : engine::seq::kMuteArmNone;
    };
    for (int t = 0; t < core::kTracks; ++t)
        if (const int a = action(mute, unmute, t); a != action(armMute_, armUnmute_, t))
            bridge_->control(ControlId::MuteArm, static_cast<float>(a), false, t);
    armMute_ = mute;
    armUnmute_ = unmute;
    if (hadArmed && ! muteArmed())
        armCanceled_ = true;
    return hadArmed || muteArmed();
}

bool Performer::onEngineEvent(const engine::EngineEvent& e)
{
    using Kind = engine::EngineEvent::Kind;
    if (e.kind != Kind::MuteLatch)
        return false;
    if (e.origin == engine::EngineEvent::kLatchCanceled)
    {
        if (muteArmed())
            armCanceled_ = true;
        armMute_ = armUnmute_ = 0;
        return true;
    }
    const auto muted = static_cast<std::uint16_t>(e.value), unmuted = e.unmuted;
    armMute_ = static_cast<std::uint16_t>(armMute_ & ~(muted | unmuted)); // these landed
    armUnmute_ = static_cast<std::uint16_t>(armUnmute_ & ~(muted | unmuted));
    const int scene = e.scene >= 0 ? e.scene : currentScene();
    const auto& p = bus_.project();
    auto group = std::make_unique<edit::CommandGroup>("MUTE");
    for (int t = 0; t < core::kTracks; ++t)
    {
        const auto bit = 1u << t;
        if ((muted & bit) != 0 && ! trackAt(p, scene, t).mute)
            group->add(setBool(ParamId::TrackMute, scene, t, true));
        else if ((unmuted & bit) != 0 && trackAt(p, scene, t).mute)
            group->add(setBool(ParamId::TrackMute, scene, t, false));
    }
    if (! group->empty())
        bus_.execute(std::move(group));
    return true;
}

bool Performer::muteOthers(int scene, int track)
{
    const auto& p = bus_.project();
    const int me = wrap(track, core::kTracks);
    bool othersMuted = true;
    for (int t = 0; t < core::kTracks; ++t)
        if (t != me && ! trackAt(p, scene, t).mute)
            othersMuted = false;
    // The others all muted (and this one playing): the same gesture again unmutes every track (A p.89).
    const bool unmuteAll = othersMuted && ! trackAt(p, scene, me).mute;
    auto group = std::make_unique<edit::CommandGroup>("MUTE");
    for (int t = 0; t < core::kTracks; ++t)
    {
        const bool want = unmuteAll ? false : t != me;
        if (trackAt(p, scene, t).mute != want)
            group->add(setBool(ParamId::TrackMute, scene, t, want));
    }
    if (group->empty())
        return false;
    bus_.execute(std::move(group));
    return true;
}

bool Performer::undo()
{
    return ! bus_.inGroup() && bus_.undo(); // a recording pass is one undo step: not while it is open
}

bool Performer::redo()
{
    return ! bus_.inGroup() && bus_.redo();
}

// ---- queries ------------------------------------------------------------------------------------------------------

TrackLook Performer::track(int scene, int track) const noexcept
{
    const auto& t = trackAt(bus_.project(), scene, track);
    TrackLook l;
    l.colour = wrap(t.colour, core::kTracks);
    l.muted = t.mute;
    l.soloed = t.solo;
    l.hasContent = t.type != model::TrackType::Sample || ! t.playback.sample.empty();
    return l;
}

bool Performer::anySolo(int scene) const noexcept
{
    const auto& tracks = bus_.project().scenes[static_cast<std::size_t>(wrap(scene, core::kScenes))].tracks;
    return std::any_of(tracks.begin(), tracks.end(), [](const model::Track& t) { return t.solo; });
}

bool Performer::scaleRoot(int scene, int track, int pad) const noexcept
{
    const auto& t = trackAt(bus_.project(), scene, track);
    return model::scales::isRootPad(wrap(pad, core::kPads), model::scales::scaleMask(t.padScale.type), t.padScale.windowOffset);
}
} // namespace domain
