#include "src/unbound/physics/flag.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"

// PLAN-flag: physics/flag.hpp's data plus its pure predicates -- initialFlags,
// armCanHandleFlag, flagTouches, flagIndexHeldBy. See the plan's Test contract.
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

    EXPECT_EQ(flags[0].team_id, 1);
    EXPECT_EQ(toMillimeters(flags[0].stand.x), -5000);
    EXPECT_EQ(toMillimeters(flags[0].stand.y), 1235);  // rounded from 1234.5
    EXPECT_EQ(toMillimeters(flags[0].stand.z), 100);
    EXPECT_EQ(toMillimeters(flags[0].position.x), toMillimeters(flags[0].stand.x));
    EXPECT_EQ(toMillimeters(flags[0].position.y), toMillimeters(flags[0].stand.y));
    EXPECT_EQ(toMillimeters(flags[0].position.z), toMillimeters(flags[0].stand.z));
    EXPECT_EQ(flags[0].phase, FlagPhase::k_home);
    EXPECT_EQ(flags[0].holder, 0u);
    EXPECT_EQ(flags[0].return_remaining_ns, 0 * ns);

    EXPECT_EQ(flags[1].team_id, 2);
    EXPECT_EQ(toMillimeters(flags[1].stand.x), 6000);
    EXPECT_EQ(toMillimeters(flags[1].stand.y), -321);
    EXPECT_EQ(toMillimeters(flags[1].stand.z), 0);
    EXPECT_EQ(flags[1].phase, FlagPhase::k_home);
    EXPECT_EQ(flags[1].holder, 0u);
    EXPECT_EQ(flags[1].return_remaining_ns, 0 * ns);
}

// --- armCanHandleFlag ---

TEST(ArmCanHandleFlagTest, TrueForTheNormalArmItemsOnly) {
    EXPECT_TRUE(armCanHandleFlag(ArmItem::k_grenade));
    EXPECT_TRUE(armCanHandleFlag(ArmItem::k_protector_turret));
    EXPECT_FALSE(armCanHandleFlag(ArmItem::k_weapon));
    EXPECT_FALSE(armCanHandleFlag(ArmItem::k_grapple));
    EXPECT_FALSE(armCanHandleFlag(ArmItem::k_flag));
}

// --- flagTouches ---

FlagState flagAt(double x_mm, double y_mm, double z_mm) {
    FlagState flag;
    flag.position = Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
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
    flag.phase = FlagPhase::k_flying;
    EXPECT_TRUE(flagTouches(flag, pointAt(0.0, 0.0, 0.0)));
}

// --- flagProjectileId ---
// PLAN-flag-as-projectile: a flag projectile's id is disjoint from every agent-minted and
// deployable-minted id (bit 62 set, bit 63 clear) and distinct per (flag index, launch).

TEST(FlagProjectileIdTest, HasBit62SetAndBit63Clear) {
    for (std::size_t index : {std::size_t{0}, std::size_t{1}, (std::size_t{1} << 30) - 1}) {
        for (std::uint32_t launch : {0u, 1u, 0xFFFF'FFFFu}) {
            std::uint64_t const id = flagProjectileId(index, launch);
            EXPECT_NE(id & (std::uint64_t{1} << 62), 0u) << index << "/" << launch;
            EXPECT_EQ(id & (std::uint64_t{1} << 63), 0u) << index << "/" << launch;
        }
    }
}

TEST(FlagProjectileIdTest, DistinctForDistinctIndexAndLaunch) {
    std::vector<std::uint64_t> ids;
    for (std::size_t index :
         {std::size_t{0}, std::size_t{1}, std::size_t{2}, (std::size_t{1} << 30) - 1}) {
        for (std::uint32_t launch : {0u, 1u, 2u, 0xFFFF'FFFFu}) {
            ids.push_back(flagProjectileId(index, launch));
        }
    }
    for (std::size_t i = 0; i < ids.size(); ++i) {
        for (std::size_t j = i + 1; j < ids.size(); ++j) EXPECT_NE(ids[i], ids[j]) << i << "," << j;
    }
}

TEST(FlagProjectileIdTest, NeverEqualsAnAgentMintedOrDeployableMintedId) {
    for (std::uint64_t agent : {std::uint64_t{0}, std::uint64_t{1}, (std::uint64_t{1} << 30) - 1}) {
        for (std::uint32_t n : {0u, 1u, 0xFFFF'FFFFu}) {
            std::uint64_t const agent_minted = (agent << 32) | n;
            std::uint64_t const deployable_minted = deployableProjectileId(agent, n);
            for (std::size_t index : {std::size_t{0}, std::size_t{1}}) {
                for (std::uint32_t launch : {0u, 1u, 0xFFFF'FFFFu}) {
                    EXPECT_NE(flagProjectileId(index, launch), agent_minted);
                    EXPECT_NE(flagProjectileId(index, launch), deployable_minted);
                }
            }
        }
    }
}

// --- flagThrowSpeed ---

// PLAN-flag-physics-2: flagThrowSpeed's own contract is a specific formula over two OTHER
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

// The flag body is far heavier than the grenade body, so holding the arm's launch WORK
// constant necessarily gives the flag a lower launch SPEED than the grenade's own arm-throw --
// "check if [flight] is modelled correctly like 10kg" (the backlog's own bug report) is exactly
// this relation, not a literal number.
TEST(FlagThrowSpeedTest, IsBelowTheGrenadesOwnArmThrowLaunchSpeed) {
    Speed const grenade_launch_speed =
        launchSpeedMmPerSecond(weapon::k_default_arm_throw) * (mm / s);
    EXPECT_LT(flagThrowSpeed(), grenade_launch_speed);
}

// --- flagCarryVelocityCorrection ---
// PLAN-flag-carrier-load: the flag's own contribution to its carrier's velocity change. See the
// plan's Test contract -- compared against the formula with the named constants, not literals.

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

TEST(FlagCarryVelocityCorrectionTest, LighterSuitGetsALargerCorrectionThanHeavier) {
    Vec3<Speed> const v{10.0 * (m / s), 5.0 * (m / s), 0.0 * (m / s)};
    Vec3<Speed> const dv{1.0 * (m / s), 0.0 * (m / s), 0.0 * (m / s)};
    NanosecondI64 const dt = 10'000'000 * ns;

    Vec3<Speed> const light =
        flagCarryVelocityCorrection(suit::describe(suit::SuitType::k_light).mass, v, dv, dt);
    Vec3<Speed> const heavy =
        flagCarryVelocityCorrection(suit::describe(suit::SuitType::k_heavy).mass, v, dv, dt);

    EXPECT_GT(magnitude(light).numerical_value_in(m / s),
              magnitude(heavy).numerical_value_in(m / s));
}

// The share is (m_flag / (suit_mass + m_flag)) -- monotonically decreasing in
// suit_mass -- so all three suit masses (not just the light/heavy extremes above) must order the
// same way: light > medium > heavy.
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

// --- flagIndexHeldBy ---

TEST(FlagIndexHeldByTest, NoFlagCarriedYieldsNullopt) {
    std::vector<FlagState> flags(2);
    EXPECT_EQ(flagIndexHeldBy(flags, 7), std::nullopt);
}

TEST(FlagIndexHeldByTest, ReturnsTheIndexOfTheFlagCarriedByTheGivenAgent) {
    std::vector<FlagState> flags(3);
    flags[2].phase = FlagPhase::k_carried;
    flags[2].holder = 7;
    ASSERT_EQ(flagIndexHeldBy(flags, 7), 2u);
}

TEST(FlagIndexHeldByTest, ADroppedFlagWithAStaleHolderFieldIsNotCounted) {
    std::vector<FlagState> flags(1);
    flags[0].phase = FlagPhase::k_dropped;
    flags[0].holder = 7;  // stale: meaningful only while k_carried
    EXPECT_EQ(flagIndexHeldBy(flags, 7), std::nullopt);
}

}  // namespace
}  // namespace unbound
