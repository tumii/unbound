/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Test contract for the converted Tribes 2
// terrain imports: the acceptance geometry every converted map must meet
// (two flag stands, two spawn zones inside the map and over terrain, flags
// on opposite halves of the base axis at a base-to-base distance a
// 30 s no-boost travel time supports, every structure a well-formed box inside the map), plus the
// skybox face size and the baked cell pitch. Loads the actual baked //maps:*_ubdmap products, not
// an in-test rebuild -- unlike cave_map_test.cc/testbed_map_test.cc there is no independent
// generator to cross-check against; ter_to_source.py's own tests (maps/tools/ter_to_source_test.py)
// cover the converter's numeric core instead. Real (non-centred) missions are not equidistant from
// their own MissionArea's centre (Dangerous Crossing's flags sit 345 m and 254 m from it), so this
// contract checks the flag-to-flag distance and the opposite-halves rule instead of "equidistant
// from the centre".
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

std::string mapPath(std::string const& name) { return "maps/" + name + ".ubdmap"; }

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
        }
    }
    EXPECT_EQ(teams_seen, 0b0110);
}

TEST_P(ClassicMapsTest, FlagsAreSouthAndNorth) {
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

    double const dx_mm = team2->x_mm - team1->x_mm;
    double const dy_mm = team2->y_mm - team1->y_mm;
    double const dist_mm = std::hypot(dx_mm, dy_mm);
    // Maps are symmetrical, with approximate dimensions by base-to-base travel time (30 s,
    // no-boost): real 350-2100 m covers every measured map (the shortest, T1 Dangerous Crossing,
    // 387 m; Katabatic 1060 m, Riverdance 1000 m, Scarabrae 969 m) and every stub's band-fraction
    // placement.
    EXPECT_GE(dist_mm, 350.0 * 1000.0);
    EXPECT_LE(dist_mm, 2100.0 * 1000.0);

    // Every two-base map is baked with team 1 south
    // (-y) and team 2 north (+y), so the north-up minimap and the map screen
    // agree on every map.
    EXPECT_LT(team1->y_mm, 0.0) << "expected team 1 south of the map centre";
    EXPECT_GT(team2->y_mm, 0.0) << "expected team 2 north of the map centre";
    EXPECT_GE(std::abs(dy_mm), std::abs(dx_mm)) << "expected the base axis to run north-south";
}

TEST_P(ClassicMapsTest, HasA512SkyboxFace) {
    GameMap const map = loadMap(mapPath(GetParam()));
    EXPECT_EQ(map.skybox.face_size, 512u);
    EXPECT_EQ(map.skybox.rgba.size(), 6u * 512u * 512u * 4u);
}

TEST_P(ClassicMapsTest, EveryStructureIsWellFormedAndInsideTheMap) {
    GameMap const map = loadMap(mapPath(GetParam()));
    double const half_w_mm = map.width_m * 500.0;
    double const half_h_mm = map.depth_m * 500.0;
    for (StructurePrimitive const& structure : map.structures) {
        switch (structure.kind) {
            case StructureKind::k_box:
            case StructureKind::k_wedge:
                EXPECT_GT(structure.half_x_mm, 0.0);
                EXPECT_GT(structure.half_y_mm, 0.0);
                EXPECT_GT(structure.half_z_mm, 0.0);
                break;
            case StructureKind::k_arc:
                EXPECT_GT(structure.radius_mm, 0.0);
                EXPECT_GT(structure.length_mm, 0.0);
                EXPECT_GT(structure.sweep_rad, 0.0);
                EXPECT_LE(structure.sweep_rad, 2.0 * std::numbers::pi);
                break;
        }
        EXPECT_GE(structure.center_x_mm, -half_w_mm);
        EXPECT_LE(structure.center_x_mm, half_w_mm);
        EXPECT_GE(structure.center_y_mm, -half_h_mm);
        EXPECT_LE(structure.center_y_mm, half_h_mm);
    }
}

// The spawn zone contract for one vertex: at least 50 m behind its own flag (south of it for
// team 1, north of it for team 2). The tolerance is float rounding of the baked coordinates, not a
// calibration: a vertex 2 mm short fails. Zones may span the map's width, so there is no bound
// across.
bool vertexSitsBehindFlag(int team_id, double vertex_y_mm, double flag_y_mm) {
    constexpr double k_min_behind_mm = 50000.0;
    constexpr double k_rounding_tolerance_mm = 1.0;
    return team_id == 1 ? vertex_y_mm <= flag_y_mm - k_min_behind_mm + k_rounding_tolerance_mm
                        : vertex_y_mm >= flag_y_mm + k_min_behind_mm - k_rounding_tolerance_mm;
}

TEST(SpawnZoneBehindFlagPredicateTest, ExactlyFiftyMetresPassesTwoMillimetresShortFails) {
    EXPECT_TRUE(vertexSitsBehindFlag(1, 10000.0 - 50000.0, 10000.0));
    EXPECT_FALSE(vertexSitsBehindFlag(1, 10000.0 - 50000.0 + 2.0, 10000.0));
    EXPECT_TRUE(vertexSitsBehindFlag(2, 10000.0 + 50000.0, 10000.0));
    EXPECT_FALSE(vertexSitsBehindFlag(2, 10000.0 + 50000.0 - 2.0, 10000.0));
}

TEST_P(ClassicMapsTest, SpawnZonesSitBehindTheirFlag) {
    // The spawn zone contract: every vertex of a team's zone is at least 50 m behind its own
    // flag (south of it for team 1, north of it for team 2).
    GameMap const map = loadMap(mapPath(GetParam()));
    ASSERT_EQ(map.objectives.size(), 2u);
    ASSERT_EQ(map.spawn_zones.size(), 2u);
    MapObjective const* team1 = nullptr;
    MapObjective const* team2 = nullptr;
    for (MapObjective const& objective : map.objectives) {
        if (objective.team_id == 1) team1 = &objective;
        if (objective.team_id == 2) team2 = &objective;
    }
    ASSERT_NE(team1, nullptr);
    ASSERT_NE(team2, nullptr);
    for (SpawnZone const& zone : map.spawn_zones) {
        MapObjective const* own = zone.team_id == 1 ? team1 : team2;
        ASSERT_NE(own, nullptr);
        for (std::uint32_t i = 0; i < zone.footprint.point_count; ++i) {
            RegionPoint const& p = map.region_points[zone.footprint.first_point + i];
            EXPECT_TRUE(vertexSitsBehindFlag(int{zone.team_id}, p.y_mm, own->y_mm))
                << "team " << int{zone.team_id} << " vertex y " << p.y_mm << ", flag y "
                << own->y_mm;
        }
    }
}

TEST_P(ClassicMapsTest, LayerZeroIsStyled) {
    GameMap const map = loadMap(mapPath(GetParam()));
    ASSERT_FALSE(map.layers.empty());
    EXPECT_FALSE(map.layers[0].style == LayerStyle{});
}

TEST_P(ClassicMapsTest, HasTheExpectedCellPitchAndAReasonableExtent) {
    GameMap const map = loadMap(mapPath(GetParam()));
    // A default "_ta" map bakes at 2.56 m cells (its 5.12 m source refined by 2), every other
    // default map at 1 m. A classic pack map
    // ("t1_", "t2_", "ta_" prefix) is pinned by ClassicPairTest against its default; here every
    // stem of the T1 and TA packs, the unpaired ta_drydock included, shares the pitch of that
    // pack's paired stems. A T2 stem keeps its mission's own terrain square, 8 or 9 m.
    std::string const& name = GetParam();
    if (name.starts_with("t2_")) {
        EXPECT_TRUE(map.cell_size_m == 8.0 || map.cell_size_m == 9.0) << map.cell_size_m;
    } else if (name.starts_with("t1_") || name.starts_with("ta_")) {
        std::string const pack_reference =
            name.starts_with("t1_") ? "t1_raindance" : "ta_katabatic";
        EXPECT_DOUBLE_EQ(map.cell_size_m, loadMap(mapPath(pack_reference)).cell_size_m);
    } else {
        EXPECT_DOUBLE_EQ(map.cell_size_m, name.ends_with("_ta") ? 2.56 : 1.0);
    }
    // Not a tight bound (extents follow each mission's own area plus the
    // crop margin, never pinned exactly) -- just above the flag-to-flag
    // distance floor above, so the map is not degenerate. The smallest real
    // T2 mission measured here, t2_riverdance, is 840 x 1416 m.
    EXPECT_GT(map.width_m, 600.0);
    EXPECT_GT(map.depth_m, 600.0);
}

TEST_P(ClassicMapsTest, HasMoreStructuresThanJustThePedestals) {
    // The four real Tribes 2 missions keep base-block interiors beyond the
    // two flag pedestals (towers, pads, buildings); the T1 maps reuse their
    // T2 twin's own interiors; the T:A maps carry their converted bases as
    // boxes plus, on Drydock, the ship cylinders and, on Arx Novena, the
    // aqueduct troughs.
    GameMap const map = loadMap(mapPath(GetParam()));
    EXPECT_GT(map.structures.size(), 2u);
}

TEST_P(ClassicMapsTest, EveryStructureDrawsABlackOutline) {
    GameMap const map = loadMap(mapPath(GetParam()));
    LayerRgba const black{0.0f, 0.0f, 0.0f, 1.0f};
    EXPECT_EQ(map.structure_style.outline_color, black);
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        EXPECT_EQ(map.structures[i].style.outline_color, map.structure_style.outline_color)
            << "structure " << i;
    }
}

INSTANTIATE_TEST_SUITE_P(ClassicMaps, ClassicMapsTest,
                         ::testing::Values("katabatic_t2", "dangerous_crossing_t2", "raindance_t2",
                                           "raindance_t1", "dangerous_crossing_t1", "katabatic_ta",
                                           "raindance_ta", "dangerous_crossing_ta", "arx_novena_ta",
                                           "t1_raindance", "t1_dangerous_crossing", "t2_katabatic",
                                           "t2_dangerous_crossing", "t2_raindance", "t2_riverdance",
                                           "ta_katabatic", "ta_raindance", "ta_dangerous_crossing",
                                           "ta_arx_novena", "ta_drydock", "t1_rollercoaster",
                                           "t1_stonehenge", "t1_scarabrae", "t2_scarabrae"),
                         [](::testing::TestParamInfo<std::string> const& info) {
                             return info.param;
                         });

// Classic flag reach: on every T1, T2 and TA map and their defaults each flag stands on a
// structure, has standing headroom clear of every structure, and the terrain under it lies below it
// (not buried, not inside a block).
constexpr double k_support_probe_mm = 250.0;
constexpr double k_headroom_min_mm = 100.0;
constexpr double k_headroom_max_mm = 2500.0;
constexpr double k_headroom_step_mm = 100.0;

bool anyStructureContains(std::vector<StructurePrimitive> const& structures,
                          Vec3<double> const& p) {
    return std::ranges::any_of(structures, [&](StructurePrimitive const& structure) {
        return structureContainsPoint(structure, p);
    });
}

bool flagHasHeadroom(std::vector<StructurePrimitive> const& structures, double x_mm, double y_mm,
                     double z_mm) {
    for (double h = k_headroom_min_mm; h <= k_headroom_max_mm; h += k_headroom_step_mm) {
        if (anyStructureContains(structures, {x_mm, y_mm, z_mm + h})) return false;
    }
    return true;
}

bool flagHasSupport(std::vector<StructurePrimitive> const& structures, double x_mm, double y_mm,
                    double z_mm) {
    return anyStructureContains(structures, {x_mm, y_mm, z_mm - k_support_probe_mm});
}

StructurePrimitive axisBox(double center_z_mm, double half_z_mm) {
    StructurePrimitive box{};
    box.kind = StructureKind::k_box;
    box.center_z_mm = center_z_mm;
    box.half_x_mm = 2000.0;
    box.half_y_mm = 2000.0;
    box.half_z_mm = half_z_mm;
    return box;
}

// The predicate's boundaries, on a flag at the origin standing on a pedestal: a ceiling whose
// bottom face sits exactly at flag + 3000 mm (the converter's kept clearance) passes; one
// reaching 1 mm into the 2500 mm column fails.
TEST(ClassicFlagReachPredicateTest, CeilingAtThreeMetresPassesOneMillimetreIntoTheColumnFails) {
    StructurePrimitive const pedestal = axisBox(-1000.0, 1000.0);
    std::vector<StructurePrimitive> const clear{pedestal, axisBox(3000.0 + 1000.0, 1000.0)};
    EXPECT_TRUE(flagHasSupport(clear, 0.0, 0.0, 0.0));
    EXPECT_TRUE(flagHasHeadroom(clear, 0.0, 0.0, 0.0));
    std::vector<StructurePrimitive> const intruding{pedestal, axisBox(2499.0 + 1000.0, 1000.0)};
    EXPECT_FALSE(flagHasHeadroom(intruding, 0.0, 0.0, 0.0));
}

TEST(ClassicFlagReachPredicateTest, AFlagInTheAirHasNoSupportAndABuriedFlagNoHeadroom) {
    std::vector<StructurePrimitive> const floating{axisBox(-5000.0, 1000.0)};
    EXPECT_FALSE(flagHasSupport(floating, 0.0, 0.0, 0.0));
    std::vector<StructurePrimitive> const buried{axisBox(0.0, 5000.0)};
    EXPECT_FALSE(flagHasHeadroom(buried, 0.0, 0.0, 0.0));
}

class ClassicFlagReachTest : public ::testing::TestWithParam<std::string> {};

TEST_P(ClassicFlagReachTest, EachFlagStandsOnAStructureWithHeadroomAndAboveTheTerrain) {
    GameMap const map = loadMap(mapPath(GetParam()));
    ASSERT_EQ(map.objectives.size(), 2u);
    for (MapObjective const& objective : map.objectives) {
        int const team = int{objective.team_id};
        EXPECT_TRUE(flagHasSupport(map.structures, objective.x_mm, objective.y_mm, objective.z_mm))
            << "team " << team << ": no structure under the flag";
        EXPECT_TRUE(flagHasHeadroom(map.structures, objective.x_mm, objective.y_mm, objective.z_mm))
            << "team " << team << ": a structure inside the flag's headroom column";
        GroundSample const ground = sampleGround(map, objective.x_mm * mm, objective.y_mm * mm);
        EXPECT_LT(ground.height_mm, objective.z_mm * mm)
            << "team " << team << ": the terrain is above the flag";
    }
}

INSTANTIATE_TEST_SUITE_P(
    ClassicMaps, ClassicFlagReachTest,
    ::testing::Values("t1_raindance", "t1_dangerous_crossing", "t1_rollercoaster", "t1_stonehenge",
                      "t1_scarabrae", "raindance_t1", "dangerous_crossing_t1", "t2_katabatic",
                      "t2_dangerous_crossing", "t2_raindance", "t2_riverdance", "t2_scarabrae",
                      "katabatic_t2", "dangerous_crossing_t2", "raindance_t2", "ta_katabatic",
                      "ta_raindance", "ta_dangerous_crossing", "ta_arx_novena", "ta_drydock",
                      "katabatic_ta", "raindance_ta", "dangerous_crossing_ta", "arx_novena_ta"),
    [](::testing::TestParamInfo<std::string> const& info) { return info.param; });

// The default/classic pair: each default postfix map is its classic source baked again, refined
// by the pair's factor (the pack table). Extents, objectives' plan positions, structures' plan
// geometry and spawn zones are the same; the default's grid is the classic grid refined, and
// every classic sample keeps its height at its place. `raindance_t1`, `dangerous_crossing_t1`,
// `katabatic_t2`, `raindance_t2`, `dangerous_crossing_t2`, `katabatic_ta`, `raindance_ta`,
// `dangerous_crossing_ta` and `arx_novena_ta` have their own hand-edited sources, so only their
// structures differ
// (`same_structures` is false).
struct ClassicPair {
    char const* default_stem;
    char const* classic_stem;
    std::uint32_t factor;
    bool same_structures = true;
};

class ClassicPairTest : public ::testing::TestWithParam<ClassicPair> {};

TEST_P(ClassicPairTest, TheDefaultIsTheClassicMapRefined) {
    ClassicPair const pair = GetParam();
    GameMap const fine = loadMap(mapPath(pair.default_stem));
    GameMap const coarse = loadMap(mapPath(pair.classic_stem));
    EXPECT_DOUBLE_EQ(fine.width_m, coarse.width_m);
    EXPECT_DOUBLE_EQ(fine.depth_m, coarse.depth_m);
    EXPECT_DOUBLE_EQ(fine.cell_size_m * pair.factor, coarse.cell_size_m);
    ASSERT_EQ(fine.layers.size(), coarse.layers.size());
    for (std::size_t li = 0; li < coarse.layers.size(); ++li) {
        MapLayer const& c = coarse.layers[li];
        MapLayer const& f = fine.layers[li];
        ASSERT_EQ(f.grid_width, (c.grid_width - 1) * pair.factor + 1) << "layer " << li;
        ASSERT_EQ(f.grid_height, (c.grid_height - 1) * pair.factor + 1) << "layer " << li;
        std::size_t mismatches = 0;
        for (std::uint32_t j = 0; j < c.grid_height; ++j) {
            for (std::uint32_t i = 0; i < c.grid_width; ++i) {
                float const cv = c.heights_m[static_cast<std::size_t>(j) * c.grid_width + i];
                float const fv =
                    f.heights_m[static_cast<std::size_t>(j * pair.factor) * f.grid_width +
                                i * pair.factor];
                if (std::abs(static_cast<double>(cv) - fv) > 1e-3 && mismatches++ < 5) {
                    ADD_FAILURE() << "layer " << li << " sample (" << i << ", " << j
                                  << "): classic " << cv << " m, default " << fv << " m";
                }
            }
        }
        EXPECT_EQ(mismatches, 0u) << "layer " << li;
    }
}

TEST_P(ClassicPairTest, ObjectivesMatchPerTeamInPlan) {
    GameMap const fine = loadMap(mapPath(GetParam().default_stem));
    GameMap const coarse = loadMap(mapPath(GetParam().classic_stem));
    ASSERT_EQ(fine.objectives.size(), coarse.objectives.size());
    for (MapObjective const& c : coarse.objectives) {
        auto const f = std::ranges::find_if(fine.objectives, [&](MapObjective const& o) {
            return o.team_id == c.team_id && o.kind == c.kind;
        });
        ASSERT_NE(f, fine.objectives.end()) << "team " << int{c.team_id};
        // z may differ: a ground_relative height is read off the finer surface.
        EXPECT_NEAR(f->x_mm, c.x_mm, 1.0) << "team " << int{c.team_id};
        EXPECT_NEAR(f->y_mm, c.y_mm, 1.0) << "team " << int{c.team_id};
    }
}

TEST_P(ClassicPairTest, StructuresMatchInPlanAndSize) {
    if (!GetParam().same_structures) {
        GTEST_SKIP() << "the default has its own hand-edited structures";
    }
    GameMap const fine = loadMap(mapPath(GetParam().default_stem));
    GameMap const coarse = loadMap(mapPath(GetParam().classic_stem));
    ASSERT_EQ(fine.structures.size(), coarse.structures.size());
    for (std::size_t i = 0; i < coarse.structures.size(); ++i) {
        StructurePrimitive const& c = coarse.structures[i];
        StructurePrimitive const& f = fine.structures[i];
        EXPECT_EQ(f.kind, c.kind) << i;
        EXPECT_DOUBLE_EQ(f.center_x_mm, c.center_x_mm) << i;
        EXPECT_DOUBLE_EQ(f.center_y_mm, c.center_y_mm) << i;
        EXPECT_DOUBLE_EQ(f.half_x_mm, c.half_x_mm) << i;
        EXPECT_DOUBLE_EQ(f.half_y_mm, c.half_y_mm) << i;
        EXPECT_DOUBLE_EQ(f.half_z_mm, c.half_z_mm) << i;
        EXPECT_DOUBLE_EQ(f.yaw_rad, c.yaw_rad) << i;
    }
}

TEST_P(ClassicPairTest, SpawnZonePolygonsAreVertexForVertexEqual) {
    GameMap const fine = loadMap(mapPath(GetParam().default_stem));
    GameMap const coarse = loadMap(mapPath(GetParam().classic_stem));
    ASSERT_EQ(fine.spawn_zones.size(), coarse.spawn_zones.size());
    for (std::size_t z = 0; z < coarse.spawn_zones.size(); ++z) {
        SpawnZone const& c = coarse.spawn_zones[z];
        SpawnZone const& f = fine.spawn_zones[z];
        EXPECT_EQ(f.team_id, c.team_id) << z;
        ASSERT_EQ(f.footprint.shape, c.footprint.shape) << z;
        ASSERT_EQ(f.footprint.point_count, c.footprint.point_count) << z;
        for (std::uint32_t i = 0; i < c.footprint.point_count; ++i) {
            RegionPoint const& cp = coarse.region_points[c.footprint.first_point + i];
            RegionPoint const& fp = fine.region_points[f.footprint.first_point + i];
            EXPECT_DOUBLE_EQ(fp.x_mm, cp.x_mm) << z << ":" << i;
            EXPECT_DOUBLE_EQ(fp.y_mm, cp.y_mm) << z << ":" << i;
        }
    }
}

INSTANTIATE_TEST_SUITE_P(
    ClassicPairs, ClassicPairTest,
    ::testing::Values(ClassicPair{"raindance_t1", "t1_raindance", 8, false},
                      ClassicPair{"dangerous_crossing_t1", "t1_dangerous_crossing", 8, false},
                      ClassicPair{"katabatic_t2", "t2_katabatic", 8, false},
                      ClassicPair{"dangerous_crossing_t2", "t2_dangerous_crossing", 8, false},
                      ClassicPair{"raindance_t2", "t2_raindance", 8, false},
                      ClassicPair{"katabatic_ta", "ta_katabatic", 2, false},
                      ClassicPair{"raindance_ta", "ta_raindance", 2, false},
                      ClassicPair{"dangerous_crossing_ta", "ta_dangerous_crossing", 2, false},
                      ClassicPair{"arx_novena_ta", "ta_arx_novena", 2, false}),
    [](::testing::TestParamInfo<ClassicPair> const& info) {
        return std::string(info.param.default_stem);
    });

// Open flag surroundings on the T:A maps: a horizontal walk from a flag objective, lifted to head
// height, meets no structure over the stretch the base's layout leaves open.
constexpr double k_lift_mm = 2000.0;
constexpr double k_walk_step_mm = 250.0;

struct FlagWalk {
    char const* stem;
    /// Unit walk direction from team 1's flag, x and y.
    double team1_dx;
    double team1_dy;
    /// Unit walk direction from team 2's flag, x and y.
    double team2_dx;
    double team2_dy;
    double length_mm;
};

class ClassicTaFlagWalkTest : public ::testing::TestWithParam<FlagWalk> {};

TEST_P(ClassicTaFlagWalkTest, TheWalkFromEachFlagAtHeadHeightMeetsNoStructure) {
    FlagWalk const walk = GetParam();
    GameMap const map = loadMap(mapPath(walk.stem));
    ASSERT_EQ(map.objectives.size(), 2u);
    for (MapObjective const& objective : map.objectives) {
        double const dx = objective.team_id == 1 ? walk.team1_dx : walk.team2_dx;
        double const dy = objective.team_id == 1 ? walk.team1_dy : walk.team2_dy;
        int blocked = 0;
        for (double s = 0.0; s <= walk.length_mm; s += k_walk_step_mm) {
            Vec3<double> const p{objective.x_mm + dx * s, objective.y_mm + dy * s,
                                 objective.z_mm + k_lift_mm};
            if (anyStructureContains(map.structures, p) && blocked++ < 3) {
                ADD_FAILURE() << walk.stem << " team " << int{objective.team_id} << " direction ("
                              << dx << ", " << dy << "): blocked " << s / 1000.0 << " m out";
            }
        }
        EXPECT_EQ(blocked, 0) << walk.stem << " team " << int{objective.team_id};
    }
}

std::string flagWalkName(::testing::TestParamInfo<FlagWalk> const& info) {
    return std::string(info.param.stem);
}

// Arx Novena's side tunnels run 40 m along +x and along -x from each flag.
INSTANTIATE_TEST_SUITE_P(ArxSideTunnelsPlusX, ClassicTaFlagWalkTest,
                         ::testing::Values(FlagWalk{"ta_arx_novena", 1.0, 0.0, 1.0, 0.0, 40000.0},
                                           FlagWalk{"arx_novena_ta", 1.0, 0.0, 1.0, 0.0, 40000.0}),
                         flagWalkName);
INSTANTIATE_TEST_SUITE_P(ArxSideTunnelsMinusX, ClassicTaFlagWalkTest,
                         ::testing::Values(FlagWalk{"ta_arx_novena", -1.0, 0.0, -1.0, 0.0, 40000.0},
                                           FlagWalk{"arx_novena_ta", -1.0, 0.0, -1.0, 0.0,
                                                    40000.0}),
                         flagWalkName);
// Raindance's tower opens 10 m along +y from team 1 and along -y from team 2.
INSTANTIATE_TEST_SUITE_P(RaindanceTower, ClassicTaFlagWalkTest,
                         ::testing::Values(FlagWalk{"ta_raindance", 0.0, 1.0, 0.0, -1.0, 10000.0},
                                           FlagWalk{"raindance_ta", 0.0, 1.0, 0.0, -1.0, 10000.0}),
                         flagWalkName);

// Twin bases: on a map whose bases are symmetric, team 2's base square is the image of team 1's.
// Every box wholly inside team 1's square (half side 60 m about its objective) shrunk by 2 m has
// an image box, centre and world half-extents within 1 mm, under the map's symmetry about the
// objectives' midpoint. The bake turns a map by quarter turns so its base axis runs north-south: a
// point reflection stays one, and the mirror across the base axis' perpendicular is
// y -> 2 oy - y.
enum class TwinMode : std::uint8_t { k_point, k_mirror_across_base_axis };

struct TwinMap {
    char const* stem;
    TwinMode mode;
};

/// Mirrors ta_to_source.BASE_SQUARE_HALF_M (60 m).
constexpr double k_base_square_half_mm = 60000.0;
constexpr double k_base_square_shrink_mm = 2000.0;
constexpr double k_twin_tolerance_mm = 1.0;

/// \brief A box's half-extents along world x and y, mm.
struct HalfXY {
    double x_mm;
    double y_mm;
};

/// \brief The world x/y half-extents of an untilted box yawed by a multiple of a quarter turn;
/// nullopt for any other structure.
std::optional<HalfXY> worldHalfXY(StructurePrimitive const& s) {
    if (s.kind != StructureKind::k_box || s.pitch_rad != 0.0 || s.roll_rad != 0.0) {
        return std::nullopt;
    }
    if (std::abs(std::cos(s.yaw_rad)) > 1.0 - 1e-9) return HalfXY{s.half_x_mm, s.half_y_mm};
    if (std::abs(std::sin(s.yaw_rad)) > 1.0 - 1e-9) return HalfXY{s.half_y_mm, s.half_x_mm};
    return std::nullopt;
}

class ClassicTaTwinBaseTest : public ::testing::TestWithParam<TwinMap> {};

TEST_P(ClassicTaTwinBaseTest, EveryBoxInsideTeamOnesSquareHasItsImageInTeamTwosSquare) {
    TwinMap const twin = GetParam();
    GameMap const map = loadMap(mapPath(twin.stem));
    ASSERT_EQ(map.objectives.size(), 2u);
    MapObjective const* team1 = nullptr;
    MapObjective const* team2 = nullptr;
    for (MapObjective const& objective : map.objectives) {
        if (objective.team_id == 1) team1 = &objective;
        if (objective.team_id == 2) team2 = &objective;
    }
    ASSERT_NE(team1, nullptr);
    ASSERT_NE(team2, nullptr);
    double const ox = (team1->x_mm + team2->x_mm) / 2.0;
    double const oy = (team1->y_mm + team2->y_mm) / 2.0;
    double const inner = k_base_square_half_mm - k_base_square_shrink_mm;
    int checked = 0;
    int missing = 0;
    for (StructurePrimitive const& s : map.structures) {
        std::optional<HalfXY> const half = worldHalfXY(s);
        if (!half) continue;
        double const hx = half->x_mm;
        double const hy = half->y_mm;
        bool const inside = s.center_x_mm - hx >= team1->x_mm - inner &&
                            s.center_x_mm + hx <= team1->x_mm + inner &&
                            s.center_y_mm - hy >= team1->y_mm - inner &&
                            s.center_y_mm + hy <= team1->y_mm + inner;
        if (!inside) continue;
        ++checked;
        double const ix = twin.mode == TwinMode::k_point ? 2.0 * ox - s.center_x_mm : s.center_x_mm;
        double const iy = 2.0 * oy - s.center_y_mm;
        bool const found = std::ranges::any_of(map.structures, [&](StructurePrimitive const& t) {
            std::optional<HalfXY> const t_half = worldHalfXY(t);
            return t_half && std::abs(t.center_x_mm - ix) <= k_twin_tolerance_mm &&
                   std::abs(t.center_y_mm - iy) <= k_twin_tolerance_mm &&
                   std::abs(t.center_z_mm - s.center_z_mm) <= k_twin_tolerance_mm &&
                   std::abs(t_half->x_mm - hx) <= k_twin_tolerance_mm &&
                   std::abs(t_half->y_mm - hy) <= k_twin_tolerance_mm &&
                   std::abs(t.half_z_mm - s.half_z_mm) <= k_twin_tolerance_mm;
        });
        if (!found && missing++ < 5) {
            ADD_FAILURE() << twin.stem << ": no image of the box centred (" << s.center_x_mm << ", "
                          << s.center_y_mm << ", " << s.center_z_mm << ")";
        }
    }
    EXPECT_GT(checked, 0) << twin.stem << ": no box inside team 1's base square";
    EXPECT_EQ(missing, 0) << twin.stem << ": of " << checked << " boxes";
}

INSTANTIATE_TEST_SUITE_P(
    ClassicTaTwins, ClassicTaTwinBaseTest,
    ::testing::Values(TwinMap{"ta_arx_novena", TwinMode::k_point},
                      TwinMap{"ta_dangerous_crossing", TwinMode::k_mirror_across_base_axis},
                      TwinMap{"ta_raindance", TwinMode::k_point}),
    [](::testing::TestParamInfo<TwinMap> const& info) { return std::string(info.param.stem); });

}  // namespace
}  // namespace unbound
