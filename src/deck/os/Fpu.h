// Floating-point mode of the calling thread: denormals flushed to zero on every DSP thread (FPSCR.FZ on ARMv7 —
// which also makes VFP behave like NEON and avoids the Cortex-A9's slow denormal traps —, FPCR.FZ on AArch64,
// MXCSR FTZ|DAZ on x86-64), with default NaNs on ARM (FPSCR/FPCR.DN), as NEON always has.
#pragma once

#include <cstdint>

namespace deck::base::os
{
void setDenormalsFlushToZero(bool on) noexcept;
bool denormalsFlushToZero() noexcept;

class ScopedDenormalsOff
{
public:
    ScopedDenormalsOff() noexcept : previous_(denormalsFlushToZero()) { setDenormalsFlushToZero(true); }
    ~ScopedDenormalsOff() { setDenormalsFlushToZero(previous_); }
    ScopedDenormalsOff(const ScopedDenormalsOff&) = delete;
    ScopedDenormalsOff& operator= (const ScopedDenormalsOff&) = delete;

private:
    bool previous_;
};

// Around a call into foreign code (a plug-in) on a DSP thread: puts the mode back when the call changed it.
class KeepDenormalMode
{
public:
    KeepDenormalMode() noexcept : mode_(denormalsFlushToZero()) {}
    ~KeepDenormalMode()
    {
        if (denormalsFlushToZero() != mode_)
            setDenormalsFlushToZero(mode_);
    }
    KeepDenormalMode(const KeepDenormalMode&) = delete;
    KeepDenormalMode& operator= (const KeepDenormalMode&) = delete;

private:
    bool mode_;
};
} // namespace deck::base::os
