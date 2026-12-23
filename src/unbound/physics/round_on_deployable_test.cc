/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// stepWorld's "Rounds on deployables" contract (world_state.hpp): one tick of a round reaching a
// box deployable on a flat floor, for each class of round the contract names.
#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::uint64_t k_owner = 7;
constexpr std::uint64_t k_box = 3;
constexpr std::int32_t k_box_hitpoints = 1'000'000;

/// \brief A world with `w`'s round just short of a box's face, closing at `speed_mm_s`.
WorldState roundFacingBox(WeaponType w, std::int64_t speed_mm_s, std::uint8_t owner_team = 0,
                          std::uint8_t box_team = 0) {
    WorldState world;
    world.rules.constraint = freeHeading();

    PlayerState owner;
    owner.spawn.agent_id = k_owner;
    owner.spawn.team_id = owner_team;
    owner.live.vitals.armor = 1'000'000;
    owner.live.body.position = Vec3Point<ExactLength>{-5000 * mm, 0 * mm, 0 * mm};
    world.agents = {owner};

    DeployableState box;
    box.spawn.id = k_box;
    box.spawn.team_id = box_team;
    box.live.center = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 800 * mm};
    box.spawn.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 300 * mm};
    box.spawn.hitpoints_max = k_box_hitpoints;
    box.live.hitpoints = k_box_hitpoints;
    world.deployables = {box};

    ProjectileState round;
    round.spawn.weapon = w;
    round.spawn.owner = k_owner;
    round.spawn.owner_team = owner_team;
    round.spawn.spawn_timestamp = world.tick;
    round.live.position = Vec3Point<ExactLength>{500 * mm, 0 * mm, 800 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};
    world.projectiles = {round};
    return world;
}

/// \brief What one tick did to the box.
struct Outcome {
    /// directImpactHitpoints, immovable, at the round's pre-step speed
    std::int32_t expected = 0;
    /// hitpoints the box lost
    std::int32_t removed = 0;
    std::vector<DeployableDamageEvent> events;
    WorldState next;
};

Outcome step(WorldState const& world, GameMap const& map = flatFloor()) {
    Outcome out;
    ProjectileState const& round = world.projectiles[0];
    out.expected = directImpactHitpoints(round.spawn.weapon, std::nullopt,
                                         magnitude(Vec3<Speed>{round.live.velocity}));
    EXPECT_EQ(worldSolids(map, world.deployables).size(), map.structures.size() + 1)
        << "setup: the box is a solid past the map's own structures";
    WorldStepEvents events;
    out.next = stepWorld(world, WorldInput{}, map, nullptr, &events);
    out.removed = k_box_hitpoints - out.next.deployables[0].live.hitpoints;
    out.events = events.deployable_damage;
    return out;
}

void expectOneEventOfTheDemand(Outcome const& o) {
    ASSERT_GT(o.expected, 0);
    EXPECT_EQ(o.removed, o.expected);
    ASSERT_EQ(o.events.size(), 1u);
    EXPECT_EQ(o.events[0].amount, o.expected);
    EXPECT_EQ(o.events[0].source_owner, k_owner);
    EXPECT_EQ(o.events[0].deployable_id, k_box);
}

TEST(RoundOnDeployableTest, AnExplodingRoundDealsItsDirectHitOnTopOfItsBlast) {
    Outcome const o = step(roundFacingBox(WeaponType::k_disc_launcher_s, 100'000));
    ASSERT_GT(o.expected, 0);
    std::int32_t matching = 0;
    std::int32_t total = 0;
    for (DeployableDamageEvent const& e : o.events) {
        total += e.amount;
        if (e.amount == o.expected) ++matching;
    }
    EXPECT_GE(matching, 1);
    EXPECT_GE(o.removed, o.expected);
    EXPECT_EQ(total, o.removed);
}

TEST(RoundOnDeployableTest, ABouncingRoundDealsItsDemandAndKeepsFlying) {
    Outcome const o = step(roundFacingBox(WeaponType::k_ball_launcher, 100'000));
    expectOneEventOfTheDemand(o);
    ASSERT_EQ(o.next.projectiles.size(), 1u);
    EXPECT_LT(o.next.projectiles[0].live.velocity.x, 0 * mm / s) << "it bounced back";
}

TEST(RoundOnDeployableTest, AStoppingRoundDealsItsDemand) {
    for (WeaponType const w : {WeaponType::k_chaingun_s, WeaponType::k_shuriken_launcher_l}) {
        expectOneEventOfTheDemand(step(roundFacingBox(w, 100'000)));
    }
}

TEST(RoundOnDeployableTest, AnUnarmedRoundDealsItsDemand) {
    WorldState const world = roundFacingBox(WeaponType::k_mortar, 100'000);
    ASSERT_FALSE(contactRule(world.projectiles[0], world.tick).armed);
    expectOneEventOfTheDemand(step(world));
}

TEST(RoundOnDeployableTest, AShockwavePartDealsItsDemand) {
    ASSERT_EQ(weapon::projectile(WeaponType::k_boom_blaster), weapon::ProjectileType::k_shockwave);
    Outcome const o = step(roundFacingBox(WeaponType::k_boom_blaster, 30'000));
    ASSERT_EQ(o.next.projectiles.size(), 1u);
    ASSERT_EQ(o.next.projectiles[0].live.shockwave_hits.bounces, 1)
        << "setup: the part must touch the box";
    expectOneEventOfTheDemand(o);
}

TEST(RoundOnDeployableTest, AShockwavePartAtLaunchSpeedNeverPassesAThinBox) {
    auto const speed =
        static_cast<std::int64_t>(launchSpeedMmPerSecond(WeaponType::k_boom_blaster));
    std::int64_t const travel_mm = speed * k_physics_tick_ns / 1'000'000'000;
    for (std::int64_t const half_thickness : {50, 300, 600}) {
        for (std::int64_t gap = 1; gap < travel_mm; gap += 23) {
            SCOPED_TRACE(::testing::Message()
                         << 2 * half_thickness << " mm box, " << gap << " mm off");
            WorldState world = roundFacingBox(WeaponType::k_boom_blaster, speed);
            world.deployables[0].spawn.half_extents.x = half_thickness * mm;
            std::int64_t const face_mm = 1000 - half_thickness;
            ProjectileState& round = world.projectiles[0];
            round.live.position.x = (face_mm - gap) * mm;
            round.live.prev_position = round.live.position;
            Outcome const o = step(world);
            expectOneEventOfTheDemand(o);
            ASSERT_EQ(o.next.projectiles.size(), 1u);
            EXPECT_LE(toMillimeters(o.next.projectiles[0].live.position.x), face_mm + 1);
            EXPECT_LT(o.next.projectiles[0].live.velocity.x, 0 * mm / s);
        }
    }
}

TEST(RoundOnDeployableTest, ARoundOnTheFloorStopsAtAThinBoxStandingBeforeARegionWall) {
    // The divider's near side is at y = 200.
    GameMap const map = halfHeightDivider();
    constexpr std::int64_t k_face_mm = 300;
    constexpr std::int64_t k_half_thickness_mm = 25;
    for (WeaponType const w : {WeaponType::k_boom_blaster, WeaponType::k_grenade_launcher_s,
                               WeaponType::k_grenade_bouncy_explosive}) {
        auto const speed = static_cast<std::int64_t>(launchSpeedMmPerSecond(w));
        std::int64_t const travel_mm = speed * k_physics_tick_ns / 1'000'000'000;
        weapon::ProjectileType const body = weapon::projectile(w);
        std::int64_t const radius_mm =
            body == weapon::ProjectileType::k_shockwave
                ? 0
                : static_cast<std::int64_t>(weapon::describe(body).radius.numerical_value_in(mm));
        for (std::int64_t const half_height : {50, 100, 300}) {
            for (std::int64_t gap = 1; gap < travel_mm - 5; gap += 23) {
                SCOPED_TRACE(::testing::Message() << weapon::name(w) << ", " << 2 * half_height
                                                  << " mm high, " << gap << " mm off");
                WorldState world = roundFacingBox(w, speed);
                DeployableState& box = world.deployables[0];
                box.live.center = Vec3Point<ExactLength>{
                    0 * mm, (k_face_mm - k_half_thickness_mm) * mm, half_height * mm};
                box.spawn.half_extents =
                    Vec3<ExactLength>{500 * mm, k_half_thickness_mm * mm, half_height * mm};
                ProjectileState& round = world.projectiles[0];
                round.live.position = Vec3Point<ExactLength>{
                    0 * mm, (k_face_mm + radius_mm + gap) * mm, radius_mm * mm};
                round.live.prev_position = round.live.position;
                round.live.velocity = Vec3<ExactSpeed>{0 * mm / s, -speed * mm / s, 0 * mm / s};
                Outcome const o = step(world, map);
                expectOneEventOfTheDemand(o);
                ASSERT_EQ(o.next.projectiles.size(), 1u);
                EXPECT_GE(toMillimeters(o.next.projectiles[0].live.position.y),
                          k_face_mm + radius_mm - 1);
                EXPECT_GT(o.next.projectiles[0].live.velocity.y, 0 * mm / s);
            }
        }
    }
}

TEST(RoundOnDeployableTest, ALandingRoundDealsNone) {
    Outcome const o = step(roundFacingBox(WeaponType::k_flag_throw, 100'000));
    ASSERT_GT(o.expected, 0) << "setup: its rule alone would demand hitpoints";
    EXPECT_EQ(o.removed, 0);
    EXPECT_TRUE(o.events.empty());
}

TEST(RoundOnDeployableTest, ARoundOnItsOwnNumberedTeamsBoxDealsNoneWithoutFriendlyFire) {
    ASSERT_FALSE(damageLands(std::uint8_t{1}, std::uint8_t{1}, false));
    Outcome const o = step(roundFacingBox(WeaponType::k_ball_launcher, 100'000, 1, 1));
    ASSERT_GT(o.expected, 0);
    EXPECT_EQ(o.removed, 0);
    EXPECT_TRUE(o.events.empty());
}

TEST(RoundOnDeployableTest, ARoundOnItsOwnTeamsBoxLandsWithFriendlyFire) {
    WorldState world = roundFacingBox(WeaponType::k_ball_launcher, 100'000, 1, 1);
    world.rules.friendly_fire = true;
    expectOneEventOfTheDemand(step(world));
}

TEST(RoundOnDeployableTest, ARoundOnAnotherTeamsBoxLands) {
    expectOneEventOfTheDemand(step(roundFacingBox(WeaponType::k_ball_launcher, 100'000, 1, 2)));
}

TEST(RoundOnDeployableTest, ADemandThatRoundsToZeroEmitsNoEvent) {
    WorldState world = roundFacingBox(WeaponType::k_ball_launcher, 1);
    // The ball's surface overlaps the face, so the slow round touches it this tick.
    world.projectiles[0].live.position.x = 560 * mm;
    world.projectiles[0].live.prev_position = world.projectiles[0].live.position;
    Outcome const o = step(world);
    ASSERT_LE(o.next.projectiles[0].live.velocity.x, 0 * mm / s)
        << "setup: the ball must touch the box";
    EXPECT_EQ(o.expected, 0);
    EXPECT_EQ(o.removed, 0);
    EXPECT_TRUE(o.events.empty());
}

}  // namespace
}  // namespace unbound
