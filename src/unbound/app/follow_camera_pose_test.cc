#include "src/unbound/app/follow_camera_pose.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "src/unbound/core/units.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/testing/map_fixtures.hpp"

namespace unbound::app {
namespace {

PlayerState agentMoving(std::int64_t from_x, std::int64_t to_x, std::int64_t y) {
    PlayerState agent;
    agent.spawn.agent_id = 1;
    agent.live.body.prev_position = Vec3Point<ExactLength>{
        exactLengthFromMm(from_x), exactLengthFromMm(y), exactLengthFromMm(0)};
    agent.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(to_x), exactLengthFromMm(y), exactLengthFromMm(0)};
    return agent;
}

TEST(FollowCameraPoseTest, FirstPersonSitsAtTheBlendedFeetPlusTheEyeOffsetOfTheLook) {
    GameMap const map = flatFloor();
    PlayerState const agent = agentMoving(-2000, 2000, 1000);
    ui::FollowLook const look{0.7, -0.2};
    CameraPose const pose =
        followCameraPose(agent, ui::FollowView::k_first, look, ThirdPersonRig{}, 1.0, map, 0.25);
    render3d::Vec3 const eye =
        render::firstPersonEyeOffsetMm(agent.spawn.suit_type, look.yaw_rad, look.pitch_rad);
    EXPECT_NEAR(pose.position_mm.x, -1000.0 + eye.x, 1e-9);
    EXPECT_NEAR(pose.position_mm.y, 1000.0 + eye.y, 1e-9);
    EXPECT_NEAR(pose.position_mm.z, eye.z, 1e-9);
    EXPECT_DOUBLE_EQ(pose.yaw_rad, look.yaw_rad);
    EXPECT_DOUBLE_EQ(pose.pitch_rad, look.pitch_rad);
}

TEST(FollowCameraPoseTest, FracSelectsBetweenPreviousAndCurrentFeet) {
    GameMap const map = flatFloor();
    PlayerState const agent = agentMoving(-2000, 2000, 0);
    ui::FollowLook const look;
    auto const x_at = [&](double frac) {
        return followCameraPose(agent, ui::FollowView::k_first, look, ThirdPersonRig{}, 1.0, map,
                                frac)
            .position_mm.x;
    };
    double const eye_x =
        render::firstPersonEyeOffsetMm(agent.spawn.suit_type, look.yaw_rad, look.pitch_rad).x;
    EXPECT_NEAR(x_at(0.0), -2000.0 + eye_x, 1e-9);
    EXPECT_NEAR(x_at(1.0), 2000.0 + eye_x, 1e-9);
}

// On flatFloor nothing solid lies within a short horizontal arm above the agent's head, so the
// eye is the undisturbed desired point.
TEST(FollowCameraPoseTest, ThirdPersonSitsBehindTheHeadingAtTheScaledDistance) {
    GameMap const map = flatFloor();
    PlayerState const agent = agentMoving(0, 0, 0);
    ui::FollowLook const look{0.5, 0.1};
    ThirdPersonRig rig;
    rig.distance_mm = 2000.0;
    rig.side_mm = 0.0;
    for (ui::FollowView const view : {ui::FollowView::k_third, ui::FollowView::k_freelook}) {
        for (double const scale : {1.0, 1.5}) {
            CameraPose const pose = followCameraPose(agent, view, look, rig, scale, map, 1.0);
            double const along = pose.position_mm.x * std::cos(look.yaw_rad) +
                                 pose.position_mm.y * std::sin(look.yaw_rad);
            EXPECT_NEAR(std::hypot(pose.position_mm.x, pose.position_mm.y), rig.distance_mm * scale,
                        1e-6);
            EXPECT_LT(along, 0.0);  // behind
            EXPECT_GT(pose.position_mm.z,
                      render::firstPersonEyeOffsetMm(agent.spawn.suit_type, 0.0, 0.0)
                          .z);  // above the head
            EXPECT_DOUBLE_EQ(pose.yaw_rad, look.yaw_rad);
            EXPECT_DOUBLE_EQ(pose.pitch_rad, look.pitch_rad);
        }
    }
}

TEST(FollowCameraPoseTest, PositiveSideOffsetPutsTheCameraToTheRight) {
    GameMap const map = flatFloor();
    PlayerState const agent = agentMoving(0, 0, 0);
    ui::FollowLook const look{0.0, 0.0};
    ThirdPersonRig rig;
    rig.distance_mm = 2000.0;
    rig.side_mm = 500.0;
    CameraPose const pose =
        followCameraPose(agent, ui::FollowView::k_third, look, rig, 1.0, map, 1.0);
    // Right of heading yaw 0 is (sin 0, -cos 0) = -y.
    EXPECT_LT(pose.position_mm.y, 0.0);
}

TEST(MaxTerrainHeightMmTest, IsTheHighestLayer) {
    EXPECT_NEAR(maxTerrainHeightMm(twoStackedGaps()), 7000.0, 1e-3);
    EXPECT_NEAR(maxTerrainHeightMm(thickSlabWithShaft()), 40'000.0, 1e-3);
}

TEST(MaxTerrainHeightMmTest, IgnoresNanHoles) {
    GameMap map = flatFloor();
    map.layers[0].heights_m[3] = std::numeric_limits<float>::quiet_NaN();
    map.layers[0].heights_m[5] = 2.5f;
    EXPECT_NEAR(maxTerrainHeightMm(map), 2500.0, 1e-3);
}

TEST(MaxTerrainHeightMmTest, NeverBelowZeroAndZeroWithoutHeights) {
    EXPECT_DOUBLE_EQ(maxTerrainHeightMm(GameMap{}), 0.0);
    GameMap sunken = flatFloor();
    for (float& h : sunken.layers[0].heights_m) h = -3.0f;
    EXPECT_DOUBLE_EQ(maxTerrainHeightMm(sunken), 0.0);
}

}  // namespace
}  // namespace unbound::app
