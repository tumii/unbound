/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/steer.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>

#include "unbound/common/types.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/held_controls.hpp"
#include "unbound/state/rules.hpp"

// steer.hpp's axes, view heading, walk direction and hover gate, from the header.
namespace unbound {
namespace {

constexpr double k_eps = 1e-12;

MovementConstraint freeHeading() { return MovementConstraint{std::nullopt}; }

MovementConstraint clampedAlong(Vec3d const& direction) {
    Slice slice;
    slice.direction = direction;
    return MovementConstraint{slice};
}

void expectNear(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_NEAR(expected.x, actual.x, k_eps);
    EXPECT_NEAR(expected.y, actual.y, k_eps);
    EXPECT_NEAR(expected.z, actual.z, k_eps);
}

// --- steerAxes ---

TEST(SteerAxesTest, EachMoveKeyAloneGivesPlusOrMinusOneOnItsAxis) {
    HeldControls h;
    h.move_right = true;
    EXPECT_EQ(steerAxes(h).x, 1.0);
    EXPECT_EQ(steerAxes(h).f, 0.0);
    h = HeldControls{};
    h.move_left = true;
    EXPECT_EQ(steerAxes(h).x, -1.0);
    EXPECT_EQ(steerAxes(h).f, 0.0);
    h = HeldControls{};
    h.move_forward = true;
    EXPECT_EQ(steerAxes(h).f, 1.0);
    EXPECT_EQ(steerAxes(h).x, 0.0);
    h = HeldControls{};
    h.move_back = true;
    EXPECT_EQ(steerAxes(h).f, -1.0);
    EXPECT_EQ(steerAxes(h).x, 0.0);
}

TEST(SteerAxesTest, OppositeKeysHeldTogetherCancel) {
    HeldControls h;
    h.move_left = h.move_right = true;
    EXPECT_EQ(steerAxes(h).x, 0.0);
    h = HeldControls{};
    h.move_forward = h.move_back = true;
    EXPECT_EQ(steerAxes(h).f, 0.0);
}

TEST(SteerAxesTest, NoKeyGivesZeroAxes) {
    SteerAxes const a = steerAxes(HeldControls{});
    EXPECT_EQ(a.x, 0.0);
    EXPECT_EQ(a.f, 0.0);
    EXPECT_EQ(a.z, 0.0);
}

TEST(SteerAxesTest, ZIsThrustZ) {
    for (std::int8_t z : {std::int8_t{-1}, std::int8_t{0}, std::int8_t{1}}) {
        HeldControls h;
        h.thrust_z = z;
        EXPECT_EQ(steerAxes(h).z, static_cast<double>(z)) << int{z};
    }
}

TEST(SteerAxesTest, OtherHeldFieldsDoNotChangeTheAxes) {
    HeldControls base;
    base.move_right = true;
    base.move_back = true;
    base.thrust_z = 1;
    HeldControls busy = base;
    busy.jet_held = busy.ski_held = busy.attach_held = busy.fire_held = busy.melee_held = true;
    SteerAxes const a = steerAxes(base);
    SteerAxes const b = steerAxes(busy);
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.f, b.f);
    EXPECT_EQ(a.z, b.z);
}

// --- steerViewForward ---

TEST(SteerViewForwardTest, YawZeroFacesPlusX) {
    expectNear(Vec3<double>{1.0, 0.0, 0.0}, steerViewForward(0));
}

TEST(SteerViewForwardTest, YawQuarterTurnFacesPlusY) {
    expectNear(Vec3<double>{0.0, 1.0, 0.0}, steerViewForward(16384));
}

TEST(SteerViewForwardTest, AnyYawIsAHorizontalUnitVector) {
    for (std::uint32_t yaw = 0; yaw <= 65535; yaw += 997) {
        Vec3<double> const v = steerViewForward(static_cast<std::uint16_t>(yaw));
        EXPECT_EQ(v.z, 0.0) << yaw;
        EXPECT_NEAR(std::sqrt(dot(v, v)), 1.0, k_eps) << yaw;
    }
}

// --- steerWalkDirection ---

TEST(SteerWalkDirectionTest, FreeForwardOnlyIsTheViewForward) {
    Vec3<double> const fwd = steerViewForward(5000);
    expectNear(fwd, steerWalkDirection(freeHeading(), fwd, 0.0, 1.0));
}

TEST(SteerWalkDirectionTest, FreeRightOnlyIsTheViewTurnedClockwiseFromAbove) {
    Vec3<double> const fwd = steerViewForward(5000);
    Vec3<double> const right = steerWalkDirection(freeHeading(), fwd, 1.0, 0.0);
    EXPECT_NEAR(dot(right, fwd), 0.0, k_eps);
    EXPECT_NEAR(std::sqrt(dot(right, right)), 1.0, k_eps);
    EXPECT_EQ(right.z, 0.0);
    // Clockwise seen from +z: right x forward points up.
    EXPECT_NEAR(cross(right, fwd).z, 1.0, k_eps);
}

TEST(SteerWalkDirectionTest, FreeDiagonalHasLengthSqrtTwo) {
    Vec3<double> const d = steerWalkDirection(freeHeading(), steerViewForward(5000), 1.0, 1.0);
    EXPECT_NEAR(std::sqrt(dot(d, d)), std::sqrt(2.0), k_eps);
}

TEST(SteerWalkDirectionTest, ClampedIsSliceDirectionTimesXWhateverForwardAndView) {
    Vec3d const dir{0.6, 0.8, 0.0};
    MovementConstraint const c = clampedAlong(dir);
    for (double move_x : {-1.0, 0.0, 1.0}) {
        for (double move_f : {-1.0, 0.0, 1.0}) {
            for (std::uint16_t yaw :
                 {std::uint16_t{0}, std::uint16_t{16384}, std::uint16_t{40000}}) {
                Vec3<double> const w = steerWalkDirection(c, steerViewForward(yaw), move_x, move_f);
                expectNear(Vec3<double>{dir.x * move_x, dir.y * move_x, dir.z * move_x}, w);
            }
        }
    }
}

// --- jetHovers ---

TEST(JetHoversTest, ZeroWalkAndZeroZHovers) {
    EXPECT_TRUE(jetHovers(Vec3<double>{0.0, 0.0, 0.0}, 0.0));
}

TEST(JetHoversTest, ZeroWalkWithVerticalThrustDoesNotHover) {
    EXPECT_FALSE(jetHovers(Vec3<double>{0.0, 0.0, 0.0}, 1.0));
    EXPECT_FALSE(jetHovers(Vec3<double>{0.0, 0.0, 0.0}, -1.0));
}

TEST(JetHoversTest, UnitWalkDoesNotHover) {
    EXPECT_FALSE(jetHovers(Vec3<double>{1.0, 0.0, 0.0}, 0.0));
}

TEST(JetHoversTest, SquaredWalkLengthAtTheThresholdHoversAndJustAboveDoesNot) {
    double at = std::sqrt(1e-9);
    while (at * at > 1e-9) at = std::nextafter(at, 0.0);
    Vec3<double> const w_at{at, 0.0, 0.0};
    ASSERT_LE(dot(w_at, w_at), 1e-9);
    EXPECT_TRUE(jetHovers(w_at, 0.0));
    double const above = std::nextafter(at, 1.0) * (1.0 + 1e-9);
    Vec3<double> const w_above{above, 0.0, 0.0};
    ASSERT_GT(dot(w_above, w_above), 1e-9);
    EXPECT_FALSE(jetHovers(w_above, 0.0));
}

}  // namespace
}  // namespace unbound
