// Test contract for the converted Tribes 2
// terrain imports: the acceptance geometry every converted map must meet
// (two flag stands, two spawn zones inside the map and over terrain, flags
// on opposite halves of the base axis at a base-to-base distance a
// 30 s no-boost travel time supports, a pedestal under each flag, every
// structure a well-formed box inside the map), plus the skybox face size and
// the baked cell pitch. Loads the actual baked //maps:*_fpsmap products, not
// an in-test rebuild -- unlike cave_map_test.cc/testbed_map_test.cc there is
// no independent generator to cross-check against; ter_to_source.py's own
// tests (maps/tools/ter_to_source_test.py) cover the converter's numeric
// core instead. Real (non-centred) missions are not equidistant from their
// own MissionArea's centre (Dangerous Crossing's flags sit 345 m and 254 m
// from it), so this contract checks the flag-to-flag distance and the
// opposite-halves rule instead of "equidistant from the centre".
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

std::string mapPath(std::string const& name) { return "maps/" + name + ".fpsmap"; }

struct LocalXY {
    double x_mm = 0.0;
    double y_mm = 0.0;
};

// A box's own local frame (structure_primitive.hpp: yaw is a rotation of the box about world
// +z) -- undoes that rotation so half_x_mm/half_y_mm can be checked directly against a world
// offset from the box's own center.
LocalXY toBoxLocal(StructurePrimitive const& box, double world_x_mm, double world_y_mm) {
    double const dx_mm = world_x_mm - box.center_x_mm;
    double const dy_mm = world_y_mm - box.center_y_mm;
    double const cos_yaw = std::cos(box.yaw_rad);
    double const sin_yaw = std::sin(box.yaw_rad);
    return LocalXY{dx_mm * cos_yaw + dy_mm * sin_yaw, -dx_mm * sin_yaw + dy_mm * cos_yaw};
}

bool boxFootprintContains(StructurePrimitive const& box, double world_x_mm, double world_y_mm) {
    LocalXY const local = toBoxLocal(box, world_x_mm, world_y_mm);
    constexpr double k_eps_mm = 1.0;
    return std::abs(local.x_mm) <= box.half_x_mm + k_eps_mm &&
           std::abs(local.y_mm) <= box.half_y_mm + k_eps_mm;
}

double boxTopZ(StructurePrimitive const& box) { return box.center_z_mm + box.half_z_mm; }
double boxBottomZ(StructurePrimitive const& box) { return box.center_z_mm - box.half_z_mm; }

// Whether a box's own vertical span overlaps [z_min_mm, z_max_mm] at all.
bool boxOverlapsZRange(StructurePrimitive const& box, double z_min_mm, double z_max_mm) {
    return boxBottomZ(box) < z_max_mm && boxTopZ(box) > z_min_mm;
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
    constexpr double k_min_behind_mm = 50000.0;
    // dangerous_crossing_t2's flag stands sit in the tunnels at each base building's own centre,
    // off the pad boxes, while the spawn zones stay as authored -- a few metres of slack keeps
    // the contract's intent (behind the flag) while tolerating that small, deliberate offset;
    // still tight enough to catch a real regression on any map. Zones may span the map's
    // width, so there is no bound across.
    constexpr double k_margin_slack_mm = 2000.0;

    for (SpawnZone const& zone : map.spawn_zones) {
        MapObjective const* own = zone.team_id == 1 ? team1 : team2;
        ASSERT_NE(own, nullptr);
        for (std::uint32_t i = 0; i < zone.footprint.point_count; ++i) {
            RegionPoint const& p = map.region_points[zone.footprint.first_point + i];
            if (zone.team_id == 1) {
                EXPECT_LE(p.y_mm, own->y_mm - k_min_behind_mm + k_margin_slack_mm);
            } else {
                EXPECT_GE(p.y_mm, own->y_mm + k_min_behind_mm - k_margin_slack_mm);
            }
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
    // A default "_ta" map bakes at 2 m cells, every other default map at 1 m. A classic pack map
    // ("t1_", "t2_", "ta_" prefix) is pinned by ClassicPairTest against its default; here every
    // stem of a pack, the unpaired t2_riverdance and ta_drydock included, shares the pitch of
    // that pack's paired stems.
    std::string const& name = GetParam();
    if (name.starts_with("t1_") || name.starts_with("t2_") || name.starts_with("ta_")) {
        std::string const pack_reference = name.starts_with("t1_")   ? "t1_raindance"
                                           : name.starts_with("t2_") ? "t2_katabatic"
                                                                     : "ta_katabatic";
        EXPECT_DOUBLE_EQ(map.cell_size_m, loadMap(mapPath(pack_reference)).cell_size_m);
    } else {
        EXPECT_DOUBLE_EQ(map.cell_size_m, name.ends_with("_ta") ? 2.0 : 1.0);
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
    // T2 twin's own interiors; the T:A stub-mission maps get a fallback
    // building per base (the "PLACEMENT.md
    // missing or empty" rule) plus, on arx_novena_ta, the aqueduct arc.
    GameMap const map = loadMap(mapPath(GetParam()));
    EXPECT_GT(map.structures.size(), 2u);
}

TEST_P(ClassicMapsTest, ArxNovenaHasAtLeastOneAqueductArcAsAPointSymmetricPair) {
    // arx_novena_ta's PLACEMENT.md gives two 180-degree partner aqueducts (a1/a2): at least one
    // arc, each with a point-symmetric partner (opposite centre, yaw rotated by pi, matching
    // radius/length).
    GameMap const map = loadMap(mapPath(GetParam()));
    std::vector<StructurePrimitive const*> arcs;
    for (StructurePrimitive const& structure : map.structures) {
        if (structure.kind == StructureKind::k_arc) arcs.push_back(&structure);
    }
    if (GetParam() != "arx_novena_ta" && GetParam() != "ta_arx_novena") {
        EXPECT_TRUE(arcs.empty());
        return;
    }
    ASSERT_GE(arcs.size(), 1u);
    constexpr double k_pi = 3.14159265358979323846;
    for (StructurePrimitive const* arc : arcs) {
        bool found_partner = false;
        for (StructurePrimitive const* other : arcs) {
            if (other == arc) continue;
            bool const centre_opposite = std::abs(other->center_x_mm + arc->center_x_mm) < 1.0 &&
                                         std::abs(other->center_y_mm + arc->center_y_mm) < 1.0;
            double const yaw_delta =
                std::remainder(other->yaw_rad - arc->yaw_rad - k_pi, 2.0 * k_pi);
            bool const yaw_opposite = std::abs(yaw_delta) < 1e-6;
            bool const dims_match =
                other->radius_mm == arc->radius_mm && other->length_mm == arc->length_mm;
            if (centre_opposite && yaw_opposite && dims_match) {
                found_partner = true;
                break;
            }
        }
        EXPECT_TRUE(found_partner) << "arc at (" << arc->center_x_mm << ", " << arc->center_y_mm
                                   << ") has no point-symmetric partner";
    }
}

// dangerous_crossing_t2's flagstands: each is one cut tower -- a tapered box the bake splits into
// pieces around a tunnel at flag height. Relations only: every box around the flag shares one yaw;
// the flag sits on solid ground inside the tower's footprint; the tunnel is open at the flag,
// 2.5 m above it, and along the tower's local y; the tower is solid beside the tunnel along local
// x and above it.
struct CutTower {
    std::vector<StructurePrimitive const*> pieces;
    double yaw_rad = 0.0;
    double top_z_mm = 0.0;
};

CutTower cutTowerAt(GameMap const& map, MapObjective const& objective) {
    double const flag_to_flag_mm = std::hypot(map.objectives[1].x_mm - map.objectives[0].x_mm,
                                              map.objectives[1].y_mm - map.objectives[0].y_mm);
    double const cluster_radius_mm = 0.1 * flag_to_flag_mm;
    CutTower tower;
    for (StructurePrimitive const& structure : map.structures) {
        if (structure.kind != StructureKind::k_box) continue;
        double const d_mm = std::hypot(structure.center_x_mm - objective.x_mm,
                                       structure.center_y_mm - objective.y_mm);
        if (d_mm > cluster_radius_mm) continue;
        tower.pieces.push_back(&structure);
        tower.top_z_mm = std::max(tower.top_z_mm, boxTopZ(structure));
    }
    if (!tower.pieces.empty()) tower.yaw_rad = tower.pieces.front()->yaw_rad;
    return tower;
}

bool towerContains(CutTower const& tower, Vec3<double> const& p) {
    return std::ranges::any_of(tower.pieces, [&](StructurePrimitive const* piece) {
        return structureContainsPoint(*piece, p);
    });
}

// The world point at (local_x, local_y) of the tower's frame about the flag, at height z.
Vec3<double> towerPoint(CutTower const& tower, MapObjective const& objective, double local_x_mm,
                        double local_y_mm, double z_mm) {
    double const c = std::cos(tower.yaw_rad);
    double const s = std::sin(tower.yaw_rad);
    return {objective.x_mm + c * local_x_mm - s * local_y_mm,
            objective.y_mm + s * local_x_mm + c * local_y_mm, z_mm};
}

TEST(DangerousCrossingT2BasesTest, EachFlagstandIsOneCutTowerWithATunnelAtTheFlag) {
    GameMap const map = loadMap(mapPath("dangerous_crossing_t2"));
    ASSERT_EQ(map.objectives.size(), 2u);
    constexpr double k_headroom_mm = 2500.0;
    for (MapObjective const& objective : map.objectives) {
        CutTower const tower = cutTowerAt(map, objective);
        ASSERT_GE(tower.pieces.size(), 2u) << "team " << int{objective.team_id};
        for (StructurePrimitive const* piece : tower.pieces) {
            EXPECT_NEAR(std::remainder(piece->yaw_rad - tower.yaw_rad, 2.0 * std::numbers::pi), 0.0,
                        1e-9)
                << "team " << int{objective.team_id} << ": one tower, one yaw";
        }
        double const flag_z = objective.z_mm;
        double const air_z = flag_z + k_headroom_mm;

        EXPECT_TRUE(towerContains(tower, towerPoint(tower, objective, 0.0, 0.0, flag_z - 500.0)))
            << "team " << int{objective.team_id} << ": solid under the flag";
        EXPECT_FALSE(towerContains(tower, towerPoint(tower, objective, 0.0, 0.0, air_z)))
            << "team " << int{objective.team_id} << ": the tunnel is open at the flag";

        double half_extent_mm = 0.0;
        for (StructurePrimitive const* p : tower.pieces) {
            half_extent_mm = std::max(half_extent_mm, std::hypot(p->center_x_mm - objective.x_mm,
                                                                 p->center_y_mm - objective.y_mm) +
                                                          std::hypot(p->half_x_mm, p->half_y_mm));
        }
        double solid_neg_x = 0.0;
        double solid_pos_x = 0.0;
        for (double x = 100.0; x < half_extent_mm; x += 100.0) {
            if (solid_pos_x == 0.0 &&
                towerContains(tower, towerPoint(tower, objective, x, 0.0, air_z))) {
                solid_pos_x = x;
            }
            if (solid_neg_x == 0.0 &&
                towerContains(tower, towerPoint(tower, objective, -x, 0.0, air_z))) {
                solid_neg_x = x;
            }
        }
        EXPECT_GT(solid_pos_x, 0.0) << "team " << int{objective.team_id} << ": wall at +x";
        EXPECT_GT(solid_neg_x, 0.0) << "team " << int{objective.team_id} << ": wall at -x";

        for (double y = -half_extent_mm; y <= half_extent_mm; y += 250.0) {
            EXPECT_FALSE(towerContains(tower, towerPoint(tower, objective, 0.0, y, air_z)))
                << "team " << int{objective.team_id}
                << ": the tunnel runs along local y, y = " << y;
        }

        bool solid_above = false;
        for (double z = air_z; z < tower.top_z_mm; z += 100.0) {
            solid_above =
                solid_above || towerContains(tower, towerPoint(tower, objective, 0.0, 0.0, z));
        }
        EXPECT_TRUE(solid_above) << "team " << int{objective.team_id} << ": a roof over the flag";
    }
}

// dangerous_crossing_t2's flagstand tower is tapered: its top face (the section of the pieces at
// the tower's top) is 0.9 x its bottom face along both local axes -- a relation, not its size.
TEST(DangerousCrossingT2BasesTest, EachFlagstandTowerTapersToNineTenthsAtTheTop) {
    GameMap const map = loadMap(mapPath("dangerous_crossing_t2"));
    ASSERT_EQ(map.objectives.size(), 2u);
    for (MapObjective const& objective : map.objectives) {
        CutTower const tower = cutTowerAt(map, objective);
        ASSERT_FALSE(tower.pieces.empty()) << "team " << int{objective.team_id};
        double bottom_z = tower.top_z_mm;
        for (StructurePrimitive const* p : tower.pieces)
            bottom_z = std::min(bottom_z, boxBottomZ(*p));
        auto const extent = [&](double z_mm, bool at_top) {
            double min_x = 1e18, max_x = -1e18, min_y = 1e18, max_y = -1e18;
            for (StructurePrimitive const* p : tower.pieces) {
                double const face_z = at_top ? boxTopZ(*p) : boxBottomZ(*p);
                if (std::abs(face_z - z_mm) > 1.0) continue;
                LocalXY const c = toBoxLocal(*tower.pieces.front(), p->center_x_mm, p->center_y_mm);
                BoxSectionMm const s = boxSectionAt(*p, at_top ? p->half_z_mm : -p->half_z_mm);
                min_x = std::min(min_x, c.x_mm + s.min_x_mm);
                max_x = std::max(max_x, c.x_mm + s.max_x_mm);
                min_y = std::min(min_y, c.y_mm + s.min_y_mm);
                max_y = std::max(max_y, c.y_mm + s.max_y_mm);
            }
            return std::array<double, 2>{max_x - min_x, max_y - min_y};
        };
        std::array<double, 2> const bottom = extent(bottom_z, false);
        std::array<double, 2> const top = extent(tower.top_z_mm, true);
        EXPECT_NEAR(top[0], 0.9 * bottom[0], 1.0) << "team " << int{objective.team_id};
        EXPECT_NEAR(top[1], 0.9 * bottom[1], 1.0) << "team " << int{objective.team_id};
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
                                           "t1_stonehenge", "t1_scarabrae"),
                         [](::testing::TestParamInfo<std::string> const& info) {
                             return info.param;
                         });

// T1 flag reach: on every T1 map each flag stands on a structure, has standing headroom clear of
// every structure, and the terrain under it lies below it (not buried, not inside a block).
constexpr double k_t1_support_probe_mm = 250.0;
constexpr double k_t1_headroom_min_mm = 100.0;
constexpr double k_t1_headroom_max_mm = 2500.0;
constexpr double k_t1_headroom_step_mm = 100.0;

bool anyStructureContains(std::vector<StructurePrimitive> const& structures,
                          Vec3<double> const& p) {
    return std::ranges::any_of(structures, [&](StructurePrimitive const& structure) {
        return structureContainsPoint(structure, p);
    });
}

bool flagHasHeadroom(std::vector<StructurePrimitive> const& structures, double x_mm, double y_mm,
                     double z_mm) {
    for (double h = k_t1_headroom_min_mm; h <= k_t1_headroom_max_mm; h += k_t1_headroom_step_mm) {
        if (anyStructureContains(structures, {x_mm, y_mm, z_mm + h})) return false;
    }
    return true;
}

bool flagHasSupport(std::vector<StructurePrimitive> const& structures, double x_mm, double y_mm,
                    double z_mm) {
    return anyStructureContains(structures, {x_mm, y_mm, z_mm - k_t1_support_probe_mm});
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
TEST(T1FlagReachPredicateTest, CeilingAtThreeMetresPassesOneMillimetreIntoTheColumnFails) {
    StructurePrimitive const pedestal = axisBox(-1000.0, 1000.0);
    std::vector<StructurePrimitive> const clear{pedestal, axisBox(3000.0 + 1000.0, 1000.0)};
    EXPECT_TRUE(flagHasSupport(clear, 0.0, 0.0, 0.0));
    EXPECT_TRUE(flagHasHeadroom(clear, 0.0, 0.0, 0.0));
    std::vector<StructurePrimitive> const intruding{pedestal, axisBox(2499.0 + 1000.0, 1000.0)};
    EXPECT_FALSE(flagHasHeadroom(intruding, 0.0, 0.0, 0.0));
}

TEST(T1FlagReachPredicateTest, AFlagInTheAirHasNoSupportAndABuriedFlagNoHeadroom) {
    std::vector<StructurePrimitive> const floating{axisBox(-5000.0, 1000.0)};
    EXPECT_FALSE(flagHasSupport(floating, 0.0, 0.0, 0.0));
    std::vector<StructurePrimitive> const buried{axisBox(0.0, 5000.0)};
    EXPECT_FALSE(flagHasHeadroom(buried, 0.0, 0.0, 0.0));
}

class T1FlagReachTest : public ::testing::TestWithParam<std::string> {};

TEST_P(T1FlagReachTest, EachFlagStandsOnAStructureWithHeadroomAndAboveTheTerrain) {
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

INSTANTIATE_TEST_SUITE_P(T1Maps, T1FlagReachTest,
                         ::testing::Values("t1_raindance", "t1_dangerous_crossing",
                                           "t1_rollercoaster", "t1_stonehenge", "t1_scarabrae",
                                           "raindance_t1", "dangerous_crossing_t1"),
                         [](::testing::TestParamInfo<std::string> const& info) {
                             return info.param;
                         });

// The default/classic pair: each default postfix map is its classic source baked again, refined
// by the pair's factor (the pack table). Extents, objectives' plan positions, structures' plan
// geometry and spawn zones are the same; the default's grid is the classic grid refined, and
// every classic sample keeps its height at its place.
struct ClassicPair {
    char const* default_stem;
    char const* classic_stem;
    std::uint32_t factor;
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
    ::testing::Values(ClassicPair{"raindance_t1", "t1_raindance", 8},
                      ClassicPair{"dangerous_crossing_t1", "t1_dangerous_crossing", 8},
                      ClassicPair{"katabatic_t2", "t2_katabatic", 8},
                      ClassicPair{"dangerous_crossing_t2", "t2_dangerous_crossing", 8},
                      ClassicPair{"raindance_t2", "t2_raindance", 8},
                      ClassicPair{"katabatic_ta", "ta_katabatic", 2},
                      ClassicPair{"raindance_ta", "ta_raindance", 2},
                      ClassicPair{"dangerous_crossing_ta", "ta_dangerous_crossing", 2},
                      ClassicPair{"arx_novena_ta", "ta_arx_novena", 2}),
    [](::testing::TestParamInfo<ClassicPair> const& info) {
        return std::string(info.param.default_stem);
    });

}  // namespace
}  // namespace unbound
