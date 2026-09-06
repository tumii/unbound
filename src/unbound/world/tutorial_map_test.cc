// The baked maps/tutorial.fpsmap checked against the numbers
// PLAN-tutorial-playtest-findings finding 7's overhaul and the follow-up rolling-hills pass
// (gen_tutorial.py) document: the eleven course structures, the two-scale undulating terrain
// profile (applied everywhere -- no flat spans anywhere, full amplitude/wavelength (3 m over
// 80/60 m) except a reduced ripple (0.5 m over 24 m, the original small amplitude) kept across
// the ramp/kicker/cliff chain the ski/jet physics invariants are tuned against), the deep valley
// floor, and the five course deployables' resting height. Unlike cave_map_test.cc's from-scratch
// rebuild, this queries the baked map directly against the plan's own documented numbers -- the
// terrain profile is fully specified in gen_tutorial.py's own knots, there is nothing to
// independently reconstruct.
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/tutorial_course.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {
namespace {

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/tutorial.fpsmap");
    return k_map;
}

double layer0HeightMm(double x_mm, double y_mm = 0.0) {
    return layerSurfaceAt(tutorialMap(), 0, x_mm * mm, y_mm * mm).height_mm.numerical_value_in(mm);
}

// shore_plate itself (center 119000, 0, 12000, half 65000, 40000, 2000) -- looked up by shape
// rather than index, so a reorder of the manifest's structure list never breaks this.
StructurePrimitive const& shorePlate() {
    for (StructurePrimitive const& s : tutorialMap().structures) {
        if (s.kind == StructureKind::k_box && std::abs(s.center_x_mm - 119000.0) < 1.0 &&
            std::abs(s.half_x_mm - 65000.0) < 1.0) {
            return s;
        }
    }
    ADD_FAILURE() << "shore_plate not found in the baked map";
    static StructurePrimitive const k_missing;
    return k_missing;
}

// -- Terrain profile knots: full-amplitude knots (outside the ramp/kicker/cliff chain) are
// checked within +-3100 mm (the two-scale undulation's full amplitude is exactly 3000 mm, bounded
// by the sin*cos product); the chain's own knots keep the old, reduced +-500 mm band.

TEST(TutorialMapTest, ProfileKnotsSampleWithinTheirUndulationBand) {
    struct Knot {
        double x_mm;
        double z_mm;
        double tol_mm;
    };
    std::vector<Knot> const knots = {
        {-164000.0, 20000.0, 3100.0},  // the step's apron
        {-150000.0, 20000.0, 3100.0},  // the plateau
        {-120000.0, 12000.0, 3100.0},  // the bowl floor
        {-90000.0, 12000.0, 3100.0},   // the bowl's east wall
        {-70000.0, 18000.0, 3100.0},   // the house's ground
        {-18000.0, 18000.0, 500.0},    // the terrain ramp's top
        {6000.0, 6000.0, 500.0},       // the terrain ramp's foot / the kicker's base
        {14000.0, 10000.0, 500.0},     // the natural kicker's lip
        {22000.0, -41000.0, 500.0},    // the cliff's foot
        {50000.0, -41000.0, 500.0},    // the valley floor, flat to the ledge's face
    };
    for (Knot const& k : knots) {
        EXPECT_NEAR(layer0HeightMm(k.x_mm), k.z_mm, k.tol_mm) << "x=" << k.x_mm;
    }
}

TEST(TutorialMapTest, ValleyFloorIsMoreThanFiftyMetresBelowTheKickerLip) {
    double const lip_mm = layer0HeightMm(14000.0);
    double const valley_mm = layer0HeightMm(30000.0);
    EXPECT_GT(lip_mm - valley_mm, 50000.0) << "lip=" << lip_mm << " valley=" << valley_mm;
}

TEST(TutorialMapTest, UndulationVariesOffTheSliceEverywhereNowNoMaskedSpans) {
    EXPECT_GT(std::abs(layer0HeightMm(-100000.0, 0.0) - layer0HeightMm(-100000.0, 12000.0)), 100.0);
    // x = 3000 sits on the terrain ramp -- unlike the old masked design, this is no longer flat:
    // off-slice (y != 0) must now differ from the on-slice value here too.
    EXPECT_GT(std::abs(layer0HeightMm(3000.0, 0.0) - layer0HeightMm(3000.0, 12000.0)), 100.0);
}

// -- Structures: exactly the plan's eleven ------------------------------------------------------

struct ExpectedStructure {
    StructureKind kind;
    double cx_mm, cy_mm, cz_mm;
    double hx_mm, hy_mm, hz_mm;
    double yaw_rad = 0.0;
};

bool matches(StructurePrimitive const& s, ExpectedStructure const& e) {
    constexpr double k_tol_mm = 1.0;
    constexpr double k_tol_rad = 0.01;
    return s.kind == e.kind && std::abs(s.center_x_mm - e.cx_mm) < k_tol_mm &&
           std::abs(s.center_y_mm - e.cy_mm) < k_tol_mm &&
           std::abs(s.center_z_mm - e.cz_mm) < k_tol_mm &&
           std::abs(s.half_x_mm - e.hx_mm) < k_tol_mm &&
           std::abs(s.half_y_mm - e.hy_mm) < k_tol_mm &&
           std::abs(s.half_z_mm - e.hz_mm) < k_tol_mm &&
           std::abs(s.yaw_rad - e.yaw_rad) < k_tol_rad;
}

TEST(TutorialMapTest, HasExactlyTheElevenStructuresTheTableNames) {
    GameMap const& map = tutorialMap();
    EXPECT_EQ(map.structures.size(), 11u);

    std::vector<ExpectedStructure> const expected = {
        // step, house and the two shore wall pylons are the structures that actually rest their
        // own base on the terrain layer (the ledge is a deliberate overhang; the room walls/
        // roofs/arena wall rest on shore_plate) -- their centre/half now differ from the plan's
        // original numbers because gen_tutorial.py's TERRAIN_SEAT_MARGIN_M sinks each one's base
        // (top face unchanged) below the full-amplitude hills' worst-case dip; the pylons'
        // SHORE_PLATE_OVERLAP_M additionally raises the top 0.5 m into the shore plate.
        {StructureKind::k_box, -164000, 0, 18650, 1000, 40000, 2150},   // step
        {StructureKind::k_box, -40000, 0, 19250, 10000, 40000, 4750},   // house
        {StructureKind::k_box, 50000, 0, 12000, 4000, 40000, 2000},     // ledge
        {StructureKind::k_box, 100000, 0, -17000, 4000, 40000, 27500},  // shore_wall_near
        {StructureKind::k_box, 176000, 0, -17000, 4000, 40000, 27500},  // shore_wall_far
        {StructureKind::k_box, 119000, 0, 12000, 65000, 40000, 2000},   // shore_plate
        {StructureKind::k_box, 84000, 0, 17200, 16000, 40000, 1000},    // corridor_roof
        {StructureKind::k_box, 67000, 0, 42100, 1000, 40000, 23900},    // tunnel_wall
        {StructureKind::k_box, 99000, 0, 39100, 1000, 40000, 20900},    // corridor_barrier
        {StructureKind::k_box, 140000, 0, 35000, 40000, 40000, 1000},   // arena_roof
        {StructureKind::k_box, 182000, 0, 24000, 2000, 40000, 10000},   // arena_wall
    };
    for (ExpectedStructure const& e : expected) {
        bool found = false;
        for (StructurePrimitive const& s : map.structures) {
            if (matches(s, e)) {
                found = true;
                break;
            }
        }
        EXPECT_TRUE(found) << "no structure matching centre (" << e.cx_mm << ", " << e.cy_mm << ", "
                           << e.cz_mm << ")";
    }
}

// The shore plate overhangs both wall pylons: neither pylon's own x-span reaches either edge of
// the plate it holds up.
TEST(TutorialMapTest, ShorePlateOverhangsBothWallPylons) {
    StructurePrimitive const& plate = shorePlate();
    double const plate_min_x = plate.center_x_mm - plate.half_x_mm;
    double const plate_max_x = plate.center_x_mm + plate.half_x_mm;
    EXPECT_LT(plate_min_x, 100000.0 - 4000.0) << "plate does not overhang the near pylon";
    EXPECT_GT(plate_max_x, 176000.0 + 4000.0) << "plate does not overhang the far pylon";
}

// shore_wall_near/far by centre x (100000/176000, half_x 4000) -- the two tall wall pylons.
StructurePrimitive const& wallPylon(double center_x_mm) {
    for (StructurePrimitive const& s : tutorialMap().structures) {
        if (s.kind == StructureKind::k_box && std::abs(s.center_x_mm - center_x_mm) < 1.0 &&
            std::abs(s.half_x_mm - 4000.0) < 1.0) {
            return s;
        }
    }
    ADD_FAILURE() << "wall pylon at x=" << center_x_mm << " not found in the baked map";
    static StructurePrimitive const k_missing;
    return k_missing;
}

// The pylons' own top face used to sit exactly coplanar with the shore plate's underside (both
// at 10 m) -- a z-fighting join (coordinator follow-up). Both now extend at least half a metre
// up into the plate's solid volume instead.
TEST(TutorialMapTest, WallPylonsOverlapTheShorePlateByAtLeastHalfAMetre) {
    StructurePrimitive const& plate = shorePlate();
    double const plate_bottom_mm = plate.center_z_mm - plate.half_z_mm;
    for (double const cx_mm : {100000.0, 176000.0}) {
        StructurePrimitive const& pylon = wallPylon(cx_mm);
        double const pylon_top_mm = pylon.center_z_mm + pylon.half_z_mm;
        EXPECT_GE(pylon_top_mm - plate_bottom_mm, 500.0 - 1.0)
            << "pylon at x=" << cx_mm << " does not overlap the shore plate by >= 0.5 m";
    }
}

// -- sectionSpawnXmm/sectionSpawnZmm agree with the baked map -----------------------------------

TEST(TutorialMapTest, SectionSpawnSurfacesMatchTheAcceptanceCriteria) {
    struct Expected {
        double x_mm;
        double surface_mm;
        double tol_mm;
    };
    std::vector<Expected> const cases = {
        {-190000.0, 20000.0, 3100.0},  // k_name..k_step: full-amplitude rolling plateau
        {-150000.0, 20000.0, 3100.0},  // k_ski, k_bowl_exit: still on the plateau
        {-70000.0, 18000.0, 3100.0},   // k_building: the house's ground
        {-40000.0, 24000.0, 2.0},      // k_gap: the house's roof (24 m)
    };
    for (Expected const& c : cases) {
        double const surface_mm =
            spawnSurfaceHeight(tutorialMap(), c.x_mm * mm, 0.0 * mm).numerical_value_in(mm);
        EXPECT_NEAR(surface_mm, c.surface_mm, c.tol_mm) << "x=" << c.x_mm;
    }
    // k_fire..k_lessons spawn on the shore_plate's own top (14 m) -- nothing else covers x 58 m
    // from above, so spawnSurfaceHeight's own "highest surface" resolution already lands there
    // (unlike k_boss..k_done at x 106 m, under the arena roof, which is exactly why
    // sectionSpawnZmm exists instead of resolving through the map at all there).
    EXPECT_NEAR(spawnSurfaceHeight(tutorialMap(), 58000.0 * mm, 0.0 * mm).numerical_value_in(mm),
                14000.0, 2.0);
}

TEST(TutorialMapTest, EverySectionSpawnXFromTheHeaderStandsOnAFiniteSurface) {
    GameMap const& map = tutorialMap();
    for (int p = 0; p <= static_cast<int>(tutorial::Phase::k_done); ++p) {
        double const x_mm = tutorial::sectionSpawnXmm(static_cast<tutorial::Phase>(p));
        double const surface_mm =
            spawnSurfaceHeight(map, x_mm * mm, 0.0 * mm).numerical_value_in(mm);
        EXPECT_TRUE(std::isfinite(surface_mm)) << "phase " << p << " x=" << x_mm;
    }
}

// -- sectionSpawnZmm pinned against the baked map, per the plan's own test-contract grouping ----

// k_name..k_bowl_exit and k_building sit on the undulating terrain layer itself: the header's own
// value must equal what the map's layer 0 actually reports there, within the undulation band.
TEST(TutorialMapTest, SectionSpawnZmmOnTheTerrainClassMatchesLayerZeroWithinUndulation) {
    for (tutorial::Phase const p :
         {tutorial::Phase::k_name, tutorial::Phase::k_move, tutorial::Phase::k_jump,
          tutorial::Phase::k_step, tutorial::Phase::k_ski, tutorial::Phase::k_bowl_exit,
          tutorial::Phase::k_building}) {
        double const x_mm = tutorial::sectionSpawnXmm(p);
        EXPECT_NEAR(tutorial::sectionSpawnZmm(p), layer0HeightMm(x_mm), 3100.0)
            << "phase " << static_cast<int>(p);
    }
}

// k_gap and k_fire..k_done sit on a structure's own top face (the house roof / the shore plate),
// never on the terrain layer -- the header's z, minus a hair, must fall INSIDE some structure's
// solid volume at that (x, y).
TEST(TutorialMapTest, SectionSpawnZmmOnTheStructureClassSitsOnAStructuresTopFace) {
    GameMap const& map = tutorialMap();
    for (tutorial::Phase const p :
         {tutorial::Phase::k_gap, tutorial::Phase::k_fire, tutorial::Phase::k_blocks,
          tutorial::Phase::k_room, tutorial::Phase::k_shielded, tutorial::Phase::k_disc,
          tutorial::Phase::k_grenades, tutorial::Phase::k_lessons, tutorial::Phase::k_boss,
          tutorial::Phase::k_view_3d, tutorial::Phase::k_view_third, tutorial::Phase::k_view_first,
          tutorial::Phase::k_done}) {
        double const x_mm = tutorial::sectionSpawnXmm(p);
        double const z_mm = tutorial::sectionSpawnZmm(p);
        bool inside_some_structure = false;
        for (StructurePrimitive const& s : map.structures) {
            if (structureContainsPoint(s, Vec3<double>{x_mm, 0.0, z_mm - 1.0})) {
                inside_some_structure = true;
                break;
            }
        }
        EXPECT_TRUE(inside_some_structure)
            << "phase " << static_cast<int>(p) << " x=" << x_mm << " z=" << z_mm
            << " is not the top face of any structure";
    }
}

// k_boss..k_done sit under the arena roof: sectionSpawnZmm exists precisely because
// spawnSurfaceHeight's own "highest surface wins" rule would otherwise resolve to the ROOF's top
// there instead of the arena floor -- so the header's value must stay strictly below it.
TEST(TutorialMapTest, SectionSpawnZmmStaysBelowSpawnSurfaceHeightFromKBossOnTheRoofCase) {
    GameMap const& map = tutorialMap();
    for (tutorial::Phase const p :
         {tutorial::Phase::k_boss, tutorial::Phase::k_view_3d, tutorial::Phase::k_view_third,
          tutorial::Phase::k_view_first, tutorial::Phase::k_done}) {
        double const x_mm = tutorial::sectionSpawnXmm(p);
        double const section_z_mm = tutorial::sectionSpawnZmm(p);
        double const highest_surface_mm =
            spawnSurfaceHeight(map, x_mm * mm, 0.0 * mm).numerical_value_in(mm);
        EXPECT_LT(section_z_mm, highest_surface_mm)
            << "phase " << static_cast<int>(p) << ": sectionSpawnZmm did not stay under the roof";
    }
}

// -- courseDeployables all rest on the fourteen-metre shore_plate top ---------------------------

TEST(TutorialMapTest, CourseDeployablesBottomFacesSitOnTheFourteenMetreShorePlateTop) {
    std::array<DeployableState, 5> const deployables = tutorial::courseDeployables();
    StructurePrimitive const& plate = shorePlate();
    for (DeployableState const& d : deployables) {
        double const x_mm = static_cast<double>(toMillimeters(d.center.x));
        double const bottom_mm = static_cast<double>(toMillimeters(d.center.z)) -
                                 static_cast<double>(toMillimeters(d.half_extents.z));
        EXPECT_NEAR(bottom_mm, 14000.0, 1.0) << "x=" << x_mm;
        // shore_plate's own top -- the terrain layer stays buried at the deep valley floor under
        // it, and three of the five (x 74/78/82 km) additionally sit under the corridor roof, so
        // neither layer 0 nor spawnSurfaceHeight's own "highest surface wins" resolves the right
        // one here: checked directly against the plate's own solid volume instead (surface
        // inclusive, just below/above its top face).
        EXPECT_TRUE(structureContainsPoint(plate, Vec3<double>{x_mm, 0.0, bottom_mm - 10.0}))
            << "x=" << x_mm;
        EXPECT_FALSE(structureContainsPoint(plate, Vec3<double>{x_mm, 0.0, bottom_mm + 10.0}))
            << "x=" << x_mm;
    }
}

}  // namespace
}  // namespace unbound
