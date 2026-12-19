/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke on the baked testbed, cave and tutorial maps: at poses pressed against rock walls, under
// cave ceilings and beside structures, the third-person and chase cameras stand clear of solid (or
// at the boom's base, inside the body).

#include <gtest/gtest.h>

#include <numbers>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/camera_arm.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render {
namespace {

struct PortRig {
    double distance_mm;
    double height_above_head_mm;
    double side_mm;
};

PortRig defaultPort(int port) {
    GameConfig const c{};
    if (port == 1)
        return {c.third_1_distance_m * 1000.0, c.third_1_height_m * 1000.0,
                c.third_1_side_m * 1000.0};
    if (port == 2)
        return {c.third_2_distance_m * 1000.0, c.third_2_height_m * 1000.0,
                c.third_2_side_m * 1000.0};
    return {c.third_3_distance_m * 1000.0, c.third_3_height_m * 1000.0, c.third_3_side_m * 1000.0};
}

struct Pose {
    render3d::Vec3 feet;
    std::vector<double> yaw_deg;
    std::vector<int> ports;
};

GameMap const& cachedMap(std::string const& name) {
    static GameMap const k_testbed = loadMap("maps/ubdev_testbed.map.ubd");
    static GameMap const k_cave = loadMap("maps/ubdev_cave_fixture.map.ubd");
    static GameMap const k_tutorial = loadMap("maps/ubd_tutorial.map.ubd");
    if (name == "testbed") return k_testbed;
    if (name == "cave") return k_cave;
    return k_tutorial;
}

bool clearOrBase(GameMap const& map, render3d::Vec3 const& p, render3d::Vec3 const& feet) {
    if (render3d::cameraPointClear(map, p, k_camera_arm_clearance_mm)) return true;
    return p.x == feet.x && p.y == feet.y && p.z == feet.z + k_camera_boom_base_height_mm;
}

void expectClearAtPoses(std::string const& map_name, std::vector<Pose> const& poses) {
    GameMap const& map = cachedMap(map_name);
    double const h =
        static_cast<double>(suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm));
    for (Pose const& pose : poses) {
        for (int const port : pose.ports) {
            PortRig const rig = defaultPort(port);
            for (double const deg : pose.yaw_deg) {
                double const yaw = deg * std::numbers::pi / 180.0;
                render3d::Camera3D camera;
                updateThirdPersonCamera(&camera, pose.feet, yaw, 0.0, rig.distance_mm,
                                        h + rig.height_above_head_mm, rig.side_mm, map);
                EXPECT_TRUE(clearOrBase(map, camera.position, pose.feet))
                    << map_name << " third person at (" << pose.feet.x << ", " << pose.feet.y
                    << ", " << pose.feet.z << ") port " << port << " yaw " << deg;
            }
        }
        render3d::Camera3D chase;
        updateChaseCamera(&chase, pose.feet, Slice{}, k_chase_distance_default_mm, map);
        EXPECT_TRUE(clearOrBase(map, chase.position, pose.feet))
            << map_name << " chase at (" << pose.feet.x << ", " << pose.feet.y << ", "
            << pose.feet.z << ")";
    }
}

TEST(CameraBoomMapsTest, TestbedWallPosesStayClear) {
    expectClearAtPoses("testbed", {{{7'777.0, -36'000.0, 341.0}, {0.0}, {1}},
                                   {{0.0, -36'000.0, 549.0}, {45.0, 90.0, 135.0}, {1}}});
}

TEST(CameraBoomMapsTest, CaveBorderPoseStaysClearAllRound) {
    expectClearAtPoses("cave", {{{-123'360.0, -120'000.0, 952.0},
                                 {0.0, 45.0, 90.0, 135.0, 180.0, 225.0, 270.0, 315.0},
                                 {1}}});
}

TEST(CameraBoomMapsTest, TutorialStructurePoseStaysClear) {
    expectClearAtPoses("tutorial",
                       {{{-3'299.0, -215'910.0, 1'241.0}, {45.0, 90.0, 270.0, 315.0}, {2, 3}}});
}

}  // namespace
}  // namespace unbound::render
