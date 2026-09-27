#include "src/unbound/pose/thruster_firing.hpp"

#include <gtest/gtest.h>

#include "src/unbound/core/vec3.hpp"

namespace unbound {
namespace {

TEST(ThrusterFiresTest, NoneAlwaysFiresRegardlessOfThrustDirection) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_none, Vec3<double>{-1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_none, Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_none, Vec3<double>{0.0, 0.0, 1.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_none, Vec3<double>{0.0, 0.0, -1.0}, right));
}

// dot(-right, t) > 0 turns k_left off: thrusting toward -right (the left-mounted thruster's own
// travel side) turns it off; thrusting toward +right or straight up leaves it on.
TEST(ThrusterFiresTest, LeftIsOffWhenThrustingTowardMinusRightOnlyOtherwise) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterFires(ThrusterSide::k_left, Vec3<double>{-1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_left, Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_left, Vec3<double>{0.0, 0.0, 1.0}, right));
}

// The mirror image of k_left: off exactly when dot(right, t) > 0.
TEST(ThrusterFiresTest, RightIsOffWhenThrustingTowardPlusRightOnlyOtherwise) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterFires(ThrusterSide::k_right, Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_right, Vec3<double>{-1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_right, Vec3<double>{0.0, 0.0, 1.0}, right));
}

// k_down is off exactly when t.z < 0 -- t.z == 0 (purely horizontal thrust) still fires.
TEST(ThrusterFiresTest, DownIsOffOnlyWhenThrustingStrictlyDownward) {
    Vec3<double> const right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterFires(ThrusterSide::k_down, Vec3<double>{0.0, 0.0, -1.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_down, Vec3<double>{1.0, 0.0, 0.0}, right));
    EXPECT_TRUE(thrusterFires(ThrusterSide::k_down, Vec3<double>{0.0, 0.0, 1.0}, right));
}

}  // namespace
}  // namespace unbound
