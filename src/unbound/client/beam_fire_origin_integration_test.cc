/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// beamFireOrigin against real stepProjectile catch-up: the bound the reconstructor relies on when
// it recovers a late rail round's fire position.

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/beam_origin.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

Vec3Point<ExactLength> at(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

// A rail slug fired at `fire` in tick `spawn_index`, stepped by stepProjectile on the spawn-tick
// convention (one step in its spawn tick) through tick `at_index`, or until it hits.
ProjectileState steppedRail(GameMap const& map, Vec3Point<ExactLength> fire, Vec3<ExactSpeed> v,
                            std::int64_t spawn_index, std::int64_t at_index) {
    ProjectileState p;
    p.spawn.id = 90;
    p.spawn.owner = 1;
    p.spawn.weapon = weapon::WeaponType::k_railgun;
    p.spawn.spawn_timestamp = tickFromNanos(spawn_index * k_physics_tick_ns);
    p.spawn.origin = fire;
    p.live.position = fire;
    p.live.prev_position = fire;
    p.live.velocity = v;
    for (std::int64_t t = spawn_index; t <= at_index && !p.live.should_despawn; ++t) {
        p = stepProjectile(p, map, tickFromNanos(t * k_physics_tick_ns));
    }
    return p;
}

// beamFireOrigin's bound for a late stepWorld round: real stepProjectile catch-up in free flight
// recovers the fire position within (n + 1) / 2 mm per axis.
TEST(BeamFireOriginIntegrationTest, AFreeFlyingSteppedRailRoundIsWithinTheDocumentedBound) {
    GameMap const map = wideFlatFloor();
    Vec3Point<ExactLength> const fire = at(123, -457, 2001);
    // Rail speed, steeply up with a small, non-whole-mm-per-tick sideways part, to stay over the
    // map.
    std::int64_t const speed_mm_s =
        weapon::describe(weapon::WeaponType::k_railgun).launch_speed.numerical_value_in(mm / s);
    Vec3<ExactSpeed> const v{speed_mm_s * 2 / 97 * mm / s, -speed_mm_s * 3 / 101 * mm / s,
                             speed_mm_s * 99 / 100 * mm / s};
    for (std::int64_t n : {1, 2, 3, 5}) {
        SCOPED_TRACE(n);
        ProjectileState const p = steppedRail(map, fire, v, 10, 10 + n);
        ASSERT_FALSE(p.live.should_despawn) << "test premise: still in free flight";
        ASSERT_FALSE(p.live.left_map_at.has_value()) << "test premise: inside the map";
        Vec3Point<ExactLength> const origin =
            beamFireOrigin(p.live.prev_position, p.live.velocity, p.spawn.spawn_timestamp,
                           tickFromNanos((10 + n) * k_physics_tick_ns));
        Vec3<ExactLength> const d = origin - fire;
        for (ExactLength axis : {d.x, d.y, d.z}) {
            EXPECT_LE(2 * (axis < 0 * mm ? -axis : axis), (n + 1) * mm);
        }
    }
}

}  // namespace
}  // namespace unbound
