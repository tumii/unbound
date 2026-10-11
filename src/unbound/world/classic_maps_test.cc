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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/box_section.hpp"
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
            EXPECT_TRUE(overTerrain(map, p.x_mm, p.y_mm)) << "vertex " << i;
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
    // no-boost): real 400-2100 m covers every measured map (Katabatic 1060 m, Riverdance 1000 m, DC
    // 600 m, Raindance 850 m) and every stub's band-fraction placement.
    EXPECT_GE(dist_mm, 400.0 * 1000.0);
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
                EXPECT_LE(structure.sweep_rad, 2.0 * 3.14159265358979323846);
                break;
        }
        EXPECT_GE(structure.center_x_mm, -half_w_mm);
        EXPECT_LE(structure.center_x_mm, half_w_mm);
        EXPECT_GE(structure.center_y_mm, -half_h_mm);
        EXPECT_LE(structure.center_y_mm, half_h_mm);
    }
}

TEST_P(ClassicMapsTest, SpawnZonesSitBehindTheirFlag) {
    // The spawn_boxes contract: every vertex of a
    // team's zone is at least SPAWN_BOX_MIN_BEHIND_M (50 m) south of its own
    // flag (team 1) or north of it (team 2), and within SPAWN_BOX_ACROSS_
    // FRACTION * L (0.25 L, +1 mm slack) of the flag's cross-axis position.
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
    double const dist_mm = std::hypot(team2->x_mm - team1->x_mm, team2->y_mm - team1->y_mm);
    double const across_mm = 0.25 * dist_mm + 1.0;
    constexpr double k_min_behind_mm = 50000.0;
    // dangerous_crossing_t2's flag stands sit in the tunnels at each base building's own centre,
    // off the pad boxes, while the spawn zones stay as authored -- a few metres of slack keeps
    // the contract's real intent (roughly behind, roughly aligned) while tolerating that small,
    // deliberate offset; still tight enough to catch a real
    // regression on any map.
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
            EXPECT_LE(std::abs(p.x_mm - own->x_mm), across_mm + k_margin_slack_mm);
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
    // The T2/T1 routes' 8 m native grid and the T:A route's 4 m native grid
    // both ship at --upsample 2 (Catmull-Rom-smoothed terrain) -- so a "_ta" map's final cell pitch
    // is
    // 2.0 m and every other classic map's is 4.0 m.
    std::string const& name = GetParam();
    bool const is_ta = name.size() >= 3 && name.compare(name.size() - 3, 3, "_ta") == 0;
    EXPECT_DOUBLE_EQ(map.cell_size_m, is_ta ? 2.0 : 4.0);
    // Not a tight bound (extents follow each mission's own area plus the
    // crop margin, never pinned exactly) -- just above the flag-to-flag
    // distance floor above, so the map is not degenerate. The smallest real
    // T2 mission measured here, riverdance_t2, is 840 x 1416 m.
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
    if (GetParam() != "arx_novena_ta") {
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

// dangerous_crossing_t2's bases: each base is the
// original 16m x 16m x 24m block volume, tunnelled 5m x 5m through it 2m below the top, running
// SIDE TO SIDE along the block's own local y -- modelled as four boxes (a bottom slab, a ceiling
// cap, and two walls flanking the opening), with the flag stand on the tunnel floor. Checks
// relations only (never the block's own pinned position/extents, which are retuned by
// hand): the opening exists, the stand sits above the slab and below the cap, inside the block's
// own footprint, and the opening's own walls run along local y rather than local x.
TEST(DangerousCrossingT2BasesTest, EachBaseIsFourBoxesWithASideToSideOpeningAndTheFlagOnItsFloor) {
    GameMap const map = loadMap(mapPath("dangerous_crossing_t2"));
    ASSERT_EQ(map.objectives.size(), 2u);
    double const flag_to_flag_mm = std::hypot(map.objectives[1].x_mm - map.objectives[0].x_mm,
                                              map.objectives[1].y_mm - map.objectives[0].y_mm);
    // Comfortably bigger than a base block's own footprint (its side walls sit roughly a
    // half-footprint off center) yet a small fraction of the base-to-base gap, so it can never
    // pull in the OTHER base or an unrelated structure (bridge deck, spawn pad).
    double const cluster_radius_mm = 0.1 * flag_to_flag_mm;

    for (MapObjective const& objective : map.objectives) {
        std::vector<StructurePrimitive const*> base_boxes;
        for (StructurePrimitive const& structure : map.structures) {
            if (structure.kind != StructureKind::k_box) continue;
            double const d_mm = std::hypot(structure.center_x_mm - objective.x_mm,
                                           structure.center_y_mm - objective.y_mm);
            if (d_mm <= cluster_radius_mm) base_boxes.push_back(&structure);
        }
        ASSERT_EQ(base_boxes.size(), 4u)
            << "team " << int{objective.team_id} << ": expected the four-box tunnelled base";

        std::vector<StructurePrimitive const*> spanning;  // contain the flag's own (x, y)
        std::vector<StructurePrimitive const*> flanking;  // do not
        for (StructurePrimitive const* box : base_boxes) {
            (boxFootprintContains(*box, objective.x_mm, objective.y_mm) ? spanning : flanking)
                .push_back(box);
        }
        ASSERT_EQ(spanning.size(), 2u) << "team " << int{objective.team_id}
                                       << ": expected the slab and cap to span the flag's own "
                                          "footprint";
        ASSERT_EQ(flanking.size(), 2u)
            << "team " << int{objective.team_id} << ": expected two walls flanking the opening";

        StructurePrimitive const* floor =
            spanning[0]->center_z_mm < spanning[1]->center_z_mm ? spanning[0] : spanning[1];
        StructurePrimitive const* ceiling = floor == spanning[0] ? spanning[1] : spanning[0];

        // The flag stand sits on the tunnel floor: seated on the slab's own top face, clear
        // above its own bottom, and clear below the ceiling cap's own underside -- a real
        // opening to stand in, not a sliver.
        EXPECT_NEAR(objective.z_mm, boxTopZ(*floor), 5.0)
            << "team " << int{objective.team_id} << ": the flag should be seated on the floor";
        EXPECT_LT(boxBottomZ(*floor), objective.z_mm);
        EXPECT_GT(boxBottomZ(*ceiling), objective.z_mm)
            << "team " << int{objective.team_id} << ": headroom below the ceiling cap";

        // Both the floor and the ceiling cap cover the flag's own horizontal position -- it
        // stands inside the block's own footprint, not off to one side of it.
        EXPECT_TRUE(boxFootprintContains(*floor, objective.x_mm, objective.y_mm));
        EXPECT_TRUE(boxFootprintContains(*ceiling, objective.x_mm, objective.y_mm));

        // The two flanking boxes are the tunnel's own side walls: their own vertical span
        // overlaps the gap between the floor's top and the ceiling's underside (the tunnel's own
        // height), they sit on OPPOSITE sides of the flag along the floor's own local x (one at
        // a positive offset, one negative), and both stay centered (near-zero local y offset) --
        // walling off local x while leaving local y clear, i.e. the opening runs SIDE TO SIDE
        // along local y, not front to back.
        double local_x_sign_sum = 0.0;
        for (StructurePrimitive const* wall : flanking) {
            EXPECT_TRUE(boxOverlapsZRange(*wall, boxTopZ(*floor), boxBottomZ(*ceiling)))
                << "team " << int{objective.team_id}
                << ": a flanking box should occupy the tunnel's own height band";
            LocalXY const local = toBoxLocal(*floor, wall->center_x_mm, wall->center_y_mm);
            EXPECT_LT(std::abs(local.y_mm), floor->half_y_mm * 0.1)
                << "team " << int{objective.team_id}
                << ": a flanking wall should stay centered along the block's own local y";
            EXPECT_GT(std::abs(local.x_mm), 0.0)
                << "team " << int{objective.team_id}
                << ": a flanking wall should sit off to one side along local x";
            local_x_sign_sum += local.x_mm > 0.0 ? 1.0 : -1.0;
        }
        EXPECT_EQ(local_x_sign_sum, 0.0) << "team " << int{objective.team_id}
                                         << ": the two flanking walls should sit on opposite "
                                            "sides";

        // Each wall box is `ground_relative`, independently sampling terrain height at its OWN
        // (x, y) -- team 1's steeper local slope can leave its two walls ~0.95 m below and
        // ~2.35 m above the base/roof's own frame if that is mishandled (team 2's own equivalent
        // slope error is ~50-60 mm, invisible). The tolerance below sits comfortably
        // above that known, accepted per-map terrain noise yet far below the ~1-2 m the actual
        // defect produced, so it holds both teams to the same relation without pinning either
        // wall's own baked number: level with each other, and reaching the full tunnel height
        // band (down to the slab's own top, up to the ceiling cap's own underside) with no
        // gross gap.
        constexpr double k_wall_frame_slack_mm = 200.0;
        EXPECT_NEAR(flanking[0]->center_z_mm, flanking[1]->center_z_mm, k_wall_frame_slack_mm)
            << "team " << int{objective.team_id}
            << ": the two flanking walls should bake level with each other";
        for (StructurePrimitive const* wall : flanking) {
            EXPECT_LE(boxBottomZ(*wall), boxTopZ(*floor) + k_wall_frame_slack_mm)
                << "team " << int{objective.team_id}
                << ": a flanking wall should reach down to the slab's own top, no gross gap";
            EXPECT_GE(boxTopZ(*wall), boxBottomZ(*ceiling) - k_wall_frame_slack_mm)
                << "team " << int{objective.team_id}
                << ": a flanking wall should reach up to the ceiling cap's own underside, no "
                   "gross gap";
        }

        // The opening persists along the run of local y (not just at the flag's own point): a
        // point offset from the block's own center along local y, still well inside the
        // floor/ceiling's own footprint, stays clear of both flanking walls.
        double const probe_local_y_mm = floor->half_y_mm * 0.7;
        double const cos_yaw = std::cos(floor->yaw_rad);
        double const sin_yaw = std::sin(floor->yaw_rad);
        double const probe_x_mm = floor->center_x_mm - probe_local_y_mm * sin_yaw;
        double const probe_y_mm = floor->center_y_mm + probe_local_y_mm * cos_yaw;
        ASSERT_TRUE(boxFootprintContains(*floor, probe_x_mm, probe_y_mm))
            << "test setup: the probe point should stay inside the block's own footprint";
        for (StructurePrimitive const* wall : flanking) {
            EXPECT_FALSE(boxFootprintContains(*wall, probe_x_mm, probe_y_mm))
                << "team " << int{objective.team_id}
                << ": the opening should still be clear further along local y";
        }
    }
}

// dangerous_crossing_t2's flagstand base (the lowest box under each flag) is a tapered box whose
// top face is 0.9 x its bottom extent along both local axes -- a relation, not its baked size.
TEST(DangerousCrossingT2BasesTest, EachFlagstandBaseTapersToNineTenthsAtTheTop) {
    GameMap const map = loadMap(mapPath("dangerous_crossing_t2"));
    ASSERT_EQ(map.objectives.size(), 2u);
    for (MapObjective const& objective : map.objectives) {
        StructurePrimitive const* base = nullptr;
        for (StructurePrimitive const& structure : map.structures) {
            if (structure.kind != StructureKind::k_box) continue;
            if (!boxFootprintContains(structure, objective.x_mm, objective.y_mm)) continue;
            if (base == nullptr || structure.center_z_mm < base->center_z_mm) base = &structure;
        }
        ASSERT_NE(base, nullptr) << "team " << int{objective.team_id} << ": no base box";
        EXPECT_TRUE(boxIsTapered(*base)) << "team " << int{objective.team_id};
        BoxSectionMm const bottom = boxSectionAt(*base, -base->half_z_mm);
        BoxSectionMm const top = boxSectionAt(*base, base->half_z_mm);
        EXPECT_NEAR(top.max_x_mm - top.min_x_mm, 0.9 * (bottom.max_x_mm - bottom.min_x_mm), 1.0)
            << "team " << int{objective.team_id};
        EXPECT_NEAR(top.max_y_mm - top.min_y_mm, 0.9 * (bottom.max_y_mm - bottom.min_y_mm), 1.0)
            << "team " << int{objective.team_id};
    }
}

INSTANTIATE_TEST_SUITE_P(ClassicMaps, ClassicMapsTest,
                         ::testing::Values("katabatic_t2", "dangerous_crossing_t2", "raindance_t2",
                                           "riverdance_t2", "raindance_t1", "dangerous_crossing_t1",
                                           "katabatic_ta", "raindance_ta", "dangerous_crossing_ta",
                                           "arx_novena_ta", "drydock_ta"),
                         [](::testing::TestParamInfo<std::string> const& info) {
                             return info.param;
                         });

}  // namespace
}  // namespace unbound
