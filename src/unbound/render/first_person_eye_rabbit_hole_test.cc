// Smoke on the baked maps/rabbit_hole.fpsmap: at poses where a body standing at rest has its
// first-person eye inside the map volume, the first-person camera stands outside it.
#include <gtest/gtest.h>

#include <array>
#include <numbers>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render {
namespace {

struct EyePose {
    suit::SuitType suit;
    render3d::Vec3 feet;
    double yaw_deg;
    double pitch_deg;
};

// Feet at rest, measured by a sweep of every suit over the map's standable floors.
constexpr std::array<EyePose, 3> k_poses = {{
    {suit::SuitType::k_light, {-22489.0, 7452.0, -499.0}, 45.0, -45.0},
    {suit::SuitType::k_medium, {-22544.0, 7024.0, -648.0}, 45.0, -45.0},
    {suit::SuitType::k_medium, {7926.0, 8186.0, -2303.0}, 45.0, 0.0},
}};

bool solidAt(GameMap const& map, render3d::Vec3 const& p) {
    using namespace mp_units::si::unit_symbols;
    return pointInSolidColumn(map, p.x * mm, p.y * mm, p.z * mm);
}

TEST(FirstPersonEyeRabbitHoleTest, TheCameraLeavesTheVolumeWhereTheEyeIsInIt) {
    GameMap const map = loadMap("maps/rabbit_hole.fpsmap");
    double const deg = std::numbers::pi / 180.0;
    for (EyePose const& pose : k_poses) {
        double const yaw = pose.yaw_deg * deg;
        double const pitch = pose.pitch_deg * deg;
        render3d::Vec3 const o = firstPersonEyeOffsetMm(pose.suit, yaw, pitch);
        render3d::Vec3 const eye{pose.feet.x + o.x, pose.feet.y + o.y, pose.feet.z + o.z};
        ASSERT_TRUE(solidAt(map, eye))
            << "premise: the eye is in the volume at feet (" << pose.feet.x << ", " << pose.feet.y
            << ", " << pose.feet.z << "); a changed map invalidates this pose";
        render3d::Vec3 const cam =
            firstPersonCameraPositionMm(map, pose.feet, pose.suit, yaw, pitch);
        EXPECT_FALSE(solidAt(map, cam)) << "feet (" << pose.feet.x << ", " << pose.feet.y << ")";
    }
}

}  // namespace
}  // namespace unbound::render
