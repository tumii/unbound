// The baked maps/tutorial.fpsmap checked against the numbers
// PLAN-improve-first-half-of-tutorial's Design section documents: the ten course structures, the
// undulating terrain profile (masked flat over the structures and the tuned ski/kicker/cliff
// chain), each phase's section-spawn surface height (physics/tutorial_course.hpp's
// sectionSpawnXmm/sectionSpawnZmm), the valley floor, and the five course deployables' resting
// height. Unlike cave_map_test.cc's from-scratch rebuild, this queries the baked map directly
// against the plan's own documented numbers -- the terrain profile is fully specified in the
// plan's prose, so there is nothing to independently reconstruct.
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

// shore_platform itself (center 117000, 0, -13000, half 67000, 40000, 27000 -- see
// HasExactlyTheTenStructuresTheTableNames): looked up by shape rather than index, so a reorder
// of the manifest's structure list never breaks this.
StructurePrimitive const& shorePlatform() {
    for (StructurePrimitive const& s : tutorialMap().structures) {
        if (s.kind == StructureKind::k_box && std::abs(s.center_x_mm - 117000.0) < 1.0 &&
            std::abs(s.half_z_mm - 27000.0) < 1.0) {
            return s;
        }
    }
    ADD_FAILURE() << "shore_platform not found in the baked map";
    static StructurePrimitive const k_missing;
    return k_missing;
}

// -- Terrain profile knots on the masked (flat) spans: within 2 mm on the slice y = 0 ----------

TEST(TutorialMapTest, ProfileKnotsOnMaskedSpansSampleWithinTwoMillimeters) {
    struct Knot {
        double x_mm;
        double z_mm;
    };
    std::vector<Knot> const knots = {
        {-164000.0, 20000.0},  // the step's apron -- masked flat
        {-70000.0, 18000.0},   // the building's ground
        {-18000.0, 18000.0},   // the structure ramp's foot / the terrain ramp's top
        {6000.0, 6000.0},      // the terrain ramp's foot / the kicker's base
        {14000.0, 10000.0},    // the natural kicker's lip
        {22000.0, -36000.0},   // the cliff's foot
        {50000.0, -36000.0},   // the valley floor, flat to the platform face
    };
    for (Knot const& k : knots) {
        EXPECT_NEAR(layer0HeightMm(k.x_mm), k.z_mm, 2.0) << "x=" << k.x_mm;
    }
}

// -- The undulating (unmasked) plateau/bowl knots: within 500 mm (amplitude 0.5 m) -------------

TEST(TutorialMapTest, PlateauAndBowlKnotsSampleWithinFiveHundredMillimeters) {
    struct Knot {
        double x_mm;
        double z_mm;
    };
    std::vector<Knot> const knots = {
        {-150000.0, 20000.0},
        {-120000.0, 12000.0},
        {-90000.0, 12000.0},
    };
    for (Knot const& k : knots) {
        EXPECT_NEAR(layer0HeightMm(k.x_mm), k.z_mm, 500.0) << "x=" << k.x_mm;
    }
}

// x = -180 m: outside the step's masked apron (so undulation applies), but
// sin(2*pi*(-180)/24) == 0 exactly, so the point lands on the pure plateau height regardless.
TEST(TutorialMapTest, XMinus180IsExactlyThePlateauHeight) {
    EXPECT_NEAR(layer0HeightMm(-180000.0), 20000.0, 2.0);
}

TEST(TutorialMapTest, ValleyFloorAtXThirtyIsWithinFiveHundredMillimeters) {
    EXPECT_NEAR(layer0HeightMm(30000.0), -36000.0, 500.0);
}

TEST(TutorialMapTest, UndulationExistsOffTheSliceButNotOnTheMaskedSpans) {
    EXPECT_GT(std::abs(layer0HeightMm(-100000.0, 0.0) - layer0HeightMm(-100000.0, 12000.0)), 100.0);
    // x = 0 sits on the terrain ramp, inside the [-72, 22] masked span (BOWL_EXIT_Z_M 18 at
    // x -18 interpolating to RAMP_END_Z_M 6 at x 6): off-slice (y != 0) must equal the same
    // on-slice value, since mask(x) == 0 there zeroes the whole cos(y) term.
    EXPECT_NEAR(layer0HeightMm(0.0, 0.0), 9000.0, 2.0);
    EXPECT_NEAR(layer0HeightMm(0.0, 12000.0), 9000.0, 2.0);
}

// -- Structures: exactly the plan's ten -------------------------------------------------------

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

TEST(TutorialMapTest, HasExactlyTheTenStructuresTheTableNames) {
    GameMap const& map = tutorialMap();
    EXPECT_EQ(map.structures.size(), 10u);

    std::vector<ExpectedStructure> const expected = {
        {StructureKind::k_box, -164000, 0, 20400, 1000, 40000, 400},          // step
        {StructureKind::k_box, -40000, 0, 20000, 10000, 40000, 4000},         // building
        {StructureKind::k_wedge, -24000, 0, 21000, 6000, 40000, 3000, M_PI},  // building_ramp
        {StructureKind::k_box, 50000, 0, 12000, 4000, 40000, 2000},           // ledge
        {StructureKind::k_box, 117000, 0, -13000, 67000, 40000, 27000},       // shore_platform
        {StructureKind::k_box, 84000, 0, 17200, 16000, 40000, 1000},          // corridor_roof
        {StructureKind::k_box, 67000, 0, 42100, 1000, 40000, 23900},          // tunnel_wall
        {StructureKind::k_box, 99000, 0, 39100, 1000, 40000, 20900},          // corridor_barrier
        {StructureKind::k_box, 140000, 0, 35000, 40000, 40000, 1000},         // arena_roof
        {StructureKind::k_box, 182000, 0, 24000, 2000, 40000, 10000},         // arena_wall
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

// -- sectionSpawnXmm/sectionSpawnZmm agree with the baked map -----------------------------------

TEST(TutorialMapTest, SectionSpawnSurfacesMatchTheAcceptanceCriteria) {
    struct Expected {
        double x_mm;
        double surface_mm;
        double tol_mm;
    };
    std::vector<Expected> const cases = {
        {-190000.0, 20000.0, 500.0},  // k_name..k_step: undulating plateau
        {-150000.0, 20000.0, 500.0},  // k_ski, k_bowl_exit: still on the plateau
        {-70000.0, 18000.0, 2.0},     // k_building: masked building ground
        {-40000.0, 24000.0, 2.0},     // k_gap: the building's roof (24 m)
    };
    for (Expected const& c : cases) {
        double const surface_mm =
            spawnSurfaceHeight(tutorialMap(), c.x_mm * mm, 0.0 * mm).numerical_value_in(mm);
        EXPECT_NEAR(surface_mm, c.surface_mm, c.tol_mm) << "x=" << c.x_mm;
    }
    // k_fire..k_lessons spawn on the shore_platform's own top (14 m, masked flat) -- nothing
    // else covers x 58 m from above, so spawnSurfaceHeight's own "highest surface" resolution
    // already lands there (unlike k_boss..k_done at x 106 m, under the arena roof, which is
    // exactly why sectionSpawnZmm exists instead of resolving through the map at all there).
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

// k_name..k_bowl_exit and k_building sit on the undulating/masked terrain layer itself: the
// header's own value must equal what the map's layer 0 actually reports there.
TEST(TutorialMapTest, SectionSpawnZmmOnTheTerrainClassMatchesLayerZeroWithinUndulation) {
    for (tutorial::Phase const p :
         {tutorial::Phase::k_name, tutorial::Phase::k_move, tutorial::Phase::k_jump,
          tutorial::Phase::k_step, tutorial::Phase::k_ski, tutorial::Phase::k_bowl_exit,
          tutorial::Phase::k_building}) {
        double const x_mm = tutorial::sectionSpawnXmm(p);
        EXPECT_NEAR(tutorial::sectionSpawnZmm(p), layer0HeightMm(x_mm), 500.0)
            << "phase " << static_cast<int>(p);
    }
}

// k_gap and k_fire..k_done sit on a structure's own top face (the building roof / the shore
// platform), never on the terrain layer -- the header's z, minus a hair, must fall INSIDE some
// structure's solid volume at that (x, y).
TEST(TutorialMapTest, SectionSpawnZmmOnTheStructureClassSitsOnAStructuresTopFace) {
    GameMap const& map = tutorialMap();
    for (tutorial::Phase const p :
         {tutorial::Phase::k_gap, tutorial::Phase::k_fire, tutorial::Phase::k_blocks,
          tutorial::Phase::k_shielded, tutorial::Phase::k_switch, tutorial::Phase::k_lessons,
          tutorial::Phase::k_boss, tutorial::Phase::k_view_3d, tutorial::Phase::k_view_third,
          tutorial::Phase::k_view_first, tutorial::Phase::k_done}) {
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

// -- courseDeployables all rest on the 14 m shore_platform top ----------------------------------

TEST(TutorialMapTest, CourseDeployablesBottomFacesSitOnTheFourteenMetreShorePlatformTop) {
    std::array<DeployableState, 5> const deployables = tutorial::courseDeployables();
    StructurePrimitive const& platform = shorePlatform();
    for (DeployableState const& d : deployables) {
        double const x_mm = static_cast<double>(toMillimeters(d.center.x));
        double const bottom_mm = static_cast<double>(toMillimeters(d.center.z)) -
                                 static_cast<double>(toMillimeters(d.half_extents.z));
        EXPECT_NEAR(bottom_mm, 14000.0, 1.0) << "x=" << x_mm;
        // shore_platform's own top -- the terrain layer stays buried at -36 m under it (the
        // design's own "x >= 50 stays -36 (under structures)"), and three of the five (x 74/78/
        // 82 km) additionally sit under the corridor roof, so neither layer 0 nor
        // spawnSurfaceHeight's own "highest surface wins" resolves the right one here: checked
        // directly against the platform's own solid volume instead (surface inclusive, just
        // below/above its top face).
        EXPECT_TRUE(structureContainsPoint(platform, Vec3<double>{x_mm, 0.0, bottom_mm - 10.0}))
            << "x=" << x_mm;
        EXPECT_FALSE(structureContainsPoint(platform, Vec3<double>{x_mm, 0.0, bottom_mm + 10.0}))
            << "x=" << x_mm;
    }
}

}  // namespace
}  // namespace unbound
