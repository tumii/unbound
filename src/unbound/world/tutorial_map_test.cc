// The baked maps/tutorial.fpsmap checked against the numbers PLAN-tutorial-3d-parcours documents
// for the 2D half of the course (the parcours' own track terrain and structures are covered
// separately, once gen_tutorial.py grows them): the two-scale undulating terrain profile (applied
// everywhere -- no flat spans anywhere, full amplitude/wavelength (3 m over 80/60 m) except a
// reduced ripple (0.5 m over 24 m) kept across the retuned, longer/steeper ramp/kicker/cliff chain
// the ski/jet physics invariants are tuned against), the deep valley floor, and the five course
// deployables' resting height. Unlike cave_map_test.cc's from-scratch rebuild, this queries the
// baked map directly against the plan's own documented numbers -- the terrain profile is fully
// specified in gen_tutorial.py's own knots, there is nothing to independently reconstruct.
//
// Most of the fifteen 2D-half structures are checked by BEHAVIOUR, never by exact centre/half
// extent (developer correction 2026-09-07, after a hand-edit to the step's own height moved its
// half_z without moving anything else -- pinning raw geometry makes every future retune a broken
// test): that a step, a house, the shore bank and the arena bank exist, in that order along x,
// each seating its own base below the terrain under it with its top poking above it (no light
// under any of them); that a ledge and the wider shore plate exist between the house and the
// bank/beyond it, the ledge floating clear of the terrain by a wide margin (the deliberate
// overhang) and the plate's own top face at the course's own named shore height; and that
// wall-shaped structures exist east of the bank, resting on a plate at that same height. The
// shore bank itself IS pinned by centre/half extent, since its numbers are the plan's own
// documented contract, and a dedicated test walks its footprint to confirm no gap remains for a
// player to fall through east of x = 68 000 (phaseAdvanceXMm(k_gap)).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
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
        {-26000.0, 18000.0, 600.0},    // the terrain ramp's top
        {6000.0, -2000.0, 600.0},      // the terrain ramp's foot / the kicker's base
        {16000.0, 3000.0, 600.0},      // the natural kicker's lip
        {24000.0, -49000.0, 600.0},    // the cliff's foot
        {66000.0, -49000.0, 600.0},    // the valley floor, flat to the ledge's face
    };
    for (Knot const& k : knots) {
        EXPECT_NEAR(layer0HeightMm(k.x_mm), k.z_mm, k.tol_mm) << "x=" << k.x_mm;
    }
}

TEST(TutorialMapTest, ValleyFloorIsMoreThanFiftyMetresBelowTheKickerLip) {
    double const lip_mm = layer0HeightMm(16000.0);
    double const valley_mm = layer0HeightMm(40000.0);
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

// The structures that seat their own base on the terrain layer -- the step, the house, the shore
// bank and the arena bank -- sorted west to east. The ledge is a deliberate overhang and the
// room/arena walls and roofs rest on a plate, not the terrain, so neither belongs here.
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

// The floating (non-terrain-seated) structures WEST OF THE ARENA (x < 168 000) whose own top face
// sits at the course's named shore height (tutorial::sectionSpawnZmm at Phase::k_fire..k_lessons)
// -- the ledge and the wider shore plate -- sorted by half_x_mm ascending (the ledge is by far the
// narrower of the two). The arena has its own, wider plate at the same top height (the exit
// apron's join), so the x bound keeps this to the shore's own pair.
std::vector<StructurePrimitive> shorePlatformsByHalfXAscending() {
    double const shore_top_mm = tutorial::sectionSpawn(tutorial::Phase::k_fire).z_mm;
    std::vector<StructurePrimitive> platforms;
    for (StructurePrimitive const& s : tutorialMap().structures) {
        if (s.kind == StructureKind::k_box && !restsOnTerrain(s) && s.center_x_mm < 168000.0 &&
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

// 25 structures total: 15 base boxes (the 2D-half table above) + dash_wall + 5 grind_wall_<i>
// boxes (21 boxes) + 4 pipe_<i> arcs.
TEST(TutorialMapTest, HasTwentyFiveStructuresTwentyOneBoxesFourArcs) {
    GameMap const& map = tutorialMap();
    EXPECT_EQ(map.structures.size(), 25u);
    std::size_t box_count = 0;
    std::size_t arc_count = 0;
    for (StructurePrimitive const& s : map.structures) {
        if (s.kind == StructureKind::k_box) ++box_count;
        if (s.kind == StructureKind::k_arc) ++arc_count;
    }
    EXPECT_EQ(box_count, 21u);
    EXPECT_EQ(arc_count, 4u);
}

// The last ten structures in placement order are the parcours' own: dash_wall, the five
// grind_wall_<i> boxes and the four pipe_<i> arcs (gen_tutorial.py appends parcoursStructures()
// after the fifteen 2D-half structures, and the map compiler preserves manifest order).
std::vector<StructurePrimitive> parcoursStructuresInPlacementOrder() {
    GameMap const& map = tutorialMap();
    return {map.structures.begin() + 15, map.structures.end()};
}

// The terrain at the arena plate's own north edge (the exit apron, (250 m, 62 m)) is within 1 m
// of the plate's own top (7 m), so the parcours' first station opens with a step, not a fall.
TEST(TutorialMapTest, TerrainAtTheExitApronMatchesTheArenaPlatesTop) {
    EXPECT_NEAR(layer0HeightMm(250000.0, 62000.0), 7000.0, 1000.0);
}

// bowlRise raises the ground at least 10 m at 100 m off the arc: sampled 100 m inside the 220 m
// radius at theta = 45 deg (comfortably inside the map, far from the 2D course and the exit
// apron), against the corridor's own centreline at the same theta (bowlRise == 0 there), so the
// difference isolates bowlRise's own contribution from the track knot and undulation.
TEST(TutorialMapTest, BowlRiseRaisesTheGroundAtLeastTenMetresOneHundredMetresOffTheArc) {
    double const on_corridor_mm = layer0HeightMm(185563.0, 155563.0);
    double const hundred_m_inward_mm = layer0HeightMm(114853.0, 84853.0);
    EXPECT_GE(hundred_m_inward_mm - on_corridor_mm, 10000.0);
}

// Retune pass (developer decision 2026-09-12): the track's own knot heights, sampled along the
// corridor centreline at the arc coordinate theta. At theta = 74/99/162 deg (inside a station's
// own flat span -- grind, pipe, beacon -- stationFlatWeight is 0, so trackRoller_m contributes
// nothing) the baked height matches trackKnot_z_m within 1 m; at theta = 40/125 deg (rollers on,
// well clear of every station) it stays within +-7.1 m (the roller's own combined amplitude, 5 m +
// 2 m, plus a metre of slack for the grid/PNG quantisation). TRACK_KNOTS mirrored from
// maps/tutorial_source/gen_tutorial.py.
TEST(TutorialMapTest, TrackKnotHeightsMatchAlongTheCorridorCentreline) {
    struct Knot {
        double theta_deg;
        double z_m;
    };
    std::vector<Knot> const knots = {
        {0.0, 7.0},    {20.0, 7.0},    {32.0, -2.0}, {55.0, -2.0},  {85.0, -6.0},
        {110.0, -8.0}, {135.0, -32.0}, {162.0, 4.0}, {180.0, 20.0},
    };
    auto track_knot_zmm = [&knots](double theta_deg) {
        if (theta_deg <= knots.front().theta_deg) return knots.front().z_m * 1000.0;
        if (theta_deg >= knots.back().theta_deg) return knots.back().z_m * 1000.0;
        for (std::size_t i = 0; i + 1 < knots.size(); ++i) {
            if (knots[i].theta_deg <= theta_deg && theta_deg <= knots[i + 1].theta_deg) {
                double const t = (theta_deg - knots[i].theta_deg) /
                                 (knots[i + 1].theta_deg - knots[i].theta_deg);
                return (knots[i].z_m + t * (knots[i + 1].z_m - knots[i].z_m)) * 1000.0;
            }
        }
        return knots.back().z_m * 1000.0;
    };
    struct Case {
        double theta_deg;
        double tol_mm;
    };
    std::vector<Case> const cases = {
        {74.0, 1000.0}, {99.0, 1000.0}, {162.0, 1000.0}, {40.0, 7100.0}, {125.0, 7100.0},
    };
    double const track_radius_m = 220.0;
    double const track_center_x_m = 30.0;
    for (Case const& c : cases) {
        double const theta_rad = c.theta_deg * std::numbers::pi_v<double> / 180.0;
        double const x_mm = (track_center_x_m + track_radius_m * std::cos(theta_rad)) * 1000.0;
        double const y_mm = track_radius_m * std::sin(theta_rad) * 1000.0;
        EXPECT_NEAR(layer0HeightMm(x_mm, y_mm), track_knot_zmm(c.theta_deg), c.tol_mm)
            << "theta=" << c.theta_deg;
    }
}

// The dash wall and the five grind walls each seat their own base at least TERRAIN_SEAT_MARGIN_M
// (3.5 m, less a hair for rounding) below the local (blended) terrain at their own centre. The
// four pipes are the deliberate exception (the plan's own placement rule): their ride floor
// (centre - radius) rests AT the local terrain, checked separately below.
TEST(TutorialMapTest, TheDashWallAndGrindWallsSeatAtLeastThreeMetresBelowLocalTerrain) {
    for (StructurePrimitive const& s : parcoursStructuresInPlacementOrder()) {
        if (s.kind != StructureKind::k_box) continue;
        double const ground_mm = layer0HeightMm(s.center_x_mm, s.center_y_mm);
        EXPECT_LE(bottomZmm(s), ground_mm - 3000.0 + 1.0)
            << "structure at x=" << s.center_x_mm << " y=" << s.center_y_mm;
    }
}

// The four pipes' own ride floor (centre - radius) rests within a metre of the local terrain --
// the plan's own placement rule ("the pipe floor rests on the ground").
TEST(TutorialMapTest, EveryPipesRideFloorRestsOnLocalTerrain) {
    for (StructurePrimitive const& s : parcoursStructuresInPlacementOrder()) {
        if (s.kind != StructureKind::k_arc) continue;
        double const ground_mm = layer0HeightMm(s.center_x_mm, s.center_y_mm);
        EXPECT_NEAR(s.center_z_mm - s.radius_mm, ground_mm, 1000.0)
            << "pipe at x=" << s.center_x_mm << " y=" << s.center_y_mm;
    }
}

// (b) Step, house, the shore bank and the arena bank exist in course order (west to east) and
// each seats its own base below the terrain under its footprint with its top above it -- no light
// under any of them, sampled across each structure's own x footprint along the course line.
TEST(TutorialMapTest, StepHouseAndBothBanksSeatOnTheTerrainInCourseOrderWithNoGapUnderneath) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 4u) << "expected the step, the house, the shore bank and the arena "
                                    "bank to seat their own base on the terrain layer";
    for (std::size_t i = 1; i < seated.size(); ++i) {
        EXPECT_LT(seated[i - 1].center_x_mm, seated[i].center_x_mm) << "not sorted west to east";
    }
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

// The shore bank's own centre/half extent, pinned directly against the plan's own Numbers table:
// the same footprint as shore_plate (x 66..168 m, y +-40 m), z from TERRAIN_SEAT_MARGIN_M below
// VALLEY_FLOOR_Z_M up to SHORE_PLATE_OVERLAP_M into the plate.
TEST(TutorialMapTest, ShoreBankExtentsMatchThePlanNumbers) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 4u);
    StructurePrimitive const& bank = seated[2];
    EXPECT_EQ(bank.kind, StructureKind::k_box);
    EXPECT_NEAR(bank.center_x_mm, 117000.0, 1.0);
    EXPECT_NEAR(bank.center_y_mm, 0.0, 1.0);
    EXPECT_NEAR(bank.half_x_mm, 51000.0, 1.0);
    EXPECT_NEAR(bank.half_y_mm, 40000.0, 1.0);
    EXPECT_NEAR(bottomZmm(bank), -52500.0, 1.0);
    EXPECT_NEAR(topZmm(bank), 3500.0, 1.0);
}

// The arena bank's own centre/half extent: the same z relation as the shore bank, but widened
// north (center_y 11000, half_y 51000 -> y -40..+62 m) so the parcours' exit apron joins it flush.
TEST(TutorialMapTest, ArenaBankExtendsNorthForTheExitApron) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 4u);
    StructurePrimitive const& bank = seated[3];
    EXPECT_NEAR(bank.center_y_mm, 11000.0, 1.0);
    EXPECT_NEAR(bank.half_y_mm, 51000.0, 1.0);
    EXPECT_NEAR(bottomZmm(bank), -52500.0, 1.0);
    EXPECT_NEAR(topZmm(bank), 3500.0, 1.0);
    EXPECT_GT(bank.center_y_mm + bank.half_y_mm, 60000.0) << "does not reach the exit apron";
}

// (c) The ledge sits between the house and the shore bank and overhangs the terrain by a wide
// margin (a deliberate floating platform, not seated on the ground beneath it).
TEST(TutorialMapTest, LedgeSitsBetweenTheHouseAndTheShoreBankAndOverhangsTheTerrain) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 4u);
    std::vector<StructurePrimitive> const platforms = shorePlatformsByHalfXAscending();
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
    ASSERT_EQ(seated.size(), 4u);
    std::vector<StructurePrimitive> const platforms = shorePlatformsByHalfXAscending();
    ASSERT_EQ(platforms.size(), 2u);
    StructurePrimitive const& plate = platforms[1];
    StructurePrimitive const& bank = seated[2];
    EXPECT_NEAR(topZmm(plate), tutorial::sectionSpawn(tutorial::Phase::k_fire).z_mm, 1.0);
    EXPECT_NEAR(plate.center_x_mm - plate.half_x_mm, bank.center_x_mm - bank.half_x_mm, 1.0)
        << "plate's west edge does not match the bank's";
    EXPECT_NEAR(plate.center_x_mm + plate.half_x_mm, bank.center_x_mm + bank.half_x_mm, 1.0)
        << "plate's east edge does not match the bank's";
}

// The bank's own top face extends at least half a metre up into the plate's solid volume, so
// there is no coplanar z-fighting join between the two.
TEST(TutorialMapTest, ShoreBankOverlapsTheShorePlateByAtLeastHalfAMetre) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 4u);
    std::vector<StructurePrimitive> const platforms = shorePlatformsByHalfXAscending();
    ASSERT_EQ(platforms.size(), 2u);
    StructurePrimitive const& plate = platforms[1];
    StructurePrimitive const& bank = seated[2];
    EXPECT_GE(topZmm(bank) - bottomZmm(plate), 500.0 - 1.0)
        << "the bank does not overlap the shore plate by >= 0.5 m";
}

// Wall-shaped structures (the room/arena walls) exist east of the shore bank, each resting its
// own base on a plate at the course's named shore height rather than the terrain.
TEST(TutorialMapTest, WallsExistEastOfTheShoreBankRestingOnAPlateAtShoreHeight) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 4u);
    std::vector<StructurePrimitive> const platforms = shorePlatformsByHalfXAscending();
    ASSERT_EQ(platforms.size(), 2u);
    StructurePrimitive const& plate = platforms[1];
    std::vector<StructurePrimitive> const walls = wallShapedStructuresByX();
    ASSERT_FALSE(walls.empty()) << "no wall-shaped structures found";
    StructurePrimitive const& easternmost_wall = walls.back();
    EXPECT_GT(easternmost_wall.center_x_mm, seated[2].center_x_mm)
        << "no wall east of the shore bank";
    EXPECT_NEAR(bottomZmm(easternmost_wall), topZmm(plate), 1.0)
        << "the easternmost wall does not rest its base on a plate at shore height";
}

// The shore bank + plate together must leave no gap a player can fall through anywhere along the
// shore -- for every x in the bank's own span [68 000, 168 000] (just past the k_gap task's own
// trigger, through the far edge) some structure covers every sampled z from the valley floor up
// to just under the plate's top, so the only walkable surface east of the ledge is the plate
// itself.
TEST(TutorialMapTest, TheShoreBankAndPlateLeaveNoGapFromTheGapTaskThroughTheFarEdge) {
    GameMap const& map = tutorialMap();
    std::vector<double> const xs_mm = {68000.0, 72000.0, 100000.0, 117000.0, 150000.0, 168000.0};
    std::vector<double> const zs_mm = {-49000.0, -35000.0, -20000.0, -5000.0, 3000.0, 6900.0};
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

// The valley west of the bank is a closed pit -- its own floor, just west of the bank's west face
// (x = 66 000), is NOT inside any structure (still open, walkable valley), so the wall genuinely
// starts exactly there and nowhere earlier.
TEST(TutorialMapTest, TheValleyStaysOpenJustWestOfTheShoreBanksWestFace) {
    GameMap const& map = tutorialMap();
    double const x_mm = 64000.0;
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

// -- The map's own frame: 271 x 241 cells of 2 m (PLAN-tutorial-3d-parcours's Design section 1) -
// an engineering-fixed frame (220 m arc radius + shoulder needs y <= 240 m; the arena's east wall
// at 256 m needs x <= 270 m), not a retuning target the "Retune pass" allowance touches.

TEST(TutorialMapTest, MapGridIsTwoSeventyOneByTwoFortyOneCellsOfTwoMetres) {
    GameMap const& map = tutorialMap();
    ASSERT_FALSE(map.layers.empty());
    EXPECT_EQ(map.layers[0].grid_width, 271u);
    EXPECT_EQ(map.layers[0].grid_height, 241u);
    EXPECT_DOUBLE_EQ(map.cell_size_m, 2.0);
}

// -- The arena's own plate shares the arena bank's footprint at the shore's own top height -------

TEST(TutorialMapTest, ArenaPlateSharesTheArenaBanksFootprintAtTheShoreHeight) {
    std::vector<StructurePrimitive> const seated = terrainSeatedStructuresByX();
    ASSERT_EQ(seated.size(), 4u);
    StructurePrimitive const& arena_bank = seated[3];
    double const shore_top_mm = tutorial::sectionSpawn(tutorial::Phase::k_fire).z_mm;

    StructurePrimitive const* arena_plate = nullptr;
    for (StructurePrimitive const& s : tutorialMap().structures) {
        if (s.kind == StructureKind::k_box && !restsOnTerrain(s) && s.center_x_mm >= 168000.0 &&
            std::abs(topZmm(s) - shore_top_mm) < 1.0) {
            arena_plate = &s;
        }
    }
    ASSERT_NE(arena_plate, nullptr)
        << "no floating plate at the shore's own top height east of the shore bank";
    EXPECT_NEAR(arena_plate->center_y_mm, arena_bank.center_y_mm, 1.0);
    EXPECT_NEAR(arena_plate->half_y_mm, arena_bank.half_y_mm, 1.0);
    EXPECT_NEAR(arena_plate->center_x_mm - arena_plate->half_x_mm,
                arena_bank.center_x_mm - arena_bank.half_x_mm, 1.0)
        << "arena_plate's west edge does not match arena_bank's";
    EXPECT_NEAR(arena_plate->center_x_mm + arena_plate->half_x_mm,
                arena_bank.center_x_mm + arena_bank.half_x_mm, 1.0)
        << "arena_plate's east edge does not match arena_bank's";
}

// -- The two doorway lintels: a narrow floating structure at each doorway, exactly 2.2 m of
// headroom above the shore plate's own top (the plan's own structure table: lintel_a/lintel_b
// bottom 9.2 m, plate top 7 m) -------------------------------------------------------------------

TEST(TutorialMapTest, TheTwoLintelsLeaveExactlyTwoPointTwoMetresOfHeadroomOverThePlate) {
    double const shore_top_mm = tutorial::sectionSpawn(tutorial::Phase::k_fire).z_mm;
    std::vector<StructurePrimitive> lintels;
    for (StructurePrimitive const& s : tutorialMap().structures) {
        if (s.kind == StructureKind::k_box && !restsOnTerrain(s) && std::abs(s.center_y_mm) < 1.0 &&
            s.half_x_mm < 2000.0 && s.half_z_mm < 2000.0 && s.center_x_mm > 76000.0 &&
            s.center_x_mm < 168000.0) {
            lintels.push_back(s);
        }
    }
    ASSERT_EQ(lintels.size(), 2u) << "expected exactly the two doorway lintels";
    std::sort(lintels.begin(), lintels.end(),
              [](StructurePrimitive const& a, StructurePrimitive const& b) {
                  return a.center_x_mm < b.center_x_mm;
              });
    EXPECT_LT(lintels[0].center_x_mm, lintels[1].center_x_mm);
    for (StructurePrimitive const& lintel : lintels) {
        EXPECT_NEAR(bottomZmm(lintel) - shore_top_mm, 2200.0, 50.0)
            << "lintel at x=" << lintel.center_x_mm;
    }
}

// -- room1_ceiling leaves exactly 0.2 m over a placed block (courseDeployables()'s own doc: "0.2 m
// under room1_ceiling's own bottom face") --------------------------------------------------------

TEST(TutorialMapTest, Room1CeilingLeavesTwoTenthsOfAMetreOverAPlacedBlock) {
    std::array<DeployableState, 5> const deployables = tutorial::courseDeployables();
    DeployableState const& block = deployables[0];
    double const block_x_mm = static_cast<double>(toMillimeters(block.center.x));
    double const block_top_mm = static_cast<double>(toMillimeters(block.center.z)) +
                                static_cast<double>(toMillimeters(block.half_extents.z));

    StructurePrimitive const* ceiling = nullptr;
    for (StructurePrimitive const& s : tutorialMap().structures) {
        if (s.kind != StructureKind::k_box || restsOnTerrain(s)) continue;
        if (block_x_mm < s.center_x_mm - s.half_x_mm || block_x_mm > s.center_x_mm + s.half_x_mm) {
            continue;
        }
        if (bottomZmm(s) <= block_top_mm) continue;
        if (ceiling == nullptr || bottomZmm(s) < bottomZmm(*ceiling)) ceiling = &s;
    }
    ASSERT_NE(ceiling, nullptr) << "no ceiling found directly above the first block";
    EXPECT_NEAR(bottomZmm(*ceiling) - block_top_mm, 200.0, 20.0);
}

// -- Every checkpointForPhase centre's stated "terrain + n" matches the baked map within 1 m -----

TEST(TutorialMapTest, CheckpointForPhaseCentresMatchTheBakedTerrainPlusTheirDocumentedOffset) {
    struct Case {
        tutorial::Phase phase;
        double offset_mm;
    };
    std::vector<Case> const cases = {
        {tutorial::Phase::k_p_leave, 8000.0},   {tutorial::Phase::k_p_ski, 8000.0},
        {tutorial::Phase::k_p_dash, 8000.0},    {tutorial::Phase::k_p_grind, 8000.0},
        {tutorial::Phase::k_p_pipe, 8000.0},    {tutorial::Phase::k_p_speed, 8000.0},
        {tutorial::Phase::k_p_height, 14000.0}, {tutorial::Phase::k_p_exit, 8000.0},
    };
    for (Case const& c : cases) {
        tutorial::CourseCheckpoint const box = *tutorial::checkpointForPhase(c.phase);
        double const terrain_mm = layer0HeightMm(box.center.x_mm, box.center.y_mm);
        EXPECT_NEAR(box.center.z_mm - c.offset_mm, terrain_mm, 1000.0)
            << "phase " << static_cast<int>(c.phase);
    }
}

// -- Every parcours station's sectionSpawn resolves through spawnSurfaceHeight to a surface close
// to the local ground, never to a distant overhang: k_p_leave sits under no roof at all
// (arena_roof's own y extent stops at 40 m, this spawn is at y = 50 m) so its highest surface is
// arena_plate's own top (the shore height, within a metre); k_p_ski/k_p_dash/k_p_speed/
// k_p_height/k_p_exit sit on bare terrain, matching the raw layer 0 height closely.
// k_p_grind/k_p_pipe spawn at the PREVIOUS station's own checkpoint (sectionSpawn's own doc),
// which sits directly over the dash wall / a grind wall respectively -- there the highest surface
// legitimately IS that wall's own (wide, flat, non-overhanging) top, so the tolerance is widened
// enough to accept standing on it (up to ~14 m above bare terrain) while still catching a genuine
// roof trap (the base/arena roofs sit 20+ m above the floor they cover). ------------------------

TEST(TutorialMapTest,
     EveryParcoursStationsSectionSpawnResolvesCloseToTheLocalGroundNeverADistantRoof) {
    GameMap const& map = tutorialMap();
    tutorial::CoursePoint const leave_spawn = tutorial::sectionSpawn(tutorial::Phase::k_p_leave);
    double const shore_top_mm = tutorial::sectionSpawn(tutorial::Phase::k_fire).z_mm;
    double const leave_surface_mm =
        spawnSurfaceHeight(map, leave_spawn.x_mm * mm, leave_spawn.y_mm * mm)
            .numerical_value_in(mm);
    EXPECT_NEAR(leave_surface_mm, shore_top_mm, 1000.0)
        << "k_p_leave's own spawn must resolve to arena_plate's own top, not a roof";

    for (tutorial::Phase const p :
         {tutorial::Phase::k_p_ski, tutorial::Phase::k_p_dash, tutorial::Phase::k_p_grind,
          tutorial::Phase::k_p_pipe, tutorial::Phase::k_p_speed, tutorial::Phase::k_p_height,
          tutorial::Phase::k_p_exit}) {
        tutorial::CoursePoint const spawn = tutorial::sectionSpawn(p);
        double const surface_mm =
            spawnSurfaceHeight(map, spawn.x_mm * mm, spawn.y_mm * mm).numerical_value_in(mm);
        double const terrain_mm = layer0HeightMm(spawn.x_mm, spawn.y_mm);
        EXPECT_NEAR(surface_mm, terrain_mm, 16000.0)
            << "phase " << static_cast<int>(p)
            << ": spawnSurfaceHeight is nowhere near the local ground -- looks like a roof trap";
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
    // k_fire..k_lessons spawn on the shore_plate's own top (7 m) -- nothing else covers x 70 m
    // from above, so spawnSurfaceHeight's own "highest surface" resolution already lands there
    // (unlike k_boss..k_done at x 174 m, under the arena roof, which is exactly why
    // sectionSpawnZmm exists instead of resolving through the map at all there).
    EXPECT_NEAR(spawnSurfaceHeight(tutorialMap(), 70000.0 * mm, 0.0 * mm).numerical_value_in(mm),
                7000.0, 2.0);
}

TEST(TutorialMapTest, EverySectionSpawnXFromTheHeaderStandsOnAFiniteSurface) {
    GameMap const& map = tutorialMap();
    for (int p = 0; p <= static_cast<int>(tutorial::Phase::k_done); ++p) {
        tutorial::CoursePoint const spawn = tutorial::sectionSpawn(static_cast<tutorial::Phase>(p));
        double const surface_mm =
            spawnSurfaceHeight(map, spawn.x_mm * mm, spawn.y_mm * mm).numerical_value_in(mm);
        EXPECT_TRUE(std::isfinite(surface_mm))
            << "phase " << p << " x=" << spawn.x_mm << " y=" << spawn.y_mm;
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
        double const x_mm = tutorial::sectionSpawn(p).x_mm;
        EXPECT_NEAR(tutorial::sectionSpawn(p).z_mm, layer0HeightMm(x_mm), 3100.0)
            << "phase " << static_cast<int>(p);
    }
}

// k_gap and k_fire..k_keys sit on a structure's own top face (the house roof / the shore plate),
// never on the terrain layer -- the header's z, minus a hair, must fall INSIDE some structure's
// solid volume at that (x, y). k_done shares k_p_exit's own point instead (the map-surface class,
// checked separately) and no longer belongs to this class.
TEST(TutorialMapTest, SectionSpawnZmmOnTheStructureClassSitsOnAStructuresTopFace) {
    GameMap const& map = tutorialMap();
    for (tutorial::Phase const p :
         {tutorial::Phase::k_gap, tutorial::Phase::k_fire, tutorial::Phase::k_blocks,
          tutorial::Phase::k_room, tutorial::Phase::k_shielded, tutorial::Phase::k_disc,
          tutorial::Phase::k_grenades, tutorial::Phase::k_lessons, tutorial::Phase::k_boss,
          tutorial::Phase::k_view_3d, tutorial::Phase::k_view_third,
          tutorial::Phase::k_view_first}) {
        double const x_mm = tutorial::sectionSpawn(p).x_mm;
        double const z_mm = tutorial::sectionSpawn(p).z_mm;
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

// k_boss..k_keys sit under the arena roof: sectionSpawn's own z exists precisely because
// spawnSurfaceHeight's own "highest surface wins" rule would otherwise resolve to the ROOF's top
// there instead of the arena floor -- so the header's value must stay strictly below it.
TEST(TutorialMapTest, SectionSpawnZmmStaysBelowSpawnSurfaceHeightFromKBossOnTheRoofCase) {
    GameMap const& map = tutorialMap();
    for (tutorial::Phase const p : {tutorial::Phase::k_boss, tutorial::Phase::k_view_3d,
                                    tutorial::Phase::k_view_third, tutorial::Phase::k_view_first}) {
        double const x_mm = tutorial::sectionSpawn(p).x_mm;
        double const section_z_mm = tutorial::sectionSpawn(p).z_mm;
        double const highest_surface_mm =
            spawnSurfaceHeight(map, x_mm * mm, 0.0 * mm).numerical_value_in(mm);
        EXPECT_LT(section_z_mm, highest_surface_mm)
            << "phase " << static_cast<int>(p) << ": sectionSpawnZmm did not stay under the roof";
    }
}

// -- courseDeployables all rest on the seven-metre shore_plate top ------------------------------

TEST(TutorialMapTest, CourseDeployablesBottomFacesSitOnTheSevenMetreShorePlateTop) {
    std::array<DeployableState, 5> const deployables = tutorial::courseDeployables();
    std::vector<StructurePrimitive> const platforms = shorePlatformsByHalfXAscending();
    ASSERT_EQ(platforms.size(), 2u);
    StructurePrimitive const& plate = platforms[1];
    for (DeployableState const& d : deployables) {
        double const x_mm = static_cast<double>(toMillimeters(d.center.x));
        double const bottom_mm = static_cast<double>(toMillimeters(d.center.z)) -
                                 static_cast<double>(toMillimeters(d.half_extents.z));
        EXPECT_NEAR(bottom_mm, 7000.0, 1.0) << "x=" << x_mm;
        // shore_plate's own top -- the terrain layer stays buried at the deep valley floor under
        // it, and four of the five additionally sit under a room ceiling, so neither layer 0 nor
        // spawnSurfaceHeight's own "highest surface wins" resolves the right one here: checked
        // directly against the plate's own solid volume instead (surface inclusive, just
        // below/above its top face).
        EXPECT_TRUE(structureContainsPoint(plate, Vec3<double>{x_mm, 0.0, bottom_mm - 10.0}))
            << "x=" << x_mm;
        EXPECT_FALSE(structureContainsPoint(plate, Vec3<double>{x_mm, 0.0, bottom_mm + 10.0}))
            << "x=" << x_mm;
    }
}

}  // namespace
}  // namespace unbound
