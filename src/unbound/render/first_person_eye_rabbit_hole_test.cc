// Smoke on the baked maps/rabbit_hole.fpsmap: at poses where a body standing at rest has its
// first-person eye inside the map volume, the first-person camera stands outside it.
#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <vector>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render {
namespace {

bool solidAt(GameMap const& map, render3d::Vec3 const& p) {
    using namespace mp_units::si::unit_symbols;
    return pointInSolidColumn(map, p.x * mm, p.y * mm, p.z * mm);
}

// The top of the column's lowest solid interval: the floor a body stands on in the cavern.
bool floorAt(GameMap const& map, double x_mm, double y_mm, double& z_mm) {
    using namespace mp_units::si::unit_symbols;
    std::vector<SolidInterval> const iv = solidIntervals(map, x_mm * mm, y_mm * mm);
    if (iv.size() < 2u || !iv[0].upper.has_value()) return false;  // no roof: not under the hill
    z_mm = iv[0].upper->height_mm.numerical_value_in(mm);
    return true;
}

// Every suit, standing on the floor at the cavern's rim and under the slab (radius 9 to 12 m),
// looking 45 degrees down in eight headings: wherever its first-person eye lies inside the map
// volume and the body's axis at eye height is clear, the first-person camera lies outside it. The
// poses are found by the sweep, so a retuned cavern does not invalidate them; at least one such
// pose exists.
TEST(FirstPersonEyeRabbitHoleTest, TheCameraLeavesTheVolumeWhereTheEyeIsInIt) {
    GameMap const map = loadMap("maps/rabbit_hole.fpsmap");
    double const deg = std::numbers::pi / 180.0;
    int poses = 0;
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (double y = -12000.0; y <= 12000.0; y += 250.0) {
            for (double x = -12000.0; x <= 12000.0; x += 250.0) {
                double const r = std::hypot(x, y);
                if (r < 9000.0 || r > 12000.0) continue;
                double z = 0.0;
                if (!floorAt(map, x, y, z)) continue;
                render3d::Vec3 const feet{x, y, z};
                if (!solidAt(map, {x, y, z - 10.0}) || solidAt(map, {x, y, z + 10.0})) continue;
                for (double yaw_deg = 0.0; yaw_deg < 360.0; yaw_deg += 45.0) {
                    double const yaw = yaw_deg * deg, pitch = -45.0 * deg;
                    render3d::Vec3 const o = firstPersonEyeOffsetMm(s, yaw, pitch);
                    if (!solidAt(map, {x + o.x, y + o.y, z + o.z})) continue;
                    // A pivot (the body's axis at eye height) inside the volume is returned as
                    // is; the promise covers a clear pivot only.
                    if (solidAt(map, {x, y, z + o.z})) continue;
                    ++poses;
                    render3d::Vec3 const cam =
                        firstPersonCameraPositionMm(map, feet, s, yaw, pitch);
                    EXPECT_FALSE(solidAt(map, cam))
                        << "suit " << static_cast<int>(s) << " feet (" << x << ", " << y << ", "
                        << z << ") yaw " << yaw_deg;
                }
            }
        }
    }
    EXPECT_GT(poses, 0) << "premise: some pose at the cavern rim has its eye in the volume";
}

}  // namespace
}  // namespace unbound::render
