/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/overview/beams.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

Vec3Point<ExactLength> at(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

#define EXPECT_POINT_EQ(a, b)            \
    do {                                 \
        auto const& lhs_ = (a);          \
        auto const& rhs_ = (b);          \
        EXPECT_EQ(lhs_.x, rhs_.x) << #a; \
        EXPECT_EQ(lhs_.y, rhs_.y) << #a; \
        EXPECT_EQ(lhs_.z, rhs_.z) << #a; \
    } while (false)

// A live round of `weapon` fired at `origin`, now between `prev` and `pos` (prev deliberately not
// the origin, and the origin deliberately off the prev-pos line).
ProjectileState live(std::uint64_t id, weapon::WeaponType w,
                     Vec3Point<ExactLength> origin = at(-7, 33, 999),
                     Vec3Point<ExactLength> prev = at(50'000, 0, 1000),
                     Vec3Point<ExactLength> pos = at(100'000, 0, 1000)) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.weapon = w;
    p.spawn.origin = origin;
    p.spawn.owner = 4;
    p.spawn.owner_team = 2;
    p.spawn.spawn_timestamp = tickFromNanos(3 * k_physics_tick_ns);
    p.live.prev_position = prev;
    p.live.position = pos;
    return p;
}

EndedRound ended(std::uint64_t id, weapon::WeaponType w) {
    EndedRound r;
    r.id = id;
    r.weapon = w;
    r.muzzle = at(-1000, 2000, 300);
    r.spawn_tick = tickFromNanos(5 * k_physics_tick_ns);
    r.end_position = at(40'000, -7'000, 900);
    r.end_tick = tickFromNanos(9 * k_physics_tick_ns);
    r.owner = 6;
    r.owner_team = 1;
    return r;
}

constexpr weapon::WeaponType k_rail = weapon::WeaponType::k_railgun;
constexpr weapon::WeaponType k_disc = weapon::WeaponType::k_disc_launcher_m;
constexpr weapon::WeaponType k_flag = weapon::WeaponType::k_flag_throw;

TEST(RoundBeamsTest, TestPremisesOnTheWeaponKinds) {
    EXPECT_TRUE(isBeamProjectile(weapon::projectile(k_rail)));
    EXPECT_FALSE(isBeamProjectile(weapon::projectile(k_disc)));
    EXPECT_EQ(weapon::projectile(k_flag), weapon::ProjectileType::k_flag);
}

TEST(RoundBeamsTest, EmptyInputsGiveAnEmptyResult) { EXPECT_TRUE(roundBeams({}, {}).empty()); }

TEST(RoundBeamsTest, ALiveRailRoundGivesOneBeamALiveDiscOrFlagNone) {
    std::vector<ProjectileState> const rail = {live(1, k_rail)};
    EXPECT_EQ(roundBeams(rail, {}).size(), 1u);
    std::vector<ProjectileState> const others = {live(2, k_disc), live(3, k_flag)};
    EXPECT_TRUE(roundBeams(others, {}).empty());
}

TEST(RoundBeamsTest, AnEndedRailRoundGivesOneBeamAnEndedDiscOrFlagNone) {
    std::vector<EndedRound> const rail = {ended(1, k_rail)};
    EXPECT_EQ(roundBeams({}, rail).size(), 1u);
    std::vector<EndedRound> const others = {ended(2, k_disc), ended(3, k_flag)};
    EXPECT_TRUE(roundBeams({}, others).empty());
}

TEST(RoundBeamsTest, ALiveBeamRunsFromItsSpawnOriginToItsPositionEvenOffTheLine) {
    std::vector<ProjectileState> const projectiles = {live(1, k_rail)};
    std::vector<RoundBeam> const beams = roundBeams(projectiles, {});
    ASSERT_EQ(beams.size(), 1u);
    EXPECT_POINT_EQ(beams[0].start, projectiles[0].spawn.origin);
    EXPECT_POINT_EQ(beams[0].end, projectiles[0].live.position);
}

TEST(RoundBeamsTest, ADespawningLiveBeamStillRunsFromItsSpawnOrigin) {
    ProjectileState p = live(1, k_rail);
    p.live.should_despawn = true;
    std::vector<ProjectileState> const projectiles = {p};
    std::vector<RoundBeam> const beams = roundBeams(projectiles, {});
    ASSERT_EQ(beams.size(), 1u);
    EXPECT_POINT_EQ(beams[0].start, p.spawn.origin);
    EXPECT_POINT_EQ(beams[0].end, p.live.position);
}

TEST(RoundBeamsTest, AnEndedBeamRunsFromItsMuzzleToItsEndPosition) {
    std::vector<EndedRound> const rounds = {ended(9, k_rail)};
    std::vector<RoundBeam> const beams = roundBeams({}, rounds);
    ASSERT_EQ(beams.size(), 1u);
    EXPECT_POINT_EQ(beams[0].start, rounds[0].muzzle);
    EXPECT_POINT_EQ(beams[0].end, rounds[0].end_position);
}

TEST(RoundBeamsTest, ARoundBothLiveAndEndedGivesOneBeamFromTheLiveRound) {
    std::vector<ProjectileState> const projectiles = {live(7, k_rail)};
    std::vector<EndedRound> const rounds = {ended(7, k_rail)};
    std::vector<RoundBeam> const beams = roundBeams(projectiles, rounds);
    ASSERT_EQ(beams.size(), 1u);
    EXPECT_POINT_EQ(beams[0].start, projectiles[0].spawn.origin);
    EXPECT_POINT_EQ(beams[0].end, projectiles[0].live.position);
    EXPECT_EQ(beams[0].spawn_tick, projectiles[0].spawn.spawn_timestamp);
    EXPECT_EQ(beams[0].owner, projectiles[0].spawn.owner);
}

TEST(RoundBeamsTest, LiveBeamsComeFirstInProjectilesOrderThenEndedInEndedOrder) {
    std::vector<ProjectileState> const projectiles = {live(30, k_rail), live(31, k_disc),
                                                      live(12, k_rail)};
    std::vector<EndedRound> const rounds = {ended(50, k_rail), ended(51, k_disc),
                                            ended(40, k_rail)};
    std::vector<RoundBeam> const beams = roundBeams(projectiles, rounds);
    ASSERT_EQ(beams.size(), 4u);
    EXPECT_EQ(beams[0].round_id, 30u);
    EXPECT_EQ(beams[1].round_id, 12u);
    EXPECT_EQ(beams[2].round_id, 50u);
    EXPECT_EQ(beams[3].round_id, 40u);
}

TEST(RoundBeamsTest, ALiveBeamCopiesIdSpawnTickKindOwnerAndTeam) {
    ProjectileState p = live(11, k_rail);
    p.spawn.owner = 77;
    p.spawn.owner_team = 3;
    std::vector<ProjectileState> const projectiles = {p};
    std::vector<RoundBeam> const beams = roundBeams(projectiles, {});
    ASSERT_EQ(beams.size(), 1u);
    EXPECT_EQ(beams[0].round_id, 11u);
    EXPECT_EQ(beams[0].spawn_tick, p.spawn.spawn_timestamp);
    EXPECT_EQ(beams[0].kind, projectileBody(p));
    EXPECT_EQ(beams[0].owner, 77u);
    EXPECT_EQ(beams[0].owner_team, 3);
}

TEST(RoundBeamsTest, AnEndedBeamCopiesIdSpawnTickKindOwnerAndTeam) {
    EndedRound r = ended(12, k_rail);
    r.owner = 88;
    r.owner_team = 2;
    std::vector<EndedRound> const rounds = {r};
    std::vector<RoundBeam> const beams = roundBeams({}, rounds);
    ASSERT_EQ(beams.size(), 1u);
    EXPECT_EQ(beams[0].round_id, 12u);
    EXPECT_EQ(beams[0].spawn_tick, r.spawn_tick);
    EXPECT_EQ(beams[0].kind, weapon::projectile(r.weapon));
    EXPECT_EQ(beams[0].owner, 88u);
    EXPECT_EQ(beams[0].owner_team, 2);
}

}  // namespace
}  // namespace unbound
