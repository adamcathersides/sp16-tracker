// A golden subject: the C++ code a golden case runs (a cases.json "subject" id). One subject per model adapter in
// tools/golden-gen/goldenlib/models/ (same parameters, same input/output channel order).
//
//   mixer.track_strip  TrackStripSubject: engine::mix::Mixer — the track strips, the main/send bus
//                      sums and optionally the bus chain (research track_mix.py + bus_mix.py with the app's GainLaw).
//   routing.router     RoutingSubject.cpp: engine::mix::OutputRouter (models/routing_router.py).
//   routing.headphones RoutingSubject.cpp: engine::mix::HeadphoneRouter (models/routing_headphones.py).
//   routing.device     RoutingSubject.cpp: OutputRouterStage steps 12-13, trim + mute-all (models/routing_device.py).
//
// v1's fx.* subjects return with the effects framework (P5).
//
// Adding an effect golden: a subject that builds the effect, applies the case's parameter events per block
// and calls process(); register it in Subjects.cpp. configure() runs off the audio path (may allocate); process() runs
// under base::rt::ScopedRealtimeThread (APP_RT_CHECKS aborts on allocation) and must be noexcept.
#pragma once

#include "GoldenCase.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace golden
{
enum class Fault
{
    None,
    Gain, // a deliberately wrong gain (x (1 + 2^-10), about +0.0085 dB): must fail with a readable report
};

constexpr float kFaultGainScale = 1.0f + 1.0f / 1024.0f;

class Subject
{
public:
    virtual ~Subject() = default;
    // Parse the case parameters and allocate. Returns "" or a readable error.
    virtual std::string configure(const GoldenCase& c) = 0;
    // Returns false when the subject has no such fault.
    virtual bool injectFault(Fault f) noexcept { return f == Fault::None; }
    // One 64-frame block: in[i] = input channel i at this block, out[o] = output channel o (written).
    virtual void process(int block, const float* const* in, float* const* out) noexcept = 0;
};

std::unique_ptr<Subject> makeSubject(std::string_view id);
std::vector<std::string_view> subjectIds();

std::unique_ptr<Subject> makeTrackStripSubject();
std::unique_ptr<Subject> makeRouterSubject();
std::unique_ptr<Subject> makeHeadphonesSubject();
std::unique_ptr<Subject> makeDeviceSubject();

// Runs the subject over the whole case (configure, then every block under ScopedRealtimeThread).
// Returns "" or a readable error; `actual` gets one channel per output.
std::string runSubject(const GoldenCase& c, Subject& s, Channels& actual);
} // namespace golden
