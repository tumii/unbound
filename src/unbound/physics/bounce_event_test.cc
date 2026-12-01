/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The BounceEvent side channel. A free round that reflects off a surface
// hard enough is reported once per contact tick through WorldStepEvents::bounces; a resting round
// and a round that ends at its contact are not; collecting events never changes the world.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/fuse.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_owner = 3;
constexpr std::uint64_t k_round_id = 11;

// A world with no agents and one round of `w` falling onto flatFloor() from `z_mm` at `vz_mm_s`.
WorldState worldWithFallingRound(WeaponType w, std::int64_t z_mm = 1500,
                                 std::int64_t vz_mm_s = -6000) {
    WorldState world;
    world.tick = tickFromNanos(0);
    ProjectileState p;
    p.spawn.weapon = w;
    p.spawn.id = k_round_id;
    p.spawn.owner = k_owner;
    p.spawn.spawn_timestamp = world.tick;
    p.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, z_mm * mm};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{1500 * mm / s, 0 * mm / s, vz_mm_s * mm / s};
    world.projectiles.push_back(p);
    return world;
}

struct Tick {
    WorldState world;
    WorldStepEvents events;
};

std::vector<Tick> run(WorldState world, GameMap const& map, int ticks) {
    std::vector<Tick> out;
    for (int i = 0; i < ticks && !world.projectiles.empty(); ++i) {
        Tick t;
        t.world = stepWorld(world, WorldInput{}, map, nullptr, &t.events);
        world = t.world;
        out.push_back(std::move(t));
    }
    return out;
}

TEST(BounceEventTest, BouncyGrenadeReportsItsFirstImpactWithAnUpwardVelocity) {
    GameMap const map = flatFloor();
    std::vector<Tick> const ticks =
        run(worldWithFallingRound(WeaponType::k_grenade_bouncy_explosive), map, 300);
    std::size_t first = ticks.size();
    for (std::size_t i = 0; i < ticks.size(); ++i) {
        if (!ticks[i].events.bounces.empty()) {
            first = i;
            break;
        }
    }
    ASSERT_LT(first, ticks.size()) << "no bounce reported";
    for (std::size_t i = 0; i < first; ++i) {
        ASSERT_EQ(ticks[i].world.projectiles.size(), 1U);
        EXPECT_LT(ticks[i].world.projectiles[0].live.velocity.z, 0 * mm / s) << i;
    }
    ASSERT_EQ(ticks[first].events.bounces.size(), 1U);
    BounceEvent const& b = ticks[first].events.bounces[0];
    ASSERT_EQ(ticks[first].world.projectiles.size(), 1U);
    ProjectileState const& round = ticks[first].world.projectiles[0];
    EXPECT_EQ(b.tick, ticks[first].world.tick);
    EXPECT_EQ(b.owner, k_owner);
    EXPECT_EQ(b.projectile_id, k_round_id);
    EXPECT_EQ(b.weapon, WeaponType::k_grenade_bouncy_explosive);
    EXPECT_GT(b.velocity.z, 0 * mm / s);
    EXPECT_QUANTITY_EQ(b.position.x, round.live.position.x);
    EXPECT_QUANTITY_EQ(b.position.z, round.live.position.z);
    EXPECT_QUANTITY_EQ(b.velocity.z, round.live.velocity.z);
}

// The drop and the run are derived so the round's bounce events end, and it rests for more than 50
// ticks, before its fuse can end it: it falls at most k_drop_mm onto the floor starting just above
// the event threshold, so its first impact is the only one at or above the threshold (the next one
// is the restitution times it), and that impact lands well inside the fuse's bounce window.
TEST(BounceEventTest, ARestingGrenadeReportsNone) {
    constexpr WeaponType k_w = WeaponType::k_grenade_bouncy_explosive;
    ASSERT_EQ(weapon::projectile(k_w), GrenadeProjectile::projectileKind());
    weapon::Fuse const* fuse = extension<weapon::Fuse>(k_w);
    ASSERT_NE(fuse, nullptr);
    ASSERT_GT(fuse->bounce_window, 0 * ns);
    ASSERT_GE(fuse->hard_fuse, fuse->bounce_window);

    constexpr std::int64_t k_drop_mm = 300;
    double const min_mm_s = static_cast<double>(k_bounce_event_min_speed_mm_s);
    double const start_mm_s = 1.2 * min_mm_s;
    double const g_mm_s2 = k_gravity.numerical_value_in(mm / (s * s));
    double const impact_mm_s =
        std::sqrt(start_mm_s * start_mm_s + 2.0 * g_mm_s2 * static_cast<double>(k_drop_mm));
    ASSERT_LT(GrenadeProjectile::restitution() * impact_mm_s, min_mm_s)
        << "setup: only the first impact may reach the event threshold";
    double const fall_s = static_cast<double>(k_drop_mm) / start_mm_s;
    double const tick_s = static_cast<double>(k_physics_tick_ns) * 1e-9;
    double const window_s = static_cast<double>(fuse->bounce_window.numerical_value_in(ns)) * 1e-9;
    ASSERT_LT(fall_s + 60.0 * tick_s, window_s) << "setup: the rest must start inside the window";
    int const run_ticks =
        static_cast<int>(fuse->hard_fuse.numerical_value_in(ns) / k_physics_tick_ns) + 20;

    GameMap const map = flatFloor();
    std::vector<Tick> const ticks =
        run(worldWithFallingRound(k_w, k_drop_mm, -static_cast<std::int64_t>(start_mm_s)), map,
            run_ticks);
    std::size_t last_bounce = 0;
    int bounces = 0;
    for (std::size_t i = 0; i < ticks.size(); ++i) {
        if (!ticks[i].events.bounces.empty()) {
            last_bounce = i;
            ++bounces;
        }
    }
    ASSERT_GT(bounces, 0);
    for (std::size_t i = last_bounce + 1; i < ticks.size(); ++i) {
        EXPECT_TRUE(ticks[i].events.bounces.empty()) << i;
    }
    std::size_t last_held = last_bounce;
    for (std::size_t i = last_bounce; i < ticks.size(); ++i) {
        if (!ticks[i].world.projectiles.empty() &&
            !ticks[i].world.projectiles[0].live.should_despawn) {
            last_held = i;
        }
    }
    ASSERT_GT(last_held, last_bounce + 50) << "the round never came to rest";
    ProjectileState const& rest = ticks[last_held].world.projectiles.at(0);
    EXPECT_LT(rest.live.velocity.z, k_bounce_event_min_speed_mm_s * mm / s);
    EXPECT_GT(rest.live.velocity.z, -k_bounce_event_min_speed_mm_s * mm / s);
}

TEST(BounceEventTest, AnImpactRoundReportsNone) {
    GameMap const map = flatFloor();
    std::vector<Tick> const ticks =
        run(worldWithFallingRound(WeaponType::k_grenade_impact_explosive), map, 300);
    for (Tick const& t : ticks) EXPECT_TRUE(t.events.bounces.empty());
}

TEST(BounceEventTest, CollectingEventsDoesNotChangeTheWorld) {
    GameMap const map = flatFloor();
    WorldState with = worldWithFallingRound(WeaponType::k_grenade_bouncy_explosive);
    WorldState without = with;
    for (int i = 0; i < 150; ++i) {
        WorldStepEvents events;
        with = stepWorld(with, WorldInput{}, map, nullptr, &events);
        without = stepWorld(without, WorldInput{}, map);
        ASSERT_EQ(with.projectiles.size(), without.projectiles.size()) << i;
        for (std::size_t p = 0; p < with.projectiles.size(); ++p) {
            EXPECT_QUANTITY_EQ(with.projectiles[p].live.position.x,
                               without.projectiles[p].live.position.x);
            EXPECT_QUANTITY_EQ(with.projectiles[p].live.position.z,
                               without.projectiles[p].live.position.z);
            EXPECT_QUANTITY_EQ(with.projectiles[p].live.velocity.z,
                               without.projectiles[p].live.velocity.z);
        }
        EXPECT_EQ(with.tick, without.tick);
    }
}

}  // namespace
}  // namespace unbound
