#include "src/unbound/animation/thruster_firing.hpp"

#include <gtest/gtest.h>

#include "src/unbound/core/vec3.hpp"

namespace unbound {
namespace {

TEST(ThrusterFiresTest, NoneAlwaysFiresRegardlessOfThrustDirection) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_main, ThrusterSide::k_left,
                              Vec3<double>{-1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_main, ThrusterSide::k_left,
                              Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_main, ThrusterSide::k_left,
                              Vec3<double>{0.0, 0.0, 1.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_main, ThrusterSide::k_left,
                              Vec3<double>{0.0, 0.0, -1.0}, right));
}

// dot(-right, t) > 0 turns k_left off: thrusting toward -right (the left-mounted thruster's own
// travel side) turns it off; thrusting toward +right or straight up leaves it on.
TEST(ThrusterFiresTest, LeftIsOffWhenThrustingTowardMinusRightOnlyOtherwise) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_left,
                               Vec3<double>{-1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_left,
                              Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_left,
                              Vec3<double>{0.0, 0.0, 1.0}, right));
}

// The mirror image of k_left: off exactly when dot(right, t) > 0.
TEST(ThrusterFiresTest, RightIsOffWhenThrustingTowardPlusRightOnlyOtherwise) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_right,
                               Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_right,
                              Vec3<double>{-1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_right,
                              Vec3<double>{0.0, 0.0, 1.0}, right));
}

// k_down is off exactly when t.z < 0 -- t.z == 0 (purely horizontal thrust) still fires.
TEST(ThrusterFiresTest, DownIsOffOnlyWhenThrustingStrictlyDownward) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterFires(ThrusterRole::k_boot_shin, ThrusterSide::k_left,
                               Vec3<double>{0.0, 0.0, -1.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_boot_shin, ThrusterSide::k_left,
                              Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_boot_shin, ThrusterSide::k_left,
                              Vec3<double>{0.0, 0.0, 1.0}, right));
}

// Either side of each boundary with a non-axis `right`: a hair toward the mounted side turns the
// thruster off, a hair away and exactly on the boundary (the strict inequality) keep it firing.
TEST(ThrusterFiresTest, EachSideSwitchesExactlyAtItsStrictBoundary) {
    Vec3<double> const right{0.6, -0.8, 0.0};
    Vec3<double> const along{0.8, 0.6, 0.0};  // dot(right, along) == 0 exactly
    double const eps = 1e-6;
    Vec3<double> const toward_right = normalized(along + right * eps);
    Vec3<double> const toward_left = normalized(along - right * eps);

    EXPECT_TRUE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_left, along, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_left, toward_right, right));
    EXPECT_FALSE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_left, toward_left, right));

    EXPECT_TRUE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_right, along, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_right, toward_left, right));
    EXPECT_FALSE(
        thrusterFires(ThrusterRole::k_shoulder, ThrusterSide::k_right, toward_right, right));

    EXPECT_TRUE(thrusterFires(ThrusterRole::k_boot_shin, ThrusterSide::k_left, along, right));
    EXPECT_TRUE(thrusterFires(ThrusterRole::k_boot_shin, ThrusterSide::k_left,
                              normalized(Vec3<double>{1.0, 0.0, eps}), right));
    EXPECT_FALSE(thrusterFires(ThrusterRole::k_boot_shin, ThrusterSide::k_left,
                               normalized(Vec3<double>{1.0, 0.0, -eps}), right));

    for (Vec3<double> const& t : {along, toward_left, toward_right, Vec3<double>{0.0, 0.0, -1.0}}) {
        EXPECT_TRUE(thrusterFires(ThrusterRole::k_main, ThrusterSide::k_left, t, right));
    }
}

}  // namespace
}  // namespace unbound
