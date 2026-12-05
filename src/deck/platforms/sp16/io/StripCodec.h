// The touch strip's frames (AD7147 CDC on /dev/cdc_spi2.0), device-independent (ported from v1 platform/sp16/strip/
// StripCodec). Layout (sp16-emulator panel_map.py E5, not firmware code): 4-byte frames sent on change,
// value = (0x7f − b0) | b1 << 8; position = value & 0x7f (0 bottom … 127 top), contact = bit 15 (b1 bit 7).
// Events: contact + position when the finger lands, the new position while it moves, contact false with the last
// position when it leaves (hal::StripEvent). A lift waits kReleaseHoldNs for the finger to come back (a light glide
// flickers the contact bit): back in time, the touch goes on; else expire() reports the release, timed at the lift.
#pragma once

#include "deck/hal/Input.h"

#include <algorithm>
#include <cstdint>

namespace deck::platform::imx6::io
{
constexpr int kStripFrameBytes = 4;

struct StripSample
{
    int position = 0; // 0…127
    bool contact = false;
};
constexpr StripSample decodeStripFrame(const std::uint8_t* f) noexcept
{
    const unsigned word = (static_cast<unsigned>(0x7f - f[0]) & 0xffu) | static_cast<unsigned>(f[1]) << 8;
    return {static_cast<int>(word & 0x7f), ((word >> 15) & 1u) != 0};
}

class StripDecoder
{
public:
    static constexpr std::int64_t kReleaseHoldNs = 12'000'000; // 4 frames at the 3 ms interval

    // At most one event per frame. False = no change.
    bool decode(const std::uint8_t* frame, std::int64_t timeNs, hal::StripEvent& out) noexcept
    {
        const auto s = decodeStripFrame(frame);
        if (s.contact)
        {
            liftNs_ = -1; // back in time: the touch goes on
            if (contact_ && s.position == position_)
                return false;
            contact_ = true;
            position_ = s.position;
            out = {true, static_cast<std::uint8_t>(s.position), timeNs};
            return true;
        }
        if (contact_ && liftNs_ < 0)
            liftNs_ = timeNs;
        return expire(timeNs, out);
    }
    // The held release once kReleaseHoldNs have passed since the lift (call it when no frame came). False = none.
    bool expire(std::int64_t nowNs, hal::StripEvent& out) noexcept
    {
        if (liftNs_ < 0 || nowNs - liftNs_ < kReleaseHoldNs)
            return false;
        contact_ = false;
        out = {false, static_cast<std::uint8_t>(position_ < 0 ? 0 : position_), liftNs_};
        liftNs_ = -1;
        return true;
    }
    // Nanoseconds until a held release is due (−1 = none held).
    std::int64_t pendingNs(std::int64_t nowNs) const noexcept
    {
        return liftNs_ < 0 ? -1 : std::max<std::int64_t>(0, liftNs_ + kReleaseHoldNs - nowNs);
    }
    void reset() noexcept
    {
        contact_ = false;
        position_ = -1;
        liftNs_ = -1;
    }

private:
    bool contact_ = false;
    int position_ = -1;
    std::int64_t liftNs_ = -1; // a lift seen, its release held
};
} // namespace deck::platform::imx6::io
