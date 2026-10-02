// PLAN-sound-design-pass: the BounceEvent side channel. A free round that reflects off a surface
// hard enough is reported once per contact tick through WorldStepEvents::bounces; a resting round
// and a round that ends at its contact are not; collecting events never changes the world.

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/weapon/weapons.hpp"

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
    p.weapon = w;
    p.id = k_round_id;
    p.owner = k_owner;
    p.spawn_timestamp = world.tick;
    p.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, z_mm * mm};
    p.prev_position = p.position;
    p.velocity = Vec3<ExactSpeed>{1500 * mm / s, 0 * mm / s, vz_mm_s * mm / s};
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
    // Every tick before it the round was still falling: this is the first impact.
    for (std::size_t i = 0; i < first; ++i) {
        ASSERT_EQ(ticks[i].world.projectiles.size(), 1U);
        EXPECT_LT(ticks[i].world.projectiles[0].velocity.z, 0 * mm / s) << i;
    }
    ASSERT_EQ(ticks[first].events.bounces.size(), 1U);
    BounceEvent const& b = ticks[first].events.bounces[0];
    ASSERT_EQ(ticks[first].world.projectiles.size(), 1U);
    ProjectileState const& round = ticks[first].world.projectiles[0];
    EXPECT_EQ(b.tick, ticks[first].world.tick);
    EXPECT_EQ(b.owner, k_owner);
    EXPECT_EQ(b.projectile_id, k_round_id);
    EXPECT_EQ(b.weapon, WeaponType::k_grenade_bouncy_explosive);
    EXPECT_GT(b.velocity.z, 0 * mm / s);  // into-face (up) component after the reflection
    EXPECT_QUANTITY_EQ(b.position.x, round.position.x);
    EXPECT_QUANTITY_EQ(b.position.z, round.position.z);
    EXPECT_QUANTITY_EQ(b.velocity.z, round.velocity.z);
}

TEST(BounceEventTest, ARestingGrenadeReportsNone) {
    GameMap const map = flatFloor();
    // A low drop: the first impact is hard enough to count, the round then settles on the floor
    // well before its fuse.
    std::vector<Tick> const ticks =
        run(worldWithFallingRound(WeaponType::k_grenade_bouncy_explosive, 300, -2000), map, 300);
    std::size_t last_bounce = 0;
    int bounces = 0;
    for (std::size_t i = 0; i < ticks.size(); ++i) {
        if (!ticks[i].events.bounces.empty()) {
            last_bounce = i;
            ++bounces;
        }
    }
    ASSERT_GT(bounces, 0);
    // The round comes to rest on the floor well before the run ends, and then stays silent.
    for (std::size_t i = last_bounce + 1; i < ticks.size(); ++i) {
        EXPECT_TRUE(ticks[i].events.bounces.empty()) << i;
    }
    // The last state still holding the live round (its fuse may end it before the run does).
    std::size_t last_held = last_bounce;
    for (std::size_t i = last_bounce; i < ticks.size(); ++i) {
        if (!ticks[i].world.projectiles.empty() && !ticks[i].world.projectiles[0].should_despawn) {
            last_held = i;
        }
    }
    ASSERT_GT(last_held, last_bounce + 50) << "the round never came to rest";
    ProjectileState const& rest = ticks[last_held].world.projectiles.at(0);
    EXPECT_LT(rest.velocity.z, k_bounce_event_min_speed_mm_s * mm / s);
    EXPECT_GT(rest.velocity.z, -k_bounce_event_min_speed_mm_s * mm / s);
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
            EXPECT_QUANTITY_EQ(with.projectiles[p].position.x, without.projectiles[p].position.x);
            EXPECT_QUANTITY_EQ(with.projectiles[p].position.z, without.projectiles[p].position.z);
            EXPECT_QUANTITY_EQ(with.projectiles[p].velocity.z, without.projectiles[p].velocity.z);
        }
        EXPECT_EQ(with.tick, without.tick);
    }
}

}  // namespace
}  // namespace unbound
