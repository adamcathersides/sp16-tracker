// ANALOG FILTER (mixer.afs) against v1's frame (tests/snapshot/v1/mixer_afs.dl): the PROCESSOR page and the ANALOG
// FILTER strip. The catalogue has no afs.* rows yet, so the shell's values here are a ParamSource that serves the
// afs.* columns of gui/screens/mixer/Afs.h (v1's defaults) over the fixture's table, as the app's source must.
#include "gui/screens/mixer/Afs.h"
#include "snapshot/Fixture.h"

#include <catch_amalgamated.hpp>

namespace
{
class AfsSource final : public gui::ParamSource
{
public:
    explicit AfsSource(gui::ParamSource& base) : base_(base) {}
    const gui::ColumnSpec* spec(std::string_view key) const override
    {
        if (const auto* c = gui::screens::afsColumn(key))
            return c;
        return base_.spec(key);
    }
    float get(std::string_view key, std::uint16_t scope) const override
    {
        if (const auto* p = gui::screens::afsParam(key))
        {
            const auto it = afs_.find(std::string(key));
            return it != afs_.end() ? it->second : p->defaultValue;
        }
        return base_.get(key, scope);
    }
    void set(std::string_view key, std::uint16_t scope, float v) override
    {
        if (const auto* p = gui::screens::afsParam(key))
            afs_[std::string(key)] = p->column.clamp(v);
        else
            base_.set(key, scope, v);
    }

private:
    gui::ParamSource& base_;
    std::map<std::string, float> afs_;
};

// The ShellFixture's registries and demo data, with a shell over AfsSource.
struct AfsFixture
{
    snapshot::ShellFixture base;
    AfsSource values {base.values};
    std::unique_ptr<gui::Shell> shell;
    gui::DrawList dl;
    double now = 10000;
    AfsFixture()
    {
        gui::ShellConfig cfg;
        cfg.screens = &base.screens;
        cfg.bodies = &base.bodies;
        cfg.popups = &base.popups;
        cfg.values = &values;
        cfg.measure = &snapshot::measure;
        shell = std::make_unique<gui::Shell>(std::move(cfg));
        snapshot::homeTracks(shell->state());
        settle();
    }
    const gui::DrawList& settle()
    {
        for (int i = 0; i < 2; ++i)
        {
            now += 1000;
            dl.clear();
            shell->frame(dl, now);
        }
        return dl;
    }
};
} // namespace

TEST_CASE("snapshot.mixer_afs: ANALOG FILTER is v1's frame pixel for pixel", "[snapshot]")
{
    AfsFixture fx;
    REQUIRE(fx.shell->open("mixer.afs"));
    gui::DrawList golden;
    std::string error;
    REQUIRE(snapshot::loadGolden("mixer_afs", golden, error));
    const auto& mine = fx.settle();
    const auto d = snapshot::compare(snapshot::render(golden), snapshot::render(mine), "mixer_afs");
    if (! d.same())
        snapshot::writeDl(mine, std::string(APP_ARTIFACT_DIR) + "/mixer_afs-v2.dl");
    INFO("differing " << d.differing << " in [" << d.x0 << "," << d.y0 << " – " << d.x1 << "," << d.y1 << "]");
    CHECK(d.same());
}
