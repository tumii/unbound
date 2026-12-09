/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: the 45-60 degree walkable band end to end, from the classic converter to stance. On the
// committed t2_dangerous_crossing map, an upright medium-suit capsule standing on the sloped face
// of the largest untilted wedge steeper than 45 and shallower than 60 degrees is walking support.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>

#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

double slopeDeg(StructurePrimitive const& s) {
    return std::atan(s.half_z_mm / s.half_x_mm) * 180.0 / std::numbers::pi;
}

/// \brief The untilted wedge with the largest footprint whose slope lies strictly in (45, 60)
///   degrees, the lowest index on a tie.
std::optional<std::size_t> largestSteepWalkableWedge(GameMap const& map) {
    std::optional<std::size_t> best;
    double best_area = 0.0;
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        StructurePrimitive const& s = map.structures[i];
        if (s.kind != StructureKind::k_wedge || s.pitch_rad != 0.0 || s.roll_rad != 0.0) continue;
        if (s.half_x_mm <= 0.0 || s.half_y_mm <= 0.0) continue;
        double const slope = slopeDeg(s);
        if (!(slope > 45.0 && slope < 60.0)) continue;
        double const area = s.half_x_mm * s.half_y_mm;
        if (!best || area > best_area) {
            best = i;
            best_area = area;
        }
    }
    return best;
}

TEST(SteepWedgeSupportSmoke, MediumSuitStandsOnTheLargestFortyFiveToSixtyDegreeWedge) {
    GameMap const map = loadMap("maps/t2_dangerous_crossing.map.ubd");
    std::optional<std::size_t> const index = largestSteepWalkableWedge(map);
    ASSERT_TRUE(index.has_value());
    StructurePrimitive const& w = map.structures[*index];
    // The sloped face runs through the centre at the footprint centre.
    Vec3<Length> const feet{w.center_x_mm * mm, w.center_y_mm * mm, w.center_z_mm * mm};
    FaceSupport const support =
        classifyFaceSupport(map, feet, suitCapsule(suit::SuitType::k_medium));
    EXPECT_TRUE(support.supported);
    EXPECT_GE(support.normal.z, k_walk_support_cos);
}

}  // namespace
}  // namespace unbound
