// SET SLICE (setslice/Commands.md; P1 one pool: in tracker mode the selected pool instrument's slices, Shared::
// soundInstrument): view "slices" — the selected track's slice grid in the current scene resolved
// against the buffer it plays (domain/SliceEdits slicePoints) — and the commands slice.add, slice.delete,
// slice.move (coarse: snapped to a zero crossing within ±5 ms, SLC-006), slice.moveFine, slice.area, and
// slice.setCount (GRID SLICE's choice: a = track, b = 2 … 64; the popup asks before discarding edited points).
// The engine's slice map follows through the sample hook (app/SampleHost installSlices).
#include "app/views/track/TrackShared.h"

#include "domain/SliceEdits.h"
#include "dsp/SampleBuffer.h"
#include "gui/screens/setslice/SliceView.h"
#include "model/Project.h"

#include <array>
#include <memory>

namespace app::track
{
namespace
{
struct SlicesPart
{
    explicit SlicesPart(Shared& s) : sh(s) {}
    Shared& sh;
    gui::screens::SliceView view;
    std::array<std::int64_t, domain::slice::kMaxSlices> starts {};

    // P1 one pool: the sound instrument's slices in tracker mode, else the track's.
    domain::slice::Target target(int track) const noexcept
    {
        const int i = sh.soundInstrument();
        return i != Shared::kTrackSound ? domain::slice::Target::ofInstrument(i)
                                        : domain::slice::Target::ofTrack(sh.scene(), track & (core::kTracks - 1));
    }
    const model::SliceSettings& settings(int track) const noexcept
    {
        return domain::slice::settingsOf(sh.project(), target(track));
    }
    std::int64_t frames(int track) const noexcept
    {
        const auto* b = sh.buffer(track);
        return b != nullptr ? b->frames : 0;
    }

    const gui::screens::SliceView* fill()
    {
        const int t = sh.track();
        const auto& s = settings(t);
        const auto n = frames(t);
        const auto pts = domain::slice::slicePoints(s, n);
        view = {};
        view.gridCount = domain::slice::gridCountOf(s);
        view.customPoints = false;
        for (int i = 0; i < pts.count; ++i)
        {
            const auto& p = pts.point[static_cast<std::size_t>(i)];
            starts[static_cast<std::size_t>(i)] = p.frame;
            if (p.grid < 0 || p.moved)
            {
                view.edited |= std::uint64_t {1} << i;
                view.customPoints = true;
            }
            if (p.grid < 0 && i > 0)
                view.deletable |= std::uint64_t {1} << i;
        }
        view.starts = {starts.data(), static_cast<std::size_t>(pts.count)};
        view.canAdd = domain::slice::canAdd(s, n);
        view.area = domain::slice::clampArea(s.windowOffset, pts.count > 0 ? pts.count : view.gridCount);
        return &view;
    }

    bool move(const gui::UiCommand& c, bool fine)
    {
        const int t = c.a & (core::kTracks - 1);
        return domain::slice::movePoint(sh.bus(), target(t), c.b, c.c, frames(t), fine ? nullptr : sh.buffer(t));
    }
};
} // namespace

void registerSlices(UiRouter& r, Shared& sh)
{
    auto part = std::make_shared<SlicesPart>(sh);
    r.addView("slices", [part] { return static_cast<const void*>(part->fill()); });
    r.addCommand("slice.add", [part](const gui::UiCommand& c) {
        const int t = c.a & (core::kTracks - 1);
        const auto n = part->frames(t);
        const auto at = domain::slice::addFrame(part->settings(t), c.b, c.c, n);
        return domain::slice::addPoint(part->sh.bus(), part->target(t), at, n);
    });
    r.addCommand("slice.delete", [part](const gui::UiCommand& c) {
        const int t = c.a & (core::kTracks - 1);
        return domain::slice::deletePoint(part->sh.bus(), part->target(t), c.b, part->frames(t));
    });
    r.addCommand("slice.move", [part](const gui::UiCommand& c) { return part->move(c, false); });
    r.addCommand("slice.moveFine", [part](const gui::UiCommand& c) { return part->move(c, true); });
    r.addCommand("slice.area", [part](const gui::UiCommand& c) {
        const int t = c.a & (core::kTracks - 1);
        return domain::slice::setArea(part->sh.bus(), part->target(t), c.b, part->frames(t));
    });
    r.addCommand("slice.setCount", [part](const gui::UiCommand& c) {
        return domain::slice::setCount(part->sh.bus(), part->target(c.a), c.b);
    });
}
} // namespace app::track
