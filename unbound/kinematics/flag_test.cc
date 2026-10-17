#include "unbound/kinematics/flag.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr NanosecondI64 k_dt = std::int64_t{16'000'000} * ns;

FlagState flagOf(std::uint8_t team, FlagPhase phase) {
    FlagState f;
    f.spawn.team_id = team;
    f.live.phase = phase;
    return f;
}

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

std::int64_t mmOf(MilliMeterF64 v) { return static_cast<std::int64_t>(v.numerical_value_in(mm)); }

Vec3<Speed> speedMmS(double x, double y, double z) {
    return Vec3<Speed>{x * mm / s, y * mm / s, z * mm / s};
}

TEST(FlagHandleableTest, OtherTeamMayHandleHomeAndDroppedOnly) {
    EXPECT_TRUE(flagHandleable(flagOf(1, FlagPhase::k_home), 2));
    EXPECT_TRUE(flagHandleable(flagOf(1, FlagPhase::k_dropped), 2));
    EXPECT_FALSE(flagHandleable(flagOf(1, FlagPhase::k_carried), 2));
    EXPECT_FALSE(flagHandleable(flagOf(1, FlagPhase::k_flying), 2));
}

TEST(FlagHandleableTest, TeamZeroIsAnotherTeamToEveryFlag) {
    EXPECT_TRUE(flagHandleable(flagOf(1, FlagPhase::k_home), 0));
    EXPECT_TRUE(flagHandleable(flagOf(2, FlagPhase::k_dropped), 0));
}

TEST(FlagHandleableTest, OwnTeamMayHandleOnlyItsDroppedFlag) {
    EXPECT_FALSE(flagHandleable(flagOf(1, FlagPhase::k_home), 1));
    EXPECT_TRUE(flagHandleable(flagOf(1, FlagPhase::k_dropped), 1));
    EXPECT_FALSE(flagHandleable(flagOf(1, FlagPhase::k_carried), 1));
    EXPECT_FALSE(flagHandleable(flagOf(1, FlagPhase::k_flying), 1));
}

TEST(FlagCarryVelocityCorrectionTest, ZeroInputsGiveZero) {
    Vec3<Speed> const zero = speedMmS(0, 0, 0);
    Vec3<Speed> const out = flagCarryVelocityCorrection(80.0 * kg, zero, zero, k_dt);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.x);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.y);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.z);
}

TEST(FlagCarryVelocityCorrectionTest, OpposesNonGravityChangeAndIsBoundedByIt) {
    Vec3<Speed> const dv = speedMmS(500, 0, 0);
    Vec3<Speed> const out = flagCarryVelocityCorrection(80.0 * kg, speedMmS(0, 0, 0), dv, k_dt);
    EXPECT_LT(out.x, 0.0 * mm / s);
    EXPECT_LE(-out.x, dv.x);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.y);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.z);
}

TEST(FlagCarryVelocityCorrectionTest, DragOpposesVelocity) {
    Vec3<Speed> const v = speedMmS(0, -20'000, 0);
    Vec3<Speed> const out = flagCarryVelocityCorrection(80.0 * kg, v, speedMmS(0, 0, 0), k_dt);
    EXPECT_GT(out.y, 0.0 * mm / s);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.x);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, out.z);
}

TEST(FlagCarryVelocityCorrectionTest, HeavierSuitFeelsSmallerCorrection) {
    Vec3<Speed> const dv = speedMmS(0, 0, 800);
    Vec3<Speed> const light = flagCarryVelocityCorrection(60.0 * kg, speedMmS(0, 0, 0), dv, k_dt);
    Vec3<Speed> const heavy = flagCarryVelocityCorrection(200.0 * kg, speedMmS(0, 0, 0), dv, k_dt);
    EXPECT_LT(-heavy.z, -light.z);
    EXPECT_GT(-heavy.z, 0.0 * mm / s);
}

TEST(FlagTouchesTest, SamePositionTouches) {
    FlagState f;
    f.live.position = pointMm(1000, 2000, 300);
    EXPECT_TRUE(flagTouches(f, pointMm(1000, 2000, 300)));
}

TEST(FlagTouchesTest, HorizontalBoundIsInclusive) {
    FlagState f;
    f.live.position = pointMm(0, 0, 0);
    std::int64_t const r = mmOf(k_flag_grab_radius_mm);
    EXPECT_TRUE(flagTouches(f, pointMm(r, 0, 0)));
    EXPECT_TRUE(flagTouches(f, pointMm(0, -r, 0)));
    EXPECT_FALSE(flagTouches(f, pointMm(r + 1, 0, 0)));
    EXPECT_FALSE(flagTouches(f, pointMm(0, -r - 1, 0)));
}

TEST(FlagTouchesTest, VerticalBoundIsInclusive) {
    FlagState f;
    f.live.position = pointMm(0, 0, 0);
    std::int64_t const h = mmOf(k_flag_grab_half_height_mm);
    EXPECT_TRUE(flagTouches(f, pointMm(0, 0, h)));
    EXPECT_TRUE(flagTouches(f, pointMm(0, 0, -h)));
    EXPECT_FALSE(flagTouches(f, pointMm(0, 0, h + 1)));
    EXPECT_FALSE(flagTouches(f, pointMm(0, 0, -h - 1)));
}

TEST(FlagTouchesTest, IgnoresPhase) {
    for (FlagPhase phase :
         {FlagPhase::k_home, FlagPhase::k_dropped, FlagPhase::k_carried, FlagPhase::k_flying}) {
        FlagState const f = flagOf(1, phase);
        EXPECT_TRUE(flagTouches(f, f.live.position));
    }
}

TEST(FlagIndexHeldByTest, FindsTheCarriedFlagOfTheHolder) {
    std::vector<FlagState> flags{flagOf(1, FlagPhase::k_home), flagOf(2, FlagPhase::k_carried)};
    flags[1].live.holder = 7;
    ASSERT_TRUE(flagIndexHeldBy(flags, 7).has_value());
    EXPECT_EQ(*flagIndexHeldBy(flags, 7), 1U);
    EXPECT_FALSE(flagIndexHeldBy(flags, 8).has_value());
}

TEST(FlagIndexHeldByTest, HolderOutsideCarriedPhaseDoesNotCount) {
    std::vector<FlagState> flags{flagOf(1, FlagPhase::k_dropped)};
    flags[0].live.holder = 7;
    EXPECT_FALSE(flagIndexHeldBy(flags, 7).has_value());
    EXPECT_FALSE(flagIndexHeldBy({}, 7).has_value());
}

}  // namespace
}  // namespace unbound
