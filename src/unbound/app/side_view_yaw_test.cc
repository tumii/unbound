#include "src/unbound/app/side_view_yaw.hpp"

#include <gtest/gtest.h>

#include <cmath>

namespace unbound::app {
namespace {

// An aim point ahead of the eye along the slice direction faces the slice direction.
TEST(SideViewYawTest, AnAimPointAheadAlongTheSliceFacesTheSliceDirection) {
    for (int const previous : {1, -1}) {
        SideViewYaw const got = sideViewYaw(0.6, 0.8, 300.0, -50.0, previous);
        EXPECT_EQ(got.sign, 1);
        EXPECT_DOUBLE_EQ(got.yaw_radians, std::atan2(0.8, 0.6));
    }
}

// An aim point behind the eye along the slice faces the opposite direction.
TEST(SideViewYawTest, AnAimPointBehindAlongTheSliceFacesTheOppositeDirection) {
    for (int const previous : {1, -1}) {
        SideViewYaw const got = sideViewYaw(0.6, 0.8, -300.0, -90.0, previous);
        EXPECT_EQ(got.sign, -1);
        EXPECT_DOUBLE_EQ(got.yaw_radians, std::atan2(-0.8, -0.6));
    }
}

// No offset along the slice (straight above or below the eye, or across it) keeps the previous
// facing.
TEST(SideViewYawTest, AnExactTieKeepsThePreviousSign) {
    for (int const previous : {1, -1}) {
        SideViewYaw const straight = sideViewYaw(1.0, 0.0, 0.0, 0.0, previous);
        EXPECT_EQ(straight.sign, previous);
        // Compared as directions: +-pi are the same yaw.
        EXPECT_NEAR(std::cos(straight.yaw_radians), previous * 1.0, 1e-12);
        EXPECT_NEAR(std::sin(straight.yaw_radians), 0.0, 1e-12);
        SideViewYaw const across = sideViewYaw(0.0, 2.0, 5.0, 0.0, previous);
        EXPECT_EQ(across.sign, previous);
        EXPECT_NEAR(std::cos(across.yaw_radians), 0.0, 1e-12);
        EXPECT_NEAR(std::sin(across.yaw_radians), previous * 1.0, 1e-12);
    }
}

// Off the tie, the aim point never lies behind the returned view yaw.
TEST(SideViewYawTest, TheAimPointNeverLiesBehindTheViewYaw) {
    for (double const dir_angle : {0.0, 0.7, 2.0, -2.9}) {
        double const dx = 3.0 * std::cos(dir_angle);
        double const dy = 3.0 * std::sin(dir_angle);
        for (double const off_angle : {0.1, 1.5, 1.7, 3.0, -1.0, -2.5}) {
            double const ox = 500.0 * std::cos(dir_angle + off_angle);
            double const oy = 500.0 * std::sin(dir_angle + off_angle);
            for (int const previous : {1, -1}) {
                SideViewYaw const got = sideViewYaw(dx, dy, ox, oy, previous);
                double const along =
                    std::cos(got.yaw_radians) * ox + std::sin(got.yaw_radians) * oy;
                EXPECT_GT(along, 0.0) << dir_angle << " " << off_angle << " " << previous;
            }
        }
    }
}

}  // namespace
}  // namespace unbound::app
