// PLAN-classic-maps.md's Test contract for the three converted Tribes 2
// terrain imports: the acceptance geometry every converted map must meet
// (two flag stands, two spawn zones inside the map and over terrain, flags
// on opposite halves of the base axis and equidistant from the map centre,
// a pedestal under each flag), plus the skybox face size. Loads the actual
// baked //maps:*_fpsmap products, not an in-test rebuild -- unlike
// cave_map_test.cc/testbed_map_test.cc there is no independent generator to
// cross-check against; ter_to_source.py's own tests (maps/tools/
// ter_to_source_test.py) cover the converter's numeric core instead.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_primitive.hpp"

namespace unbound {
namespace {

std::string mapPath(std::string const& name) { return "maps/" + name + ".fpsmap"; }

// True when (x_mm, y_mm) is not a k_hole cell of the map's first layer (a
// map with no kind mask, like every converted classic map, has an empty
// `kinds` -- "empty == all k_surface" per MapLayer's own doc -- so this is
// unconditionally true there).
bool overTerrain(GameMap const& map, double x_mm, double y_mm) {
    if (map.layers.empty()) return false;
    MapLayer const& layer = map.layers[0];
    if (layer.kinds.empty()) return true;
    double const half_w_mm = map.width_m * 500.0;
    double const half_h_mm = map.depth_m * 500.0;
    double const cell_mm = map.cell_size_m * 1000.0;
    long col = std::lround((x_mm + half_w_mm) / cell_mm);
    long row = std::lround((y_mm + half_h_mm) / cell_mm);
    col = std::clamp<long>(col, 0, static_cast<long>(layer.grid_width) - 1);
    row = std::clamp<long>(row, 0, static_cast<long>(layer.grid_height) - 1);
    std::size_t const idx =
        static_cast<std::size_t>(row) * layer.grid_width + static_cast<std::size_t>(col);
    return layer.kinds[idx] != CellKind::k_hole;
}

class ClassicMapsTest : public ::testing::TestWithParam<std::string> {};

TEST_P(ClassicMapsTest, HasExactlyTwoFlagStandObjectivesOneEachTeam) {
    GameMap const map = loadMap(mapPath(GetParam()));
    ASSERT_EQ(map.objectives.size(), 2u);
    std::uint8_t teams_seen = 0;
    for (MapObjective const& objective : map.objectives) {
        EXPECT_EQ(objective.kind, ObjectiveKind::k_flag_stand);
        ASSERT_TRUE(objective.team_id == 1 || objective.team_id == 2);
        teams_seen |= static_cast<std::uint8_t>(1u << objective.team_id);
    }
    EXPECT_EQ(teams_seen, 0b0110);
}

TEST_P(ClassicMapsTest, HasTwoSpawnZonesInsideTheMapAndOverTerrain) {
    GameMap const map = loadMap(mapPath(GetParam()));
    ASSERT_EQ(map.spawn_zones.size(), 2u);
    double const half_w_mm = map.width_m * 500.0;
    double const half_h_mm = map.depth_m * 500.0;
    std::uint8_t teams_seen = 0;
    for (SpawnZone const& zone : map.spawn_zones) {
        ASSERT_TRUE(zone.team_id == 1 || zone.team_id == 2);
        teams_seen |= static_cast<std::uint8_t>(1u << zone.team_id);
        ASSERT_EQ(zone.footprint.shape, RegionShape::k_polygon);
        ASSERT_GT(zone.footprint.point_count, 0u);
        for (std::uint32_t i = 0; i < zone.footprint.point_count; ++i) {
            RegionPoint const& p = map.region_points[zone.footprint.first_point + i];
            EXPECT_GE(p.x_mm, -half_w_mm);
            EXPECT_LE(p.x_mm, half_w_mm);
            EXPECT_GE(p.y_mm, -half_h_mm);
            EXPECT_LE(p.y_mm, half_h_mm);
            EXPECT_TRUE(overTerrain(map, p.x_mm, p.y_mm)) << "vertex " << i;
        }
    }
    EXPECT_EQ(teams_seen, 0b0110);
}

TEST_P(ClassicMapsTest, FlagsAreOnOppositeHalvesAndEquidistantFromTheCentre) {
    GameMap const map = loadMap(mapPath(GetParam()));
    ASSERT_EQ(map.objectives.size(), 2u);
    MapObjective const* team1 = nullptr;
    MapObjective const* team2 = nullptr;
    for (MapObjective const& objective : map.objectives) {
        if (objective.team_id == 1) team1 = &objective;
        if (objective.team_id == 2) team2 = &objective;
    }
    ASSERT_NE(team1, nullptr);
    ASSERT_NE(team2, nullptr);

    double const dist1_mm = std::hypot(team1->x_mm, team1->y_mm);
    double const dist2_mm = std::hypot(team2->x_mm, team2->y_mm);
    EXPECT_NEAR(dist1_mm, dist2_mm, 0.10 * std::max(dist1_mm, dist2_mm));

    double const dx_mm = team2->x_mm - team1->x_mm;
    double const dy_mm = team2->y_mm - team1->y_mm;
    if (std::abs(dx_mm) >= std::abs(dy_mm)) {
        EXPECT_LT(team1->x_mm * team2->x_mm, 0.0) << "expected team 1/2 on opposite x halves";
    } else {
        EXPECT_LT(team1->y_mm * team2->y_mm, 0.0) << "expected team 1/2 on opposite y halves";
    }
}

TEST_P(ClassicMapsTest, HasAPedestalBoxUnderEachFlag) {
    GameMap const map = loadMap(mapPath(GetParam()));
    ASSERT_EQ(map.objectives.size(), 2u);
    for (MapObjective const& objective : map.objectives) {
        bool found = false;
        for (StructurePrimitive const& structure : map.structures) {
            if (structure.kind != StructureKind::k_box) continue;
            double const d_mm = std::hypot(structure.center_x_mm - objective.x_mm,
                                           structure.center_y_mm - objective.y_mm);
            if (d_mm < 1.0) {
                found = true;
                break;
            }
        }
        EXPECT_TRUE(found) << "no pedestal box under team " << int{objective.team_id} << "'s flag";
    }
}

TEST_P(ClassicMapsTest, HasA512SkyboxFace) {
    GameMap const map = loadMap(mapPath(GetParam()));
    EXPECT_EQ(map.skybox.face_size, 512u);
    EXPECT_EQ(map.skybox.rgba.size(), 6u * 512u * 512u * 4u);
}

INSTANTIATE_TEST_SUITE_P(ClassicT2Maps, ClassicMapsTest,
                         ::testing::Values("katabatic_t2", "dangerous_crossing_t2", "raindance_t2"),
                         [](::testing::TestParamInfo<std::string> const& info) {
                             return info.param;
                         });

}  // namespace
}  // namespace unbound
