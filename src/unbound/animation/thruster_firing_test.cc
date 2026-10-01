#include "src/unbound/animation/thruster_firing.hpp"

#include <gtest/gtest.h>

#include "src/unbound/core/vec3.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound {
namespace {

TEST(ThrusterAimTest, AMainFiresStraightDownForUpwardThrust) {
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        ThrusterAim const aim =
            thrusterAim(ThrusterRole::k_main, side, Vec3<double>{0.0, 0.0, -1.0});
        EXPECT_TRUE(aim.fires);
        EXPECT_DOUBLE_EQ(aim.exhaust.z, -1.0);
    }
}

// A shoulder pod exhausts only to its own side: wanting the exhaust toward -right turns the right
// pod off and leaves the left one firing straight out.
TEST(ThrusterAimTest, AShoulderPodIsOffWhenTheExhaustIsWantedTowardTheOtherSide) {
    Vec3<double> const toward_left{-1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterAim(ThrusterRole::k_shoulder, ThrusterSide::k_right, toward_left).fires);
    ThrusterAim const left =
        thrusterAim(ThrusterRole::k_shoulder, ThrusterSide::k_left, toward_left);
    EXPECT_TRUE(left.fires);
    EXPECT_DOUBLE_EQ(left.exhaust.x, -1.0);
}

// The mirror image: wanting the exhaust toward +right turns the left pod off.
TEST(ThrusterAimTest, TheMirrorShoulderPodIsOffForTheMirroredWish) {
    Vec3<double> const toward_right{1.0, 0.0, 0.0};
    EXPECT_FALSE(thrusterAim(ThrusterRole::k_shoulder, ThrusterSide::k_left, toward_right).fires);
    EXPECT_TRUE(thrusterAim(ThrusterRole::k_shoulder, ThrusterSide::k_right, toward_right).fires);
}

// A boot pod never exhausts upward: thrusting straight down leaves it off.
TEST(ThrusterAimTest, BootPodsAreOffWhenThrustingStraightDown) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        EXPECT_FALSE(thrusterAim(ThrusterRole::k_boot_shin, side, up).fires);
        EXPECT_FALSE(thrusterAim(ThrusterRole::k_boot_ankle, side, up).fires);
    }
}

// The half-space boundary `o = 0` counts as inside: straight back fires for a shoulder pod on
// either side and comes back unchanged.
TEST(ThrusterAimTest, TheOutwardBoundaryCountsAsInside) {
    Vec3<double> const back{0.0, -1.0, 0.0};
    for (ThrusterSide const side : {ThrusterSide::k_left, ThrusterSide::k_right}) {
        ThrusterAim const aim = thrusterAim(ThrusterRole::k_shoulder, side, back);
        EXPECT_TRUE(aim.fires);
        EXPECT_DOUBLE_EQ(aim.exhaust.y, -1.0);
    }
}

}  // namespace
}  // namespace unbound
