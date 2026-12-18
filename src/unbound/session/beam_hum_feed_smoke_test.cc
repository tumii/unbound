/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/session/render_smoothing.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/session/sound_feed.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// A railgun round that ends in a session's published view hums at its muzzle and end, as the
// session threads feed it to the sound scene.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

Vec3Point<ExactLength> at(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

WorldState worldAt(std::int64_t t_ns, std::vector<ProjectileState> projectiles) {
    WorldState w;
    w.tick = tickFromNanos(t_ns);
    w.projectiles = std::move(projectiles);
    return w;
}

TEST(BeamHumFeedSmokeTest, AnEndedRailRoundInThePublishedViewHumsAlongItsPath) {
    constexpr std::int64_t k_fired_ns = 1'000'000'000;
    constexpr std::int64_t k_step_ns = 1'000'000;
    ProjectileState rail;
    rail.spawn.id = 31;
    rail.spawn.weapon = weapon::WeaponType::k_railgun;
    rail.spawn.owner = 4;
    rail.spawn.origin = at(100, 200, 300);
    rail.spawn.spawn_timestamp = tickFromNanos(k_fired_ns);
    rail.live.prev_position = at(100, 200, 300);
    rail.live.position = at(9100, 200, 300);

    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    WorldState const fired = worldAt(k_fired_ns, {rail});
    builder.observeRounds(fired);
    builder.setWorld(fired, 4, RenderSmoothing{}, ui::BodilessKind{}, 0);
    builder.publish(&buffer);
    WorldState const after = worldAt(k_fired_ns + k_step_ns, {});
    builder.observeRounds(after);
    builder.setWorld(after, 4, RenderSmoothing{}, ui::BodilessKind{}, 0);
    builder.publish(&buffer);

    std::vector<EndedRound> const& ended = *builder.current().ended_rounds;
    ASSERT_EQ(ended.size(), 1U);
    std::vector<LoopSource> const hums =
        beamHumLoops(ended, tickFromNanos(k_fired_ns + k_step_ns + 1'000'000'000));
    ASSERT_EQ(hums.size(), 1U);
    EXPECT_EQ(hums[0].kind, LoopKind::k_beam_hum);
    EXPECT_EQ(hums[0].source_id, 31U);
    SoundVec3 const muzzle = toSoundVec3(ended[0].muzzle);
    SoundVec3 const end = toSoundVec3(ended[0].end_position);
    EXPECT_DOUBLE_EQ(hums[0].position.x, muzzle.x);
    EXPECT_DOUBLE_EQ(hums[0].position.y, muzzle.y);
    EXPECT_DOUBLE_EQ(hums[0].position.z, muzzle.z);
    EXPECT_DOUBLE_EQ(hums[0].path_end.x, end.x);
    EXPECT_DOUBLE_EQ(hums[0].path_end.y, end.y);
    EXPECT_DOUBLE_EQ(hums[0].path_end.z, end.z);
    // The round's own fire point and last observed position.
    EXPECT_DOUBLE_EQ(hums[0].position.x, 100.0);
    EXPECT_DOUBLE_EQ(hums[0].path_end.x, 9100.0);
}

}  // namespace
}  // namespace unbound
