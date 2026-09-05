// The baked maps/tutorial.fpsmap checked against the numbers PLAN-tutorial-map's Design section
// documents: the terrain profile knots, the seven course structures (the map actually bakes two
// more the plan's structures table does not name -- shore_wall, and fix round 2's valley_roof --
// this only pins the count and the seven documented ones, per the plan's own acceptance criterion
// wording), each phase's section-spawn surface height (physics/tutorial_course.hpp's
// sectionSpawnXmm), the valley floor, and the five course deployables' resting height. Unlike
// cave_map_test.cc's from-scratch rebuild, this queries the baked map directly against the plan's
// own documented numbers -- the terrain profile is fully specified in the plan's prose, so there
// is nothing to independently reconstruct.
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/tutorial_course.hpp"
#include "src/unbound/world/map_data.hpp"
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

// -- Terrain profile knots (PLAN-tutorial-map Design section, metres -> mm) -------------------

// The shore rise the coder retuned per the plan's own allowance ("the four knobs the gap tests
// below may force the coder to retune"): the baked map's valley floor stays flat to x 48 m (not
// the draft's 50 m) and reaches the 14 m shore by x 50 m (not 54 m) -- a steeper, shorter rise --
// which physics/tutorial_course.hpp's own k_valley_x_max_mm (50000) already mirrors. Every other
// knot below matches the plan's Design section exactly.
TEST(TutorialMapTest, ProfileKnotsSampleWithinOneMillimeterOnLayerZero) {
    struct Knot {
        double x_mm;
        double z_mm;
    };
    std::vector<Knot> const knots = {
        {-160000.0, 20000.0},  // x <= -150: flat 20 m
        {-150000.0, 20000.0}, {-120000.0, 12000.0}, {-90000.0, 12000.0}, {-70000.0, 18000.0},
        {-32000.0, 18000.0},  {-30000.0, 24000.0},  {-24000.0, 24000.0}, {6000.0, 6000.0},
        {16000.0, 6000.0},    {18000.0, 0.0},       {48000.0, 0.0},      {50000.0, 14000.0},
        {60000.0, 14000.0},  // x >= 50 (retuned): flat 14 m
    };
    for (Knot const& k : knots) {
        EXPECT_NEAR(layer0HeightMm(k.x_mm), k.z_mm, 1.0) << "x=" << k.x_mm;
    }
}

TEST(TutorialMapTest, ValleyFloorIsZeroAtXThirtyMetres) {
    EXPECT_NEAR(layer0HeightMm(30000.0), 0.0, 1.0);
}

// -- Structures: exactly the plan's seven, plus the coder's shore_wall (count 8) --------------

struct ExpectedStructure {
    StructureKind kind;
    double cx_mm, cy_mm, cz_mm;
    double hx_mm, hy_mm, hz_mm;
};

bool matches(StructurePrimitive const& s, ExpectedStructure const& e) {
    constexpr double k_tol_mm = 1.0;
    return s.kind == e.kind && std::abs(s.center_x_mm - e.cx_mm) < k_tol_mm &&
           std::abs(s.center_y_mm - e.cy_mm) < k_tol_mm &&
           std::abs(s.center_z_mm - e.cz_mm) < k_tol_mm &&
           std::abs(s.half_x_mm - e.hx_mm) < k_tol_mm &&
           std::abs(s.half_y_mm - e.hy_mm) < k_tol_mm && std::abs(s.half_z_mm - e.hz_mm) < k_tol_mm;
}

// PLAN-tutorial-map fix round 2 (developer decision, "raise the shore"): nine, not eight -- a
// wall tall enough to block the ground-effect-boosted straight-up jet peak (~32.4 m) by itself
// also blocks the legitimate kicker+ski+jet crossing (itself only ~22 m up by the time it
// reaches the wall), so the fix is a second, separate structure (valley_roof): a low ceiling
// only over the valley's own jet-height acceptance test point, clear of the crossing's flight
// path everywhere else in the valley.
TEST(TutorialMapTest, HasNineStructuresIncludingTheSevenThePlanNames) {
    GameMap const& map = tutorialMap();
    EXPECT_EQ(map.structures.size(), 9u);

    std::vector<ExpectedStructure> const expected = {
        {StructureKind::k_box, -164000, 0, 20400, 1000, 40000, 400},   // step
        {StructureKind::k_box, -40000, 0, 21000, 10000, 40000, 3000},  // building
        {StructureKind::k_wedge, 10000, 0, 8000, 4000, 40000, 2000},   // kicker
        {StructureKind::k_box, 84000, 0, 17200, 16000, 40000, 1000},   // corridor roof
        {StructureKind::k_box, 99000, 0, 39100, 1000, 40000, 20900},   // corridor barrier
        {StructureKind::k_box, 140000, 0, 35000, 40000, 40000, 1000},  // arena roof
        {StructureKind::k_box, 182000, 0, 24000, 2000, 40000, 10000},  // arena wall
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

// -- sectionSpawnXmm stands on the expected surface (acceptance criteria) ---------------------

TEST(TutorialMapTest, SectionSpawnSurfacesMatchTheAcceptanceCriteria) {
    GameMap const& map = tutorialMap();
    struct Expected {
        double x_mm;
        double surface_mm;
    };
    std::vector<Expected> const cases = {
        {-190000.0, 20000.0},  // k_move..k_step: flat 20 m
        {-150000.0, 20000.0},  // k_ski, k_bowl_exit: still on the 20 m plateau
        {-70000.0, 18000.0},   // k_building: 18 m plateau before the wall
        {-40000.0, 24000.0},   // k_gap: the building's roof (24 m)
        {58000.0, 14000.0},    // k_fire..k_lessons: far shore
    };
    for (Expected const& c : cases) {
        double const surface_mm =
            spawnSurfaceHeight(map, c.x_mm * mm, 0.0 * mm).numerical_value_in(mm);
        EXPECT_NEAR(surface_mm, c.surface_mm, 1.0) << "x=" << c.x_mm;
    }
    // k_boss..k_done spawn at x 106 m sits UNDER the arena roof (top z 36 m, x 100..180 m); per
    // spawnSurfaceHeight's own contract ("the highest surface always wins... a spot under a roof
    // cannot be spawned on"), calling it there resolves to the roof's top, not the arena floor --
    // so the arena FLOOR height at that x (what the boss/ego actually stand on) is checked
    // against layer 0 directly instead.
    EXPECT_NEAR(layer0HeightMm(106000.0), 14000.0, 1.0);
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

// -- courseDeployables all rest on the 14 m shore -------------------------------------------

TEST(TutorialMapTest, CourseDeployablesBottomFacesSitOnTheFourteenMetreShore) {
    std::array<DeployableState, 5> const deployables = tutorial::courseDeployables();
    for (DeployableState const& d : deployables) {
        double const x_mm = static_cast<double>(toMillimeters(d.center.x));
        double const bottom_mm = static_cast<double>(toMillimeters(d.center.z)) -
                                 static_cast<double>(toMillimeters(d.half_extents.z));
        double const ground_mm = layer0HeightMm(x_mm);
        EXPECT_NEAR(bottom_mm, 14000.0, 1.0) << "x=" << x_mm;
        EXPECT_NEAR(bottom_mm, ground_mm, 1.0) << "x=" << x_mm;
    }
}

}  // namespace
}  // namespace unbound
