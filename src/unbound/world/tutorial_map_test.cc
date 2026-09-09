// The baked maps/tutorial.fpsmap checked against the numbers
// PLAN-tutorial-playtest-findings finding 7's overhaul and the follow-up rolling-hills pass
// (gen_tutorial.py) document: the two-scale undulating terrain profile (applied everywhere -- no
// flat spans anywhere, full amplitude/wavelength (3 m over 80/60 m) except a reduced ripple
// (0.5 m over 24 m, the original small amplitude) kept across the ramp/kicker/cliff chain the
// ski/jet physics invariants are tuned against), the deep valley floor, and the five course
// deployables' resting height. Unlike cave_map_test.cc's from-scratch rebuild, this queries the
// baked map directly against the plan's own documented numbers -- the terrain profile is fully
// specified in gen_tutorial.py's own knots, there is nothing to independently reconstruct.
//
// Most of the ten course structures are checked by BEHAVIOUR, never by exact centre/half extent
// (developer correction 2026-09-07, after a hand-edit to the step's own height moved its half_z
// without moving anything else -- pinning raw geometry makes every future retune a broken test):
// that a step, a house and the shore bank exist, in that order along x, each seating its own base
// below the terrain under it with its top poking above it (no light under any of them); that a
// ledge and the wider shore plate exist between the house and the bank/beyond it, the ledge
// floating clear of the terrain by a wide margin (the deliberate overhang) and the plate's own
// top face at the course's own named shore height; and that wall-shaped structures exist east of
// the bank, resting on the plate. The shore bank itself (PLAN-tutorial-key-setup, replacing the
// old two-pylon shore: a single solid box under shore_plate's own footprint, closing the valley
// into a pit) IS pinned by centre/half extent, since its numbers are the plan's own documented
// contract, and a dedicated test walks its footprint to confirm no gap remains for a player to
// fall through east of x = 56 000.
#include <algorithm>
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

// -- Structures: behaviour, never raw centre/half extent -----------------------------------------

double topZmm(StructurePrimitive const& s) { return s.center_z_mm + s.half_z_mm; }
double bottomZmm(StructurePrimitive const& s) { return s.center_z_mm - s.half_z_mm; }

// A structure "seats" on the terrain layer when its own solid volume straddles the ground
// directly under its centre (y = 0, the course line): base below ground, top above -- exactly
// what "no light under it" and "visibly standing proud of the ground" mean, without naming any
// raw centre/half value.
bool restsOnTerrain(StructurePrimitive const& s) {
    double const ground_mm = layer0HeightMm(s.center_x_mm);
    return bottomZmm(s) < ground_mm && topZmm(s) > ground_mm;
}

// The structures that seat their own base on the terrain layer -- the step, the house and the
// shore bank -- sorted west to east. The ledge is a deliberate overhang and the room/arena walls
// and roofs rest on the shore plate, not the terrain, so neither belongs here.
std::vector<StructurePrimitive> terrainSeatedStructuresByX() {
    std::vector<StructurePrimitive> seated;
    for (StructurePrimitive const& s : tutorialMap().structures) {
        if (s.kind == StructureKind::k_box && restsOnTerrain(s)) seated.push_back(s);
    }
    std::sort(seated.begin(), seated.end(),
              [](StructurePrimitive const& a, StructurePrimitive const& b) {
                  return a.center_x_mm < b.center_x_mm;
              });
    return seated;
}

// The floating (non-terrain-seated) structures whose own top face sits at the course's named
// shore height (tutorial::sectionSpawnZmm at Phase::k_fire..k_lessons) -- the ledge and the wider
// shore plate -- sorted by half_x_mm ascending (the ledge is by far the narrower of the two).
std::vector<StructurePrimitive> shoreHeightPlatformsByHalfXAscending() {
    double const shore_top_mm = tutorial::sectionSpawnZmm(tutorial::Phase::k_fire);
    std::vector<StructurePrimitive> platforms;
    for (StructurePrimitive const& s : tutorialMap().structures) {
        if (s.kind == StructureKind::k_box && !restsOnTerrain(s) &&
            std::abs(topZmm(s) - shore_top_mm) < 1.0) {
            platforms.push_back(s);
        }
    }
    std::sort(platforms.begin(), platforms.end(),
              [](StructurePrimitive const& a, StructurePrimitive const& b) {
                  return a.half_x_mm < b.half_x_mm;
              });
    return platforms;
}

// The floating structures taller than they are wide (half_z_mm > half_x_mm) -- the room/arena
// walls, as opposed to the roofs and plates (wider than tall) -- sorted west to east.
std::vector<StructurePrimitive> wallShapedStructuresByX() {
    std::vector<StructurePrimitive> walls;
    for (StructurePrimitive const& s : tutorialMap().structures) {
        if (s.kind == StructureKind::k_box && !restsOnTerrain(s) && s.half_z_mm > s.half_x_mm) {
            walls.push_back(s);
        }
    }
    std::sort(walls.begin(), walls.end(),
              [](StructurePrimitive const& a, StructurePrimitive const& b) {
                  return a.center_x_mm < b.center_x_mm;
              });
    return walls;
}

TEST(TutorialMapTest, HasExactlyTenBoxStructures) {
    GameMap const& map = tutorialMap();
    EXPECT_EQ(map.structures.size(), 10u);
    for (StructurePrimitive const& s : map.structures) {
        EXPECT_EQ(s.kind, StructureKind::k_box);
    }
}

// (b) Step, house and the shore bank exist in course order (west to east) and each seats its own
// base below the terrain under its footprint with its top above it -- no light under any of
// them, sampled across each structure's own x footprint along the course line.
TEST(TutorialMapTest, StepHouseAndShoreBankSeatOnTheTerrainInCourseOrderWithNoGapUnderneath) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 3u) << "expected the step, the house and the shore bank to seat "
                                    "their own base on the terrain layer";
    EXPECT_LT(seated[0].center_x_mm, seated[1].center_x_mm) << "step before house";
    EXPECT_LT(seated[1].center_x_mm, seated[2].center_x_mm) << "house before the shore bank";
    for (StructurePrimitive const& s : seated) {
        for (double const frac : {-1.0, -0.5, 0.0, 0.5, 1.0}) {
            double const x_mm = s.center_x_mm + frac * s.half_x_mm;
            double const ground_mm = layer0HeightMm(x_mm);
            EXPECT_LT(bottomZmm(s), ground_mm)
                << "gap under the structure at centre x=" << s.center_x_mm << ", sample x=" << x_mm;
            EXPECT_GT(topZmm(s), ground_mm)
                << "structure buried at centre x=" << s.center_x_mm << ", sample x=" << x_mm;
        }
    }
}

// The shore bank's own centre/half extent, pinned directly against PLAN-tutorial-key-setup's
// Numbers table: the same footprint as shore_plate (x 54..184 km, y +-40 m), z from
// TERRAIN_SEAT_MARGIN_M below VALLEY_FLOOR_Z_M up to SHORE_PLATE_OVERLAP_M into the plate.
TEST(TutorialMapTest, ShoreBankExtentsMatchThePlanNumbers) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 3u);
    StructurePrimitive const& bank = seated[2];
    EXPECT_EQ(bank.kind, StructureKind::k_box);
    EXPECT_NEAR(bank.center_x_mm, 119000.0, 1.0);
    EXPECT_NEAR(bank.center_y_mm, 0.0, 1.0);
    EXPECT_NEAR(bank.half_x_mm, 65000.0, 1.0);
    EXPECT_NEAR(bank.half_y_mm, 40000.0, 1.0);
    EXPECT_NEAR(bottomZmm(bank), -44500.0, 1.0);
    EXPECT_NEAR(topZmm(bank), 10500.0, 1.0);
}

// (c) The ledge sits between the house and the shore bank and overhangs the terrain by a wide
// margin (a deliberate floating platform, not seated on the ground beneath it).
TEST(TutorialMapTest, LedgeSitsBetweenTheHouseAndTheShoreBankAndOverhangsTheTerrain) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 3u);
    std::vector<StructurePrimitive> const platforms = shoreHeightPlatformsByHalfXAscending();
    ASSERT_EQ(platforms.size(), 2u) << "expected exactly the ledge and the shore plate at the "
                                       "course's named shore height";
    StructurePrimitive const& ledge = platforms[0];
    EXPECT_GT(ledge.center_x_mm, seated[1].center_x_mm) << "ledge is not east of the house";
    EXPECT_LT(ledge.center_x_mm, seated[2].center_x_mm) << "ledge is not west of the shore bank";
    double const gap_mm = bottomZmm(ledge) - layer0HeightMm(ledge.center_x_mm);
    EXPECT_GT(gap_mm, 20000.0) << "ledge does not overhang the terrain beneath it";
}

// (d) The shore plate's own top face is exactly the course's named shore height, and it sits over
// exactly the bank's own footprint (the two share one x-span by design -- see the Numbers table).
TEST(TutorialMapTest, ShorePlateTopIsTheNamedShoreHeightAndSharesTheBanksFootprint) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 3u);
    std::vector<StructurePrimitive> const platforms = shoreHeightPlatformsByHalfXAscending();
    ASSERT_EQ(platforms.size(), 2u);
    StructurePrimitive const& plate = platforms[1];
    StructurePrimitive const& bank = seated[2];
    EXPECT_NEAR(topZmm(plate), tutorial::sectionSpawnZmm(tutorial::Phase::k_fire), 1.0);
    EXPECT_NEAR(plate.center_x_mm - plate.half_x_mm, bank.center_x_mm - bank.half_x_mm, 1.0)
        << "plate's west edge does not match the bank's";
    EXPECT_NEAR(plate.center_x_mm + plate.half_x_mm, bank.center_x_mm + bank.half_x_mm, 1.0)
        << "plate's east edge does not match the bank's";
}

// The bank's own top face used to be split across two narrower pylons that sat exactly coplanar
// with the shore plate's underside -- a z-fighting join (coordinator follow-up). The single bank
// now extends at least half a metre up into the plate's solid volume instead.
TEST(TutorialMapTest, ShoreBankOverlapsTheShorePlateByAtLeastHalfAMetre) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 3u);
    std::vector<StructurePrimitive> const platforms = shoreHeightPlatformsByHalfXAscending();
    ASSERT_EQ(platforms.size(), 2u);
    StructurePrimitive const& plate = platforms[1];
    StructurePrimitive const& bank = seated[2];
    EXPECT_GE(topZmm(bank) - bottomZmm(plate), 500.0 - 1.0)
        << "the bank does not overlap the shore plate by >= 0.5 m";
}

// Wall-shaped structures (the room/arena walls) exist east of the shore bank and the shore plate,
// each resting its own base on the plate's top face rather than the terrain.
TEST(TutorialMapTest, WallsExistEastOfTheShoreBankRestingOnTheShorePlate) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 3u);
    std::vector<StructurePrimitive> const platforms = shoreHeightPlatformsByHalfXAscending();
    ASSERT_EQ(platforms.size(), 2u);
    StructurePrimitive const& plate = platforms[1];
    std::vector<StructurePrimitive> const walls = wallShapedStructuresByX();
    ASSERT_FALSE(walls.empty()) << "no wall-shaped structures found";
    StructurePrimitive const& easternmost_wall = walls.back();
    EXPECT_GT(easternmost_wall.center_x_mm, seated[2].center_x_mm)
        << "no wall east of the shore bank";
    EXPECT_NEAR(bottomZmm(easternmost_wall), topZmm(plate), 1.0)
        << "the easternmost wall does not rest its base on the shore plate";
}

// PLAN-tutorial-key-setup: the shore bank + plate together must leave no gap a player can fall
// through anywhere along the shore -- for every x in the bank's own span [56 000, 184 000] (just
// past the k_gap task's own trigger, through the far edge) some structure covers every sampled z
// from the valley floor up to just under the plate's top, so the only walkable surface east of
// the ledge is the plate itself.
TEST(TutorialMapTest, TheShoreBankAndPlateLeaveNoGapFromTheGapTaskThroughTheFarEdge) {
    GameMap const& map = tutorialMap();
    std::vector<double> const xs_mm = {56000.0, 60000.0, 100000.0, 119000.0, 150000.0, 184000.0};
    std::vector<double> const zs_mm = {-41000.0, -30000.0, -10000.0, 0.0, 9000.0, 13900.0};
    for (double const x_mm : xs_mm) {
        for (double const z_mm : zs_mm) {
            bool inside_some_structure = false;
            for (StructurePrimitive const& s : map.structures) {
                if (structureContainsPoint(s, Vec3<double>{x_mm, 0.0, z_mm})) {
                    inside_some_structure = true;
                    break;
                }
            }
            EXPECT_TRUE(inside_some_structure)
                << "x=" << x_mm << " z=" << z_mm << " is a gap -- covered by no structure";
        }
    }
}

// PLAN-tutorial-key-setup: the valley west of the bank is a closed pit -- its own floor, just
// west of the bank's west face (x = 54 000), is NOT inside any structure (still open, walkable
// valley), so the wall genuinely starts exactly there and nowhere earlier.
TEST(TutorialMapTest, TheValleyStaysOpenJustWestOfTheShoreBanksWestFace) {
    GameMap const& map = tutorialMap();
    double const x_mm = 52000.0;
    double const z_mm = layer0HeightMm(x_mm) + 500.0;
    bool inside_some_structure = false;
    for (StructurePrimitive const& s : map.structures) {
        if (structureContainsPoint(s, Vec3<double>{x_mm, 0.0, z_mm})) {
            inside_some_structure = true;
            break;
        }
    }
    EXPECT_FALSE(inside_some_structure)
        << "the valley floor just west of the shore bank is unexpectedly solid";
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
    std::vector<StructurePrimitive> const platforms = shoreHeightPlatformsByHalfXAscending();
    ASSERT_EQ(platforms.size(), 2u);
    StructurePrimitive const& plate = platforms[1];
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
