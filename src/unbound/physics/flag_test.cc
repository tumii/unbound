/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/flag.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// physics/flag.hpp's data plus its pure predicates -- initialFlags,
// armCanHandleFlag, flagTouches, flagIndexHeldBy.
namespace unbound {
namespace {

// --- initialFlags ---

TEST(InitialFlagsTest, MapWithNoObjectivesYieldsAnEmptyVector) {
    GameMap map;
    EXPECT_TRUE(initialFlags(map).empty());
}

TEST(InitialFlagsTest, TwoFlagStandObjectivesYieldTwoHomeFlagsInOrder) {
    GameMap map;
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, -5000.0, 1234.5, 100.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 6000.0, -321.0, 0.0});

    std::vector<FlagState> const flags = initialFlags(map);
    ASSERT_EQ(flags.size(), 2u);

    EXPECT_EQ(flags[0].spawn.team_id, 1);
    EXPECT_EQ(toMillimeters(flags[0].spawn.stand.x), -5000);
    EXPECT_EQ(toMillimeters(flags[0].spawn.stand.y), 1235);  // rounded from 1234.5
    EXPECT_EQ(toMillimeters(flags[0].spawn.stand.z), 100);
    EXPECT_EQ(toMillimeters(flags[0].live.position.x), toMillimeters(flags[0].spawn.stand.x));
    EXPECT_EQ(toMillimeters(flags[0].live.position.y), toMillimeters(flags[0].spawn.stand.y));
    EXPECT_EQ(toMillimeters(flags[0].live.position.z), toMillimeters(flags[0].spawn.stand.z));
    EXPECT_EQ(flags[0].live.phase, FlagPhase::k_home);
    EXPECT_EQ(flags[0].live.holder, 0u);
    EXPECT_EQ(flags[0].live.return_remaining_ns, 0 * ns);

    EXPECT_EQ(flags[1].spawn.team_id, 2);
    EXPECT_EQ(toMillimeters(flags[1].spawn.stand.x), 6000);
    EXPECT_EQ(toMillimeters(flags[1].spawn.stand.y), -321);
    EXPECT_EQ(toMillimeters(flags[1].spawn.stand.z), 0);
    EXPECT_EQ(flags[1].live.phase, FlagPhase::k_home);
    EXPECT_EQ(flags[1].live.holder, 0u);
    EXPECT_EQ(flags[1].live.return_remaining_ns, 0 * ns);
}

TEST(InitialFlagsTest, AFlagGetsItsStandsZoneAndNoOwner) {
    GameMap map;
    map.objectives = {
        MapObjective{.kind = ObjectiveKind::k_flag_stand, .team_id = 0, .zone_index = 3},
        MapObjective{.kind = ObjectiveKind::k_flag_stand, .team_id = 1},
        MapObjective{.kind = ObjectiveKind::k_flag_stand, .team_id = 0}};

    std::vector<FlagState> const flags = initialFlags(map);

    ASSERT_EQ(flags.size(), 3u);
    EXPECT_EQ(flags[0].spawn.team_id, 0);
    EXPECT_EQ(flags[0].spawn.zone_index, 3);
    EXPECT_EQ(flags[1].spawn.zone_index, k_flag_no_zone);
    EXPECT_EQ(flags[2].spawn.zone_index, k_flag_no_zone);
    for (FlagState const& flag : flags) EXPECT_EQ(flag.live.owner_team, 0);
}

// --- flagTouches ---

FlagState flagAt(double x_mm, double y_mm, double z_mm) {
    FlagState flag;
    flag.live.position = Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
                                                exactLengthFromMm(static_cast<std::int64_t>(y_mm)),
                                                exactLengthFromMm(static_cast<std::int64_t>(z_mm))};
    return flag;
}

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(y_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(z_mm))};
}

TEST(FlagTouchesTest, ExactlyAtThePoleBaseTouches) {
    FlagState const flag = flagAt(0.0, 0.0, 0.0);
    EXPECT_TRUE(flagTouches(flag, pointAt(0.0, 0.0, 0.0)));
}

TEST(FlagTouchesTest, HorizontalDistanceAtTheGrabRadiusTouchesOneMmPastDoesNot) {
    FlagState const flag = flagAt(0.0, 0.0, 0.0);
    EXPECT_TRUE(flagTouches(flag, pointAt(1500.0, 0.0, 0.0)));
    EXPECT_FALSE(flagTouches(flag, pointAt(1501.0, 0.0, 0.0)));
}

TEST(FlagTouchesTest, VerticalDistanceAtTheGrabHalfHeightTouchesBothSignsOneMmPastDoesNot) {
    FlagState const flag = flagAt(0.0, 0.0, 0.0);
    EXPECT_TRUE(flagTouches(flag, pointAt(0.0, 0.0, 3000.0)));
    EXPECT_TRUE(flagTouches(flag, pointAt(0.0, 0.0, -3000.0)));
    EXPECT_FALSE(flagTouches(flag, pointAt(0.0, 0.0, 3001.0)));
    EXPECT_FALSE(flagTouches(flag, pointAt(0.0, 0.0, -3001.0)));
}

TEST(FlagTouchesTest, BothBoundsSimultaneouslyStillTouches) {
    FlagState const flag = flagAt(0.0, 0.0, 0.0);
    EXPECT_TRUE(flagTouches(flag, pointAt(1500.0, 0.0, 3000.0)));
}

TEST(FlagTouchesTest, IgnoresPhase) {
    FlagState flag = flagAt(0.0, 0.0, 0.0);
    flag.live.phase = FlagPhase::k_flying;
    EXPECT_TRUE(flagTouches(flag, pointAt(0.0, 0.0, 0.0)));
}

// --- flagThrowSpeed ---

// flagThrowSpeed's own contract is a specific formula over two OTHER
// tables (the arm-throw weapon spec and the grenade's own physics row), computed independently
// here rather than by calling flagThrowSpeed() itself for the expected value.
TEST(FlagThrowSpeedTest, EqualsTheArmThrowEnergyFormulaFromTheWeaponAndProjectileTables) {
    double const grenade_mass_kg =
        weapon::describe(weapon::ProjectileType::k_grenade).mass.numerical_value_in(kg);
    double const flag_mass_kg =
        weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg);
    double const arm_launch_speed_mm_per_s = launchSpeedMmPerSecond(weapon::k_default_arm_throw);
    Speed const expected =
        arm_launch_speed_mm_per_s * std::sqrt(grenade_mass_kg / flag_mass_kg) * mm / s;

    EXPECT_QUANTITY_NEAR(expected, flagThrowSpeed(), 0.01 * (mm / s));
}

TEST(FlagThrowSpeedTest, IsBelowTheArmThrowSpeedWhileTheFlagBodyOutweighsTheGrenadeBody) {
    ASSERT_GT(weapon::describe(weapon::ProjectileType::k_flag).mass,
              weapon::describe(weapon::ProjectileType::k_grenade).mass);
    EXPECT_LT(flagThrowSpeed(), Speed{weapon::k_arm_throw_speed});
}

// --- flagCarryVelocityCorrection ---
// The flag's own contribution to its carrier's velocity change.
// Compared against the formula with the named constants, not literals.

TEST(FlagCarryVelocityCorrectionTest, ZeroVelocityAndZeroDvNonGravityGivesZero) {
    Vec3<Speed> const zero{};
    Vec3<Speed> const result = flagCarryVelocityCorrection(
        suit::describe(suit::SuitType::k_light).mass, zero, zero, 10'000'000 * ns);
    EXPECT_QUANTITY_EQ(0.0 * (m / s), result.x);
    EXPECT_QUANTITY_EQ(0.0 * (m / s), result.y);
    EXPECT_QUANTITY_EQ(0.0 * (m / s), result.z);
}

TEST(FlagCarryVelocityCorrectionTest, ThrustOnlyGivesExactlyMinusShareTimesDv) {
    Vec3<Speed> const zero_v{};
    Vec3<Speed> const dv{2.0 * (m / s), -1.0 * (m / s), 0.5 * (m / s)};
    KilogramF64 const suit_mass = suit::describe(suit::SuitType::k_medium).mass;
    double const share = (weapon::describe(weapon::ProjectileType::k_flag).mass /
                          (suit_mass + weapon::describe(weapon::ProjectileType::k_flag).mass))
                             .numerical_value_in(mp_units::one);
    Vec3<Speed> const expected = dv * (-share);

    Vec3<Speed> const result = flagCarryVelocityCorrection(suit_mass, zero_v, dv, 10'000'000 * ns);
    EXPECT_QUANTITY_NEAR(expected.x, result.x, 1e-9 * (m / s));
    EXPECT_QUANTITY_NEAR(expected.y, result.y, 1e-9 * (m / s));
    EXPECT_QUANTITY_NEAR(expected.z, result.z, 1e-9 * (m / s));
}

TEST(FlagCarryVelocityCorrectionTest, DragOnlyOpposesVelocityAndIsQuadraticInSpeed) {
    Vec3<Speed> const zero_dv{};
    Vec3<Speed> const v{30.0 * (m / s), 0.0 * (m / s), 0.0 * (m / s)};
    Vec3<Speed> const v2 = v * 2.0;
    NanosecondI64 const dt = 10'000'000 * ns;

    Vec3<Speed> const result1 =
        flagCarryVelocityCorrection(suit::describe(suit::SuitType::k_light).mass, v, zero_dv, dt);
    Vec3<Speed> const result2 =
        flagCarryVelocityCorrection(suit::describe(suit::SuitType::k_light).mass, v2, zero_dv, dt);

    EXPECT_LT(result1.x.numerical_value_in(m / s), 0.0);
    EXPECT_QUANTITY_NEAR(0.0 * (m / s), result1.y, 1e-12 * (m / s));
    EXPECT_QUANTITY_NEAR(0.0 * (m / s), result1.z, 1e-12 * (m / s));

    double const magnitude1 = std::abs(result1.x.numerical_value_in(m / s));
    double const magnitude2 = std::abs(result2.x.numerical_value_in(m / s));
    EXPECT_NEAR(magnitude2, magnitude1 * 4.0, magnitude1 * 4.0 * 1e-9);
}

TEST(FlagCarryVelocityCorrectionTest, PureZVelocityGivesACorrectionAlongZOnly) {
    Vec3<Speed> const zero_dv{};
    Vec3<Speed> const v{0.0 * (m / s), 0.0 * (m / s), 20.0 * (m / s)};
    Vec3<Speed> const result = flagCarryVelocityCorrection(
        suit::describe(suit::SuitType::k_light).mass, v, zero_dv, 10'000'000 * ns);
    EXPECT_QUANTITY_NEAR(0.0 * (m / s), result.x, 1e-12 * (m / s));
    EXPECT_QUANTITY_NEAR(0.0 * (m / s), result.y, 1e-12 * (m / s));
    EXPECT_LT(result.z.numerical_value_in(m / s), 0.0);
}

TEST(FlagCarryVelocityCorrectionTest, DiagonalVelocityGivesACorrectionAlongTheSameDiagonal) {
    Vec3<Speed> const zero_dv{};
    Vec3<Speed> const v{10.0 * (m / s), 10.0 * (m / s), 10.0 * (m / s)};
    Vec3<Speed> const result = flagCarryVelocityCorrection(
        suit::describe(suit::SuitType::k_light).mass, v, zero_dv, 10'000'000 * ns);
    double const x = result.x.numerical_value_in(m / s);
    double const y = result.y.numerical_value_in(m / s);
    double const z = result.z.numerical_value_in(m / s);
    EXPECT_LT(x, 0.0);
    EXPECT_NEAR(x, y, std::abs(x) * 1e-9 + 1e-12);
    EXPECT_NEAR(y, z, std::abs(y) * 1e-9 + 1e-12);
}

// The share is (m_flag / (suit_mass + m_flag)) -- monotonically decreasing in
// suit_mass -- so all three suit masses must order the same way: light > medium > heavy.
TEST(FlagCarryVelocityCorrectionTest, TheThreeSuitsOrderStrictlyByMassAllElseEqual) {
    Vec3<Speed> const v{10.0 * (m / s), 5.0 * (m / s), 0.0 * (m / s)};
    Vec3<Speed> const dv{1.0 * (m / s), 0.0 * (m / s), 0.0 * (m / s)};
    NanosecondI64 const dt = 10'000'000 * ns;

    double const light = magnitude(flagCarryVelocityCorrection(
                                       suit::describe(suit::SuitType::k_light).mass, v, dv, dt))
                             .numerical_value_in(m / s);
    double const medium = magnitude(flagCarryVelocityCorrection(
                                        suit::describe(suit::SuitType::k_medium).mass, v, dv, dt))
                              .numerical_value_in(m / s);
    double const heavy = magnitude(flagCarryVelocityCorrection(
                                       suit::describe(suit::SuitType::k_heavy).mass, v, dv, dt))
                             .numerical_value_in(m / s);

    EXPECT_GT(light, medium);
    EXPECT_GT(medium, heavy);
}

// The drag term reads the k_flag body's own air drag and mass from the projectile table.
TEST(FlagCarryVelocityCorrectionTest, DragOnlyCorrectionFollowsTheFlagBodysTableDrag) {
    weapon::ProjectileDescription const& body = weapon::describe(weapon::ProjectileType::k_flag);
    KilogramF64 const suit_mass = suit::describe(suit::SuitType::k_medium).mass;
    Vec3<Speed> const v{20.0 * (m / s), 0.0 * (m / s), -15.0 * (m / s)};
    NanosecondI64 const dt = 10'000'000 * ns;
    double const share = (body.mass / (suit_mass + body.mass)).numerical_value_in(mp_units::one);
    Vec3<Speed> const expected = v * (body.air_drag * magnitude(v)) * dt * (-share);

    Vec3<Speed> const result = flagCarryVelocityCorrection(suit_mass, v, Vec3<Speed>{}, dt);

    EXPECT_QUANTITY_NEAR(expected.x, result.x, 1e-9 * (m / s));
    EXPECT_QUANTITY_NEAR(expected.y, result.y, 1e-9 * (m / s));
    EXPECT_QUANTITY_NEAR(expected.z, result.z, 1e-9 * (m / s));
}

// Only the drag contribution (velocity * |v| * dt) scales with dt -- dv_non_gravity is already a
// per-tick change, not a rate -- so with dv_non_gravity held at zero, doubling dt must exactly
// double the correction.
TEST(FlagCarryVelocityCorrectionTest, DragOnlyCorrectionScalesLinearlyWithDt) {
    Vec3<Speed> const zero_dv{};
    Vec3<Speed> const v{20.0 * (m / s), 0.0 * (m / s), 0.0 * (m / s)};
    NanosecondI64 const dt = 5'000'000 * ns;
    NanosecondI64 const dt2 = 2 * dt;

    Vec3<Speed> const result1 =
        flagCarryVelocityCorrection(suit::describe(suit::SuitType::k_medium).mass, v, zero_dv, dt);
    Vec3<Speed> const result2 =
        flagCarryVelocityCorrection(suit::describe(suit::SuitType::k_medium).mass, v, zero_dv, dt2);

    double const magnitude1 = magnitude(result1).numerical_value_in(m / s);
    double const magnitude2 = magnitude(result2).numerical_value_in(m / s);
    EXPECT_GT(magnitude1, 0.0) << "test setup: v != 0 must produce a nonzero drag correction";
    EXPECT_NEAR(magnitude2, magnitude1 * 2.0, magnitude1 * 2.0 * 1e-9);
}

// \pre allows any dt > 0, down to the smallest representable positive tick -- the pure formula
// must stay well-behaved (correctly signed, and smaller than a normal 10ms tick's own result)
// rather than blowing up or flipping sign at that edge.
TEST(FlagCarryVelocityCorrectionTest, AVerySmallPositiveDtStillOpposesVelocityAndStaysSmall) {
    Vec3<Speed> const zero_dv{};
    Vec3<Speed> const v{20.0 * (m / s), 0.0 * (m / s), 0.0 * (m / s)};
    NanosecondI64 const tiny_dt = 1 * ns;
    NanosecondI64 const normal_dt = 10'000'000 * ns;

    Vec3<Speed> const tiny_result = flagCarryVelocityCorrection(
        suit::describe(suit::SuitType::k_medium).mass, v, zero_dv, tiny_dt);
    Vec3<Speed> const normal_result = flagCarryVelocityCorrection(
        suit::describe(suit::SuitType::k_medium).mass, v, zero_dv, normal_dt);

    EXPECT_LT(tiny_result.x.numerical_value_in(m / s), 0.0) << "still opposes velocity";
    EXPECT_LT(magnitude(tiny_result).numerical_value_in(m / s),
              magnitude(normal_result).numerical_value_in(m / s));
}

// Thrust and drag together: the documented formula with m and c read from the k_flag row.
TEST(FlagCarryVelocityCorrectionTest, ThrustAndDragTogetherFollowTheFormulaFromTheFlagRow) {
    weapon::ProjectileDescription const& body = weapon::describe(weapon::ProjectileType::k_flag);
    KilogramF64 const suit_mass = suit::describe(suit::SuitType::k_heavy).mass;
    Vec3<Speed> const v{25.0 * (m / s), -10.0 * (m / s), 5.0 * (m / s)};
    Vec3<Speed> const dv{0.3 * (m / s), 0.1 * (m / s), -0.2 * (m / s)};
    NanosecondI64 const dt = 10'000'000 * ns;
    double const share = (body.mass / (suit_mass + body.mass)).numerical_value_in(mp_units::one);
    Vec3<Speed> const expected = (dv + v * (body.air_drag * magnitude(v)) * dt) * (-share);

    Vec3<Speed> const result = flagCarryVelocityCorrection(suit_mass, v, dv, dt);

    EXPECT_QUANTITY_NEAR(expected.x, result.x, 1e-9 * (m / s));
    EXPECT_QUANTITY_NEAR(expected.y, result.y, 1e-9 * (m / s));
    EXPECT_QUANTITY_NEAR(expected.z, result.z, 1e-9 * (m / s));
}

// With dv_non_gravity not pointing against the velocity (along or across it) the correction
// opposes both.
TEST(FlagCarryVelocityCorrectionTest, OpposesBothTheThrustAndTheVelocity) {
    KilogramF64 const suit_mass = suit::describe(suit::SuitType::k_light).mass;
    NanosecondI64 const dt = 10'000'000 * ns;
    Vec3<Speed> const v{30.0 * (m / s), 0.0 * (m / s), 0.0 * (m / s)};
    for (Vec3<Speed> const& dv : {Vec3<Speed>{0.5 * (m / s), 0.0 * (m / s), 0.0 * (m / s)},
                                  Vec3<Speed>{0.0 * (m / s), 0.5 * (m / s), 0.0 * (m / s)},
                                  Vec3<Speed>{0.0 * (m / s), 0.0 * (m / s), 2.0 * (m / s)}}) {
        Vec3<Speed> const c = flagCarryVelocityCorrection(suit_mass, v, dv, dt);
        EXPECT_LT(dot(c, dv).numerical_value_in(m * m / (s * s)), 0.0);
        EXPECT_LT(dot(c, v).numerical_value_in(m * m / (s * s)), 0.0);
    }
}

// |result| <= |dv_non_gravity| + c |v|^2 dt, c from the k_flag row, for every suit.
TEST(FlagCarryVelocityCorrectionTest, MagnitudeNeverExceedsThrustPlusTheFlagBodysDrag) {
    weapon::ProjectileDescription const& body = weapon::describe(weapon::ProjectileType::k_flag);
    NanosecondI64 const dt = 10'000'000 * ns;
    Vec3<Speed> const v{40.0 * (m / s), 20.0 * (m / s), -30.0 * (m / s)};
    Vec3<Speed> const dv{-1.0 * (m / s), 2.0 * (m / s), 0.5 * (m / s)};
    Speed const bound = magnitude(dv) + body.air_drag * magnitude(v) * magnitude(v) * dt;
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Vec3<Speed> const c = flagCarryVelocityCorrection(suit::describe(t).mass, v, dv, dt);
        EXPECT_LE(magnitude(c), bound);
    }
}

// dv_non_gravity against the velocity: only the sum dv + c|v|v dt is promised to be opposed.
TEST(FlagCarryVelocityCorrectionTest,
     AlwaysOpposesThrustPlusDragEvenWhenThrustPointsAgainstVelocity) {
    weapon::ProjectileDescription const& body = weapon::describe(weapon::ProjectileType::k_flag);
    KilogramF64 const suit_mass = suit::describe(suit::SuitType::k_medium).mass;
    NanosecondI64 const dt = 10'000'000 * ns;
    Vec3<Speed> const v{30.0 * (m / s), 5.0 * (m / s), 0.0 * (m / s)};
    for (Vec3<Speed> const& dv : {Vec3<Speed>{-0.5 * (m / s), 0.0 * (m / s), 0.0 * (m / s)},
                                  Vec3<Speed>{-3.0 * (m / s), 1.0 * (m / s), 0.0 * (m / s)},
                                  Vec3<Speed>{-0.1 * (m / s), 0.0 * (m / s), 0.2 * (m / s)}}) {
        ASSERT_LT(dot(dv, v).numerical_value_in(m * m / (s * s)), 0.0);
        Vec3<Speed> const sum = dv + v * (body.air_drag * magnitude(v)) * dt;
        Vec3<Speed> const c = flagCarryVelocityCorrection(suit_mass, v, dv, dt);
        EXPECT_LT(dot(c, sum).numerical_value_in(m * m / (s * s)), 0.0);
    }
}

// --- flagIndexHeldBy ---

TEST(FlagIndexHeldByTest, NoFlagCarriedYieldsNullopt) {
    std::vector<FlagState> flags(2);
    EXPECT_EQ(flagIndexHeldBy(flags, 7), std::nullopt);
}

TEST(FlagIndexHeldByTest, ReturnsTheIndexOfTheFlagCarriedByTheGivenAgent) {
    std::vector<FlagState> flags(3);
    flags[2].live.phase = FlagPhase::k_carried;
    flags[2].live.holder = 7;
    ASSERT_EQ(flagIndexHeldBy(flags, 7), 2u);
}

TEST(FlagIndexHeldByTest, ADroppedFlagWithAStaleHolderFieldIsNotCounted) {
    std::vector<FlagState> flags(1);
    flags[0].live.phase = FlagPhase::k_dropped;
    flags[0].live.holder = 7;  // stale: meaningful only while k_carried
    EXPECT_EQ(flagIndexHeldBy(flags, 7), std::nullopt);
}

// --- flagHandleable: phase x same/other team x team 0 ---

TEST(FlagHandleableTest, FollowsTheGrabOrReturnRuleOverEveryPhaseAndTeam) {
    struct Case {
        FlagPhase phase;
        bool other_team_may_grab;
        bool own_team_may_return;
    };
    for (Case const c :
         {Case{FlagPhase::k_home, true, false}, Case{FlagPhase::k_dropped, true, true},
          Case{FlagPhase::k_carried, false, false}, Case{FlagPhase::k_flying, false, false}}) {
        FlagState flag;
        flag.spawn.team_id = 1;
        flag.live.phase = c.phase;
        EXPECT_EQ(flagHandleable(flag, 2), c.other_team_may_grab) << static_cast<int>(c.phase);
        EXPECT_EQ(flagHandleable(flag, 0), c.other_team_may_grab) << "team 0 is another team";
        EXPECT_EQ(flagHandleable(flag, 1), c.own_team_may_return) << static_cast<int>(c.phase);
    }
}

}  // namespace
}  // namespace unbound
