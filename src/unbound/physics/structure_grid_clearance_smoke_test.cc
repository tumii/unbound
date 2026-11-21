#include <gtest/gtest.h>

#include <cstddef>
#include <optional>

#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/jet_ground_effect.hpp"
#include "unbound/structure/structure_primitive.hpp"

// End to end through the app's entry points: loadMap builds the structure grid, and clearanceAlong
// with the jet ground-effect tuning and a 300 m cast finds the map's tallest box with the grid and
// without it.
namespace unbound {
namespace {

bool plainBox(StructurePrimitive const& s) {
    return s.kind == StructureKind::k_box && s.pitch_rad == 0.0 && s.roll_rad == 0.0 &&
           s.top_inset_neg_x_mm == 0.0 && s.top_inset_pos_x_mm == 0.0 &&
           s.top_inset_neg_y_mm == 0.0 && s.top_inset_pos_y_mm == 0.0 && s.half_x_mm > 0.0 &&
           s.half_y_mm > 0.0 && s.half_z_mm > 0.0;
}

double topOf(StructurePrimitive const& s) { return s.center_z_mm + s.half_z_mm; }

TEST(StructureGridClearanceSmokeTest, JetAndLongCastsHitTheTallestBoxWithAndWithoutTheGrid) {
    GameMap const map = loadMap("maps/katabatic_t2.fpsmap");
    ASSERT_FALSE(map.structures.empty());
    ASSERT_TRUE(structureGridCovers(map.structure_grid, map.structures.size()));
    GameMap cleared = map;
    cleared.structure_grid = StructureGrid{};

    // The highest top among the map's plain (untilted, untapered) boxes: its top face is flat at
    // center_z + half_z over its whole footprint.
    std::optional<std::size_t> tallest;
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        StructurePrimitive const& s = map.structures[i];
        if (plainBox(s) && (!tallest || topOf(s) > topOf(map.structures[*tallest]))) {
            tallest = i;
        }
    }
    ASSERT_TRUE(tallest.has_value());
    StructurePrimitive const& box = map.structures[*tallest];

    Vec3<double> const above{box.center_x_mm, box.center_y_mm, topOf(box) + 2000.0};
    Vec3<double> const down{0.0, 0.0, -1.0};
    ClearanceHit const jet = clearanceAlong(map, above, down, k_jet_ground_effect_range_mm,
                                            k_jet_clearance_step_mm, k_jet_clearance_probe_mm);
    ASSERT_TRUE(jet.hit);
    EXPECT_GE(jet.distance_mm, 2000.0 - k_jet_clearance_step_mm);
    EXPECT_LE(jet.distance_mm, 2000.0 + k_jet_clearance_step_mm);
    ClearanceHit const jet_cleared =
        clearanceAlong(cleared, above, down, k_jet_ground_effect_range_mm, k_jet_clearance_step_mm,
                       k_jet_clearance_probe_mm);
    EXPECT_EQ(jet.hit, jet_cleared.hit);
    EXPECT_EQ(jet.distance_mm, jet_cleared.distance_mm);

    Vec3<double> const west{box.center_x_mm - 290'000.0, box.center_y_mm, box.center_z_mm};
    Vec3<double> const east{1.0, 0.0, 0.0};
    ClearanceHit const ray = clearanceAlong(map, west, east, 300'000.0, 250.0, 250.0);
    ASSERT_TRUE(ray.hit);
    EXPECT_LE(ray.distance_mm, 290'000.0);
    ClearanceHit const ray_cleared = clearanceAlong(cleared, west, east, 300'000.0, 250.0, 250.0);
    EXPECT_EQ(ray.hit, ray_cleared.hit);
    EXPECT_EQ(ray.distance_mm, ray_cleared.distance_mm);
}

}  // namespace
}  // namespace unbound
