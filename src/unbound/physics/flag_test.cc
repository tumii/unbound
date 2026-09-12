#include "src/unbound/physics/flag.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/world/map_data.hpp"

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
