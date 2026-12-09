/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A shockwave part's flight (stepProjectile) and its collision pass (resolveProjectileCollisions),
// against the k_shockwave contract of physics/projectile.hpp: no gravity, a point bounce off every
// solid with its speed kept and the normal component reflected, one count per bounce tick, no
// bounce cue, the map edge crossed like any round, and agents passed through untouched.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::int64_t k_tick = k_physics_tick_ns;

TickPoint at(std::int64_t n) { return tickFromNanos(n * k_tick); }

ProjectileState part(std::int64_t x, std::int64_t y, std::int64_t z, std::int32_t vx,
                     std::int32_t vy, std::int32_t vz) {
    ProjectileState p;
    p.spawn.id = 1;
    p.spawn.owner = 50;
    p.spawn.weapon = WeaponType::k_boom_blaster;
    p.spawn.spawn_timestamp = at(0);
    p.live.position = Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{vx * mm / s, vy * mm / s, vz * mm / s};
    return p;
}

double speedMmS(Vec3<ExactSpeed> const& v) {
    return std::hypot(static_cast<double>(v.x.numerical_value_in(mm / s)),
                      static_cast<double>(v.y.numerical_value_in(mm / s)),
                      static_cast<double>(v.z.numerical_value_in(mm / s)));
}

struct Bounce {
    ProjectileState before;
    ProjectileState after;
};

// Steps `p` until the tick its bounce count rises; nullopt if it never does within `ticks`.
std::optional<Bounce> firstBounce(ProjectileState p, GameMap const& map, int ticks) {
    for (int t = 1; t <= ticks; ++t) {
        ProjectileState const next = stepProjectile(p, map, at(t));
        EXPECT_FALSE(next.scratch.bounced_this_tick) << "tick " << t;
        EXPECT_FALSE(next.live.should_despawn) << "tick " << t;
        if (next.live.shockwave_hits.bounces != p.live.shockwave_hits.bounces) {
            return Bounce{p, next};
        }
        p = next;
    }
    return std::nullopt;
}

StructurePrimitive box(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

}  // namespace

TEST(ShockwavePartFlightTest, FliesStraightWithoutGravity) {
    GameMap const map = flatFloor();
    ProjectileState p = part(0, 0, 3000, 20'000, 0, 0);
    for (int t = 1; t <= 20; ++t) p = stepProjectile(p, map, at(t));
    EXPECT_QUANTITY_EQ(0 * mm / s, p.live.velocity.z);
    EXPECT_QUANTITY_EQ(20'000 * mm / s, p.live.velocity.x);
    EXPECT_EQ(toMillimeters(p.live.position.z), 3000);
    EXPECT_GT(p.live.position.x, Vec3Point<ExactLength>{}.x);
    EXPECT_EQ(p.live.shockwave_hits.bounces, 0);
}

TEST(ShockwavePartFlightTest, BouncesOffTheGroundKeepingItsSpeedAndCountsIt) {
    GameMap const map = flatFloor();
    std::optional<Bounce> const b = firstBounce(part(0, 0, 400, 10'000, 0, -60'000), map, 10);
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(b->after.live.shockwave_hits.bounces, b->before.live.shockwave_hits.bounces + 1);
    EXPECT_LT(b->before.live.velocity.z, 0 * mm / s);
    EXPECT_GT(b->after.live.velocity.z, 0 * mm / s);
    EXPECT_QUANTITY_NEAR(-b->before.live.velocity.z, b->after.live.velocity.z, 2 * mm / s);
    EXPECT_QUANTITY_NEAR(b->before.live.velocity.x, b->after.live.velocity.x, 2 * mm / s);
    EXPECT_NEAR(speedMmS(b->after.live.velocity), speedMmS(b->before.live.velocity), 2.0);
}

TEST(ShockwavePartFlightTest, TheBounceCountSaturatesAt255) {
    GameMap const map = flatFloor();
    for (int const start : {254, 255}) {
        ProjectileState p = part(0, 0, 400, 10'000, 0, -60'000);
        p.live.shockwave_hits.bounces = static_cast<std::uint8_t>(start);
        for (int t = 1; t <= 10 && p.live.velocity.z < 0 * mm / s; ++t) {
            p = stepProjectile(p, map, at(t));
        }
        ASSERT_GT(p.live.velocity.z, 0 * mm / s) << "start " << start << ": it bounced";
        EXPECT_EQ(p.live.shockwave_hits.bounces, 255) << "start " << start;
    }
}

TEST(ShockwavePartFlightTest, BouncesOffAStructureKeepingItsSpeed) {
    GameMap map = flatFloor();
    map.structures.push_back(box(6'000, 0, 2'000, 500, 3'000, 2'000));
    std::optional<Bounce> const b = firstBounce(part(3'000, 0, 1'500, 30'000, 0, 0), map, 20);
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(b->after.live.shockwave_hits.bounces, 1);
    EXPECT_GT(b->before.live.velocity.x, 0 * mm / s);
    EXPECT_QUANTITY_NEAR(-b->before.live.velocity.x, b->after.live.velocity.x, 2 * mm / s);
    EXPECT_NEAR(speedMmS(b->after.live.velocity), speedMmS(b->before.live.velocity), 2.0);
}

TEST(ShockwavePartFlightTest, BouncesOffARegionWallKeepingItsSpeed) {
    GameMap const map = halfHeightDivider();
    std::optional<Bounce> const b = firstBounce(part(0, 2'000, 1'000, 0, -30'000, 0), map, 20);
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(b->after.live.shockwave_hits.bounces, 1);
    EXPECT_GT(b->after.live.velocity.y, 0 * mm / s);
    EXPECT_QUANTITY_NEAR(-b->before.live.velocity.y, b->after.live.velocity.y, 2 * mm / s);
    EXPECT_NEAR(speedMmS(b->after.live.velocity), speedMmS(b->before.live.velocity), 2.0);
}

TEST(ShockwavePartFlightTest, LeavesTheMapAtTheEdge) {
    GameMap const map = flatFloor();
    auto const half = static_cast<std::int64_t>(map.width_m * 1000.0 / 2.0);
    ProjectileState p = part(half - 100, 0, 2'000, 60'000, 0, 0);
    p = stepProjectile(p, map, at(1));
    ASSERT_TRUE(p.live.left_map_at.has_value());
    EXPECT_FALSE(p.live.should_despawn);
    EXPECT_EQ(p.live.shockwave_hits.bounces, 0);
    EXPECT_QUANTITY_EQ(60'000 * mm / s, p.live.velocity.x);
}

TEST(ShockwavePartCollisionTest, APartPassesThroughAnAgentLeavingItUnhurtAndItselfAlive) {
    PlayerState a;
    a.spawn.agent_id = 7;
    a.spawn.suit_type = suit::SuitType::k_light;
    a.live.vitals.armor = 1'000;
    a.live.vitals.shield = 100;
    std::vector<PlayerState> agents{a};
    std::int64_t const mid =
        suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm) / 2;
    ProjectileState p = part(1'000, 0, mid, -69'444, 0, 0);
    p.live.prev_position = Vec3Point<ExactLength>{-1'000 * mm, 0 * mm, mid * mm};
    p.live.position = Vec3Point<ExactLength>{1'000 * mm, 0 * mm, mid * mm};
    p.live.velocity = Vec3<ExactSpeed>{69'444 * mm / s, 0 * mm / s, 0 * mm / s};
    std::vector<ProjectileState> rounds{p};
    std::vector<DamageEvent> damage;
    resolveProjectileCollisions(&agents, at(1), &rounds, &damage, true);
    EXPECT_TRUE(damage.empty());
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000);
    EXPECT_EQ(agents[0].live.vitals.shield, 100);
    EXPECT_QUANTITY_EQ(0 * mm / s, agents[0].live.body.velocity.x);
    ASSERT_EQ(rounds.size(), 1U);
    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_EQ(toMillimeters(rounds[0].live.position.x), 1'000);
    EXPECT_QUANTITY_EQ(69'444 * mm / s, rounds[0].live.velocity.x);
}

}  // namespace unbound
