// The engine-facing actions of the physical UI (plan §3, §12.3): what a pad, a transport key, a mode key or a
// performance chord does to the engine and the document, independent of the device that produced it. The surface
// (src/surface: input router, pad modes, key chords) decides *which* action an event is; this class performs it:
//
//   pads        padPress / padRelease → EngineBridge::postNote (a LiveNote with the pad; the engine's NoteRouter routes
//               it by the pad state below, PAD-001), the velocity through the PAD CURVE (domain/VelocityCurve); with
//               direct pads the panel's fast path (domain/PadTriggers) posted the note and these only report it
//   pad state   setPadMode / setSelected / setShift → the engine's ControlIds (the router needs them for its routing)
//   transport   PLAY: Stopped → Play, Playing → Pause, Paused → Continue; STOP: running → Stop (row 0), Stopped →
//               HardStop (tails cut too). TAP → the project tempo through the bus (SYN-003); NUDGE −1 / +1 while held
//               (ControlId::Nudge)
//   strip       MODE cycles PITCH → REPEAT → USER1 → USER2 and cancels HOLD (RIB-001/005), HOLD toggles, the strip's
//               touch / move / release → the engine's ribbon (ControlId::Ribbon*); STRIP ACTS ON (ribbon.applyTo);
//               the LED mask the lamps show (model::ribbon::ledMask, RIB-006). MAIN VOLUME → ControlId::MainKnob
//   follow      observe(feed) once per frame: a start / stop by someone else (MIDI, project open) is adopted once the
//               engine had time to report the last command (kSettleBlocks)
//   edits       mutes / solos (the MIXER's track.mute / track.solo, undoable), SHIFT + pad in MUTE mode (mute the
//               others / unmute all, one undo step, A p.89), undo / redo
//   mute latch  armMutes(scene, picked): while the sequencer plays, the picked tracks are armed — a muted
//               one to unmute, the others to mute; a track armed before keeps its action — and the engine changes them
//               at the end of the playing pass (engine/seq/ScenePatternSwitcher.h); stopped (or without an engine)
//               they change at once (one "MUTE" undo step). Picking nothing disarms all. onEngineEvent takes the
//               engine's MuteLatch events: the landed mutes into the model (one "MUTE" undo step), a cancel (STOP)
//               forgets them
//   queries     what the lamps and the pad modes need of the model (colours, mutes, content), so the surface never
//               includes the model
//
// Without an engine (bridge null: no audio device, tests) the document edits still work and nothing is posted.
// Message thread only.
#pragma once

#include "domain/VelocityCurve.h"

#include <cstdint>
#include <memory>
#include <optional>

namespace edit
{
class CommandBus;
}
namespace engine
{
struct EngineEvent;
}
namespace engine::bridge
{
class EngineBridge;
}
namespace model::musictime
{
class TapTempo;
}

namespace domain
{
// = engine::notes::PadMode (checked in Performer.cpp). PLAY = no mode key lit.
enum class PadMode : std::uint8_t { Play, Track, Mute, Slice, Scale };

enum class TransportState : std::uint8_t { Stopped, Playing, Paused };

// What a pad lamp shows of a track (the lamp ladder, surface/LampRules).
struct TrackLook
{
    int colour = 0;            // the track colour 0–15
    bool muted = false, soloed = false;
    bool hasContent = false;   // a sample, or a track type that needs none (THRU, MIDI, AS-1, PLUGIN)
};

class Performer
{
public:
    // Blocks the engine needs to report a command in its feed before observe() trusts the feed again (≈ 46 ms).
    static constexpr std::uint64_t kSettleBlocks = 32;

    Performer(edit::CommandBus& bus, engine::bridge::EngineBridge* bridge);
    ~Performer();
    Performer(const Performer&) = delete;
    Performer& operator= (const Performer&) = delete;

    edit::CommandBus& bus() noexcept { return bus_; }

    // ---- pads ----
    void setFeel(const PadFeel& feel) noexcept { feel_ = feel; }
    const PadFeel& feel() const noexcept { return feel_; }
    // The velocity posted (0 = nothing: no hit, or the queue was full). With direct pads the velocity the fast path
    // posted, nothing is posted here.
    int padPress(int pad, int rawVelocity) noexcept;
    void padRelease(int pad) noexcept;
    void setPadMode(PadMode m) noexcept;
    void setSelected(int track) noexcept;
    void setShift(bool held) noexcept;
    PadMode padMode() const noexcept { return mode_; }
    // The pads' fast path (domain/PadTriggers) played this pad already: padPress / padRelease post nothing.
    void setDirectPads(bool on) noexcept { direct_ = on; }
    bool directPads() const noexcept { return direct_; }
    // The engine's pads silent whatever the mode (its pad mode MUTE; padMode() keeps the surface's): where the surface
    // uses a pad otherwise (PATTERN + pad, a screen that takes the pads) the fast path's note must not sound.
    void setPadsSilent(bool silent) noexcept;
    bool padsSilent() const noexcept { return silent_; }
    int selected() const noexcept { return selected_; }

    // ---- transport ----
    void play();
    void stop();
    TransportState transport() const noexcept { return state_; }
    bool playing() const noexcept { return state_ == TransportState::Playing; }
    // TAP (SYN-003): from the second tap the project tempo follows. Returns the BPM set, if any.
    std::optional<double> tap(double nowMs);
    void nudge(int direction, bool held) noexcept;
    int nudging() const noexcept { return nudge_; }

    // Once per UI frame with the engine's feed (blocks = 0: no engine block yet, nothing is adopted).
    void observe(bool playing, int scene, std::uint64_t blocks) noexcept;

    // ---- touch strip, MAIN VOLUME ----
    void nextStripMode() noexcept;
    void toggleStripHold() noexcept;
    void strip(int position, bool contact) noexcept; // position 0…127 (bottom → top)
    void setStripApplyTo(int applyTo) noexcept;      // model::ribbon::ApplyTo; posted when it changes
    void setMainVolume(int value) noexcept;          // 0–1023: PHONES + OUT 3–8 level, the MAIN gate
    int stripMode() const noexcept { return stripMode_; } // model::ribbon::Mode: 0 PITCH … 3 USER2
    bool stripHold() const noexcept { return stripHold_; }
    bool stripTouched() const noexcept { return stripContact_; }
    int stripPosition() const noexcept; // the position shown: touched, or latched under HOLD; −1 = none
    std::uint8_t stripLeds() const noexcept;

    // ---- the scene (the mixer's: the tracker plays scene 1) ----
    int currentScene() const noexcept;

    // ---- edits (true = the document changed) ----
    bool toggleMute(int scene, int track);
    bool toggleSolo(int scene, int track);
    // Mute latch: `picked` bit t = track t. True = something was armed, disarmed or changed.
    bool armMutes(int scene, std::uint16_t picked);
    std::uint16_t armedToMute() const noexcept { return armMute_; }
    std::uint16_t armedToUnmute() const noexcept { return armUnmute_; }
    bool muteArmed() const noexcept { return (armMute_ | armUnmute_) != 0; }
    // The engine's MuteLatch events (true = it was one: consumed); other kinds are left alone.
    bool onEngineEvent(const engine::EngineEvent& e);
    // An arm was canceled (picked nothing, or STOP) since the last call: the app shows it once.
    bool takeArmCanceled() noexcept
    {
        const bool c = armCanceled_;
        armCanceled_ = false;
        return c;
    }
    bool muteOthers(int scene, int track); // every other track muted already: unmute all
    bool undo();
    bool redo();

    // ---- queries ----
    TrackLook track(int scene, int track) const noexcept;
    bool anySolo(int scene) const noexcept;
    bool scaleRoot(int scene, int track, int pad) const noexcept; // SCALE pads: pad plays a root note of the track's scale

private:
    void transportCmd(int kind, double value) noexcept;

    edit::CommandBus& bus_;
    engine::bridge::EngineBridge* bridge_;
    PadFeel feel_ {};
    PadMode mode_ = PadMode::Play;
    bool direct_ = false, silent_ = false;
    int selected_ = 0;
    bool shift_ = false;
    TransportState state_ = TransportState::Stopped;
    int nudge_ = 0;
    std::uint64_t feedBlocks_ = 0, postedAt_ = 0;
    int feedScene_ = -1;
    std::unique_ptr<model::musictime::TapTempo> tap_;
    int stripMode_ = 0, stripPos_ = 0, stripLatched_ = -1, stripApplyTo_ = -1, mainVolume_ = -1;
    bool stripHold_ = false, stripContact_ = false;
    std::uint16_t armMute_ = 0, armUnmute_ = 0; // mute latch: armed in the engine (cleared by its MuteLatch events)
    bool armCanceled_ = false;
};
} // namespace domain
