/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/volume_contact.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The volume doctrine's contact rules, pinned on the geometric fundamentals
// (testing/map_fixtures.hpp) rather than on coordinates of a shipped map.
namespace unbound {
namespace {

// The tick a direct step() call below produces; these calls do not depend on the world clock.
constexpr TickPoint k_step_now = tickFromNanos(k_physics_tick_ns);

// --- fixture geometry, named -------------------------------------------------

// flatSlabWithShaft: floor / slab underside / slab top, one round shaft.
constexpr double k_slab_floor_mm = 0.0;
constexpr double k_slab_ceiling_mm = 3000.0;
constexpr double k_slab_top_mm = 4000.0;
constexpr double k_slab_shaft_radius_mm = 3000.0;
// Well clear of the shaft, on a fixture that spans +-8 m.
constexpr double k_solid_x_mm = -6000.0;
constexpr double k_solid_y_mm = -6000.0;

// halfHeightDivider: a 5 m cavern split by a solid wall region along y == 0.
constexpr double k_divider_half_width_mm = 200.0;
constexpr double k_divider_top_mm = 2500.0;

double lightRadiusMm() {
    return suitCapsule(suit::SuitType::k_light).radiusMm().numerical_value_in(mm);
}
MilliMeterF64 lightHeight() { return suitCapsule(suit::SuitType::k_light).heightMm(); }

FootprintDisc discAt(double x_mm, double y_mm, double radius_mm = 0.0) {
    return FootprintDisc{x_mm * mm, y_mm * mm, radius_mm * mm};
}

PlayerState makeAgent(double x_mm, double y_mm, double z_mm) {
    PlayerState s;
    s.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                                  exactLengthFromMm(std::llround(y_mm)),
                                                  exactLengthFromMm(std::llround(z_mm))};
    s.live.body.prev_position = s.live.body.position;
    s.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    return s;
}

void setVelocity(PlayerState& agent, double vx, double vy, double vz) {
    agent.live.body.velocity =
        Vec3<ExactSpeed>{static_cast<std::int64_t>(std::llround(vx)) * (mm / s),
                         static_cast<std::int64_t>(std::llround(vy)) * (mm / s),
                         static_cast<std::int64_t>(std::llround(vz)) * (mm / s)};
}

double xMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.x));
}
double yMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.y));
}
double zMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.z));
}

PlayerState stepAgent(PlayerState const& s, PlayerInputState const& input, GameMap const& map) {
    return step(s, input, k_step_now, map, freeHeading()).state;
}

ProjectileState makeProjectile(weapon::ProjectileType kind, double x_mm, double y_mm, double z_mm,
                               double vz_mm_per_s) {
    ProjectileState p;
    p.spawn.id = 1;
    p.spawn.owner = 99;
    p.spawn.weapon = referenceWeapon(kind);
    p.live.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                             exactLengthFromMm(std::llround(y_mm)),
                                             exactLengthFromMm(std::llround(z_mm))};
    p.live.prev_position = p.live.position;
    p.live.velocity =
        Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s),
                         static_cast<std::int64_t>(std::llround(vz_mm_per_s)) * (mm / s)};
    return p;
}

// Varied heights and tilted normals on a single region-free layer: a bilinear
// blend is distinguishable from any nearest-cell or reordered arithmetic, which
// is what the terrain bit-identity pin needs.
GameMap makeTerrainMap() {
    constexpr std::uint32_t k_grid = 7;
    constexpr std::size_t k_cells = k_grid * k_grid;
    GameMap map;
    map.cell_size_m = 4.0;
    map.width_m = (k_grid - 1) * map.cell_size_m;
    map.depth_m = map.width_m;
    MapLayer layer;
    layer.grid_width = k_grid;
    layer.grid_height = k_grid;
    layer.heights_m.resize(k_cells);
    layer.normals_xyz_m.assign(k_cells * 3, 0.0f);
    for (std::size_t i = 0; i < k_cells; ++i) {
        layer.heights_m[i] =
            static_cast<float>(0.41 * static_cast<double>(i) - 0.17 * static_cast<double>(i % 3));
        double const nx = 0.11 * static_cast<double>(i % 5) - 0.22;
        double const ny = 0.09 * static_cast<double>(i % 7) - 0.27;
        double const len = std::sqrt(nx * nx + ny * ny + 1.0);
        layer.normals_xyz_m[i * 3 + 0] = static_cast<float>(nx / len);
        layer.normals_xyz_m[i * 3 + 1] = static_cast<float>(ny / len);
        layer.normals_xyz_m[i * 3 + 2] = static_cast<float>(1.0 / len);
    }
    map.layers.push_back(std::move(layer));
    return map;
}

// --- terrain-only invariance -------------------------------------------------

// The one non-negotiable: on a region-free single-layer map the classification
// the sim consumes IS the layer-0 heightfield sample, bit for bit, at every
// position, every body height and every footprint radius. One layer also never
// yields a ceiling, so no new clamp can ever fire.
TEST(VolumeContactTerrain, GroundIsSampleGroundBitExactAndNeverHasACeiling) {
    GameMap const map = makeTerrainMap();
    std::vector<double> const axis = {-40'000.0, -12'000.0, -11'999.9, -9000.0,  -4000.0,
                                      -1777.5,   -1.0,      0.0,       0.5,      1234.5,
                                      6000.0,    9333.25,   11'999.5,  12'000.0, 40'000.0};
    std::vector<double> const z_offsets = {-50'000.0, -1000.0, -1.0, 0.0, 1.0, 1000.0, 50'000.0};
    for (double const x : axis) {
        for (double const y : axis) {
            GroundSample const expected = sampleGround(map, x * mm, y * mm);
            for (double const dz : z_offsets) {
                MilliMeterF64 const z = expected.height_mm + dz * mm;
                for (double const radius : {0.0, lightRadiusMm()}) {
                    VolumeContact const contact =
                        classifyVolumeContact(map, discAt(x, y, radius), z);
                    ASSERT_TRUE(contact.ground.has_value()) << x << ", " << y << ", dz " << dz;
                    EXPECT_EQ(contact.ground->height_mm.numerical_value_in(mm),
                              expected.height_mm.numerical_value_in(mm))
                        << x << ", " << y << ", dz " << dz;
                    EXPECT_EQ(contact.ground->normal.x, expected.normal_x) << x << ", " << y;
                    EXPECT_EQ(contact.ground->normal.y, expected.normal_y) << x << ", " << y;
                    EXPECT_EQ(contact.ground->normal.z, expected.normal_z) << x << ", " << y;
                    EXPECT_FALSE(contact.ceiling.has_value()) << x << ", " << y << ", dz " << dz;
                }
            }
        }
    }
}

// The gate the whole plan rests on: a region-free map has no analytic boundary,
// so the sweep, the push-out and the region half of the support classification
// provably never fire on plain terrain.
TEST(VolumeContactTerrain, RegionFreeMapsHaveNoBoundaryGeometryAnywhere) {
    GameMap const map = makeTerrainMap();
    EXPECT_FALSE(mapHasRegionBoundaries(map));
    std::vector<double> const axis = {-40'000.0, -12'000.0, -4000.0, -1.0, 0.0, 3333.0, 12'000.0};
    for (double const x : axis) {
        for (double const y : axis) {
            for (double const z : {-5000.0, 0.0, 5000.0}) {
                FootprintCylinder const cylinder = bodyCylinder(
                    Vec3<Length>{x * mm, y * mm, z * mm}, lightRadiusMm() * mm, lightHeight());
                EXPECT_TRUE(boundaryPushOuts(map, cylinder).empty());
                EXPECT_FALSE(sweepBoundaries(map, cylinder, 40'000.0 * mm, 40'000.0 * mm).hit);
                EXPECT_FALSE(classifyFaceSupport(map, Vec3<Length>{x * mm, y * mm, z * mm},
                                                 suitCapsule(suit::SuitType::k_light))
                                 .supported);
            }
        }
    }
}

// --- classification across intervals -----------------------------------------

TEST(VolumeContactColumn, GroundIsTheBearingIntervalTopAndCeilingTheOneAbove) {
    GameMap const map = flatSlabWithShaft();

    VolumeContact const in_cave =
        classifyVolumeContact(map, discAt(k_solid_x_mm, k_solid_y_mm), 2000.0 * mm);
    ASSERT_TRUE(in_cave.ground.has_value());
    EXPECT_DOUBLE_EQ(in_cave.ground->height_mm.numerical_value_in(mm), k_slab_floor_mm);
    EXPECT_DOUBLE_EQ(in_cave.ground->normal.z, 1.0);
    ASSERT_TRUE(in_cave.ceiling.has_value());
    EXPECT_DOUBLE_EQ(in_cave.ceiling->height_mm.numerical_value_in(mm), k_slab_ceiling_mm);
    // A ceiling's baked up normal arrives turned to face the body beneath it.
    EXPECT_DOUBLE_EQ(in_cave.ceiling->normal.z, -1.0);

    VolumeContact const on_top =
        classifyVolumeContact(map, discAt(k_solid_x_mm, k_solid_y_mm), k_slab_top_mm * mm);
    ASSERT_TRUE(on_top.ground.has_value());
    EXPECT_DOUBLE_EQ(on_top.ground->height_mm.numerical_value_in(mm), k_slab_top_mm);
    EXPECT_FALSE(on_top.ceiling.has_value());
}

// Inside the shaft the slab interval is gone entirely, so there is only the
// floor and open sky above it.
TEST(VolumeContactColumn, ShaftColumnHasNoSupportAboveTheFloor) {
    GameMap const map = flatSlabWithShaft();
    VolumeContact const shaft = classifyVolumeContact(map, discAt(0.0, 0.0), k_slab_top_mm * mm);
    ASSERT_TRUE(shaft.ground.has_value());
    EXPECT_DOUBLE_EQ(shaft.ground->height_mm.numerical_value_in(mm), k_slab_floor_mm);
    EXPECT_FALSE(shaft.ceiling.has_value());
}

// Decision 2 of the volume doctrine, and the long-standing "a body already
// inside solid geometry cannot be classified out of it" defect: z strictly
// inside an interval resolves along the LEAST-PENETRATION direction -- out of
// whichever bound is nearer -- so a body is never translated the whole
// thickness of the rock it barely entered. A tie leaves by the top.
TEST(VolumeContactColumn, AnEmbeddedBodyResolvesOutAlongTheNearerBound) {
    GameMap const map = flatSlabWithShaft();
    double const mid_slab_mm = 0.5 * (k_slab_ceiling_mm + k_slab_top_mm);
    VolumeContact const middle =
        classifyVolumeContact(map, discAt(k_solid_x_mm, k_solid_y_mm), mid_slab_mm * mm);
    ASSERT_TRUE(middle.ground.has_value());
    EXPECT_DOUBLE_EQ(middle.ground->height_mm.numerical_value_in(mm), k_slab_top_mm);
    EXPECT_GT(middle.ground->normal.z, 0.0);

    // A hair under the top: up, by a hair.
    VolumeContact const high =
        classifyVolumeContact(map, discAt(k_solid_x_mm, k_solid_y_mm), (k_slab_top_mm - 1.0) * mm);
    ASSERT_TRUE(high.ground.has_value());
    EXPECT_DOUBLE_EQ(high.ground->height_mm.numerical_value_in(mm), k_slab_top_mm);

    // A hair inside the UNDERSIDE: the way out is back down, so the support is
    // the floor below and the slab's own underside is the ceiling that presses
    // the body out.
    VolumeContact const low = classifyVolumeContact(map, discAt(k_solid_x_mm, k_solid_y_mm),
                                                    (k_slab_ceiling_mm + 1.0) * mm);
    ASSERT_TRUE(low.ground.has_value());
    EXPECT_DOUBLE_EQ(low.ground->height_mm.numerical_value_in(mm), k_slab_floor_mm);
    ASSERT_TRUE(low.ceiling.has_value());
    EXPECT_DOUBLE_EQ(low.ceiling->height_mm.numerical_value_in(mm), k_slab_ceiling_mm);
}

// Driven through step(): the body really is moved out over a few ticks rather
// than merely classified differently, each way along the nearer bound.
TEST(VolumeContactStep, ABodyEmbeddedInASlabIsPushedOutOntoItsTop) {
    GameMap const map = flatSlabWithShaft();
    PlayerState state =
        makeAgent(k_solid_x_mm, k_solid_y_mm, 0.5 * (k_slab_ceiling_mm + k_slab_top_mm));
    for (int t = 0; t < 120; ++t) state = stepAgent(state, PlayerInputState{}, map);
    EXPECT_NEAR(zMm(state), k_slab_top_mm, 2.0);
    EXPECT_TRUE(state.live.body.grounded);
}

TEST(VolumeContactStep, ABodyBarelyInsideASlabsUndersideDropsOutBeneathIt) {
    GameMap const map = flatSlabWithShaft();
    PlayerState state = makeAgent(k_solid_x_mm, k_solid_y_mm, k_slab_ceiling_mm + 1.0);
    for (int t = 0; t < 120; ++t) state = stepAgent(state, PlayerInputState{}, map);
    EXPECT_NEAR(zMm(state), k_slab_floor_mm, 2.0);
    EXPECT_TRUE(state.live.body.grounded);
}

// Under everything in the column, the face above resolves the body back out --
// the same rule, since bedrock is just the interval it is embedded in.
TEST(VolumeContactColumn, BelowEverythingResolvesAgainstTheSurfaceAbove) {
    GameMap const map = flatSlabWithShaft();
    VolumeContact const under = classifyVolumeContact(map, discAt(k_solid_x_mm, k_solid_y_mm),
                                                      (k_slab_floor_mm - 500.0) * mm);
    ASSERT_TRUE(under.ground.has_value());
    EXPECT_DOUBLE_EQ(under.ground->height_mm.numerical_value_in(mm), k_slab_floor_mm);
    EXPECT_DOUBLE_EQ(under.ground->normal.z, 1.0);
    ASSERT_TRUE(under.ceiling.has_value());
    EXPECT_DOUBLE_EQ(under.ceiling->height_mm.numerical_value_in(mm), k_slab_ceiling_mm);
}

// A converging cavern is a shrinking interval and nothing else: while it is
// open the pair is ordinary; where the ceiling has landed on the floor the two
// intervals have merged and the column is rock straight through, with no
// ceiling left to report.
TEST(VolumeContactColumn, ConvergingGapLosesItsCeilingWhereItClosesShut) {
    GameMap const map = convergingGap();
    VolumeContact const open = classifyVolumeContact(map, discAt(-6000.0, 0.0), 0.0 * mm);
    ASSERT_TRUE(open.ground.has_value());
    EXPECT_NEAR(open.ground->height_mm.numerical_value_in(mm), 0.0, 1e-6);
    ASSERT_TRUE(open.ceiling.has_value());
    EXPECT_GT(open.ceiling->height_mm.numerical_value_in(mm), 0.0);
    EXPECT_LT(open.ceiling->normal.z, 0.0);

    VolumeContact const closed = classifyVolumeContact(map, discAt(8000.0, 0.0), 0.0 * mm);
    EXPECT_FALSE(closed.ceiling.has_value());
}

// --- the sim on a multi-interval map -----------------------------------------

TEST(VolumeContactStep, BodyRestsOnTheSlabTopInsteadOfFallingToTheFloor) {
    GameMap const map = flatSlabWithShaft();
    PlayerState state = makeAgent(k_solid_x_mm, k_solid_y_mm, k_slab_top_mm + 1500.0);
    for (int t = 0; t < 300; ++t) state = stepAgent(state, PlayerInputState{}, map);
    EXPECT_NEAR(zMm(state), k_slab_top_mm, 2.0);
    EXPECT_TRUE(state.live.body.grounded);
}

TEST(VolumeContactStep, BodyOverTheShaftFallsThroughToTheFloor) {
    GameMap const map = flatSlabWithShaft();
    PlayerState state = makeAgent(0.0, 0.0, k_slab_top_mm + 1500.0);
    bool passed_the_slab = false;
    for (int t = 0; t < 300; ++t) {
        state = stepAgent(state, PlayerInputState{}, map);
        passed_the_slab = passed_the_slab || zMm(state) < k_slab_ceiling_mm;
    }
    EXPECT_TRUE(passed_the_slab);
    EXPECT_NEAR(zMm(state), k_slab_floor_mm, 2.0);
    EXPECT_TRUE(state.live.body.grounded);
}

TEST(VolumeContactStep, JettingBodyBonksItsHeadOnTheSlabUnderside) {
    GameMap const map = flatSlabWithShaft();
    PlayerState state = makeAgent(k_solid_x_mm, k_solid_y_mm, k_slab_floor_mm);
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.thrust_z = 1;

    double const head_room_mm = k_slab_ceiling_mm - lightHeight().numerical_value_in(mm);
    double highest_mm = zMm(state);
    for (int t = 0; t < 200; ++t) {
        state = stepAgent(state, input, map);
        highest_mm = std::max(highest_mm, zMm(state));
        ASSERT_LE(zMm(state), head_room_mm + 1.0) << "rose through the ceiling at tick " << t;
    }
    EXPECT_NEAR(highest_mm, head_room_mm, 2.0);
}

// The same jets up the shaft, where the slab interval does not exist: nothing
// to bonk, so the body climbs out of the top.
TEST(VolumeContactStep, JettingUpTheShaftIsNotBlocked) {
    GameMap const map = flatSlabWithShaft();
    PlayerState state = makeAgent(0.0, 0.0, k_slab_floor_mm);
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.thrust_z = 1;
    double highest_mm = zMm(state);
    for (int t = 0; t < 200; ++t) {
        state = stepAgent(state, input, map);
        highest_mm = std::max(highest_mm, zMm(state));
    }
    EXPECT_GT(highest_mm, k_slab_top_mm);
}

// --- region boundaries as walls ----------------------------------------------

// The curved shaft wall holds at every speed, including one that would cross
// the whole shaft in a single tick -- the tunnelling guard on the closed-form
// sweep.
TEST(VolumeContactBoundary, LateralMotionOutOfTheShaftIsBlockedAtEverySpeed) {
    GameMap const map = flatSlabWithShaft();
    double const limit_mm = k_slab_shaft_radius_mm - lightRadiusMm();
    for (double const speed : {2000.0, 40'000.0, 400'000.0}) {
        PlayerState state = makeAgent(0.0, 0.0, k_slab_ceiling_mm + 500.0);
        setVelocity(state, speed, 0.0, 0.0);
        PlayerInputState hover;
        hover.controls.jet_held = true;
        double furthest_mm = 0.0;
        for (int t = 0; t < 40; ++t) {
            state.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
            state = stepAgent(state, hover, map);
            furthest_mm = std::max(furthest_mm, std::hypot(xMm(state), yMm(state)));
        }
        EXPECT_LE(furthest_mm, limit_mm + 1.0) << "at " << speed << " mm/s";
    }
}

// The shaft is round, so it must hold on a diagonal exactly as on an axis --
// the seam a per-cell wall panel could never close.
TEST(VolumeContactBoundary, TheRoundShaftHoldsOnEveryHeading) {
    GameMap const map = flatSlabWithShaft();
    double const limit_mm = k_slab_shaft_radius_mm - lightRadiusMm();
    for (int spoke = 0; spoke < 16; ++spoke) {
        double const angle = spoke * 22.5 * M_PI / 180.0;
        PlayerState state = makeAgent(0.0, 0.0, k_slab_ceiling_mm + 500.0);
        setVelocity(state, std::cos(angle) * 30'000.0, std::sin(angle) * 30'000.0, 0.0);
        PlayerInputState hover;
        hover.controls.jet_held = true;
        double furthest_mm = 0.0;
        for (int t = 0; t < 40; ++t) {
            state.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
            state = stepAgent(state, hover, map);
            furthest_mm = std::max(furthest_mm, std::hypot(xMm(state), yMm(state)));
        }
        EXPECT_LE(furthest_mm, limit_mm + 1.0) << "heading " << spoke * 22.5;
    }
}

// A round crossing the shaft buries itself in the rim instead of flying through
// solid rock -- fired fast enough to clear the whole opening in one tick.
TEST(VolumeContactBoundary, RoundStopsAgainstAShaftWall) {
    GameMap const map = flatSlabWithShaft();
    ProjectileState state = makeProjectile(weapon::ProjectileType::k_ball, -2000.0, 0.0,
                                           k_slab_ceiling_mm + 500.0, 0.0);
    state.live.velocity = Vec3<ExactSpeed>{300'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    double const radius_mm = TestBall::collisionVolume().radiusMm().numerical_value_in(mm);
    double furthest_mm = -2000.0;
    for (int t = 0; t < 30; ++t) {
        state = stepProjectile(state, map, tickFromNanos(0));
        furthest_mm =
            std::max(furthest_mm, static_cast<double>(toMillimeters(state.live.position.x)));
    }
    EXPECT_LE(furthest_mm, k_slab_shaft_radius_mm - radius_mm + 1.0);
}

// A floor underfoot outranks a boundary beside it: standing on the shaft's own
// floor with ski held rides the floor, not the wall.
TEST(VolumeContactBoundary, GroundUnderfootOutranksABoundaryBesideIt) {
    GameMap const map = flatSlabWithShaft();
    PlayerState state = makeAgent(k_slab_shaft_radius_mm - lightRadiusMm(), 0.0, k_slab_floor_mm);
    PlayerInputState ski;
    ski.controls.ski_held = true;
    ski.controls.attach_held = true;
    state = stepAgent(state, ski, map);
    EXPECT_FALSE(state.live.body.ski_locked);
    EXPECT_GT(state.live.body.ski_normal.z, 0.5);
    EXPECT_TRUE(state.live.body.grounded);
}

// Walking never stands on a boundary, however close: a region boundary is
// vertical, so it can never pass the walkable-slope cutoff.
TEST(VolumeContactBoundary, WalkingNeverStandsOnABoundary) {
    GameMap const map = flatSlabWithShaft();
    Vec3<Length> const touching{(k_slab_shaft_radius_mm - lightRadiusMm()) * mm, 0.0 * mm,
                                (k_slab_ceiling_mm + 500.0) * mm};
    EXPECT_FALSE(
        classifyFaceSupport(map, touching, suitCapsule(suit::SuitType::k_light)).supported);
}

// A body resting exactly on a region's own top must not read as being inside
// it: without bodyCylinder's rest-tolerance inset the push-out would shove a
// body standing on the divider sideways off it every tick.
TEST(VolumeContactBoundary, StandingOnARegionTopIsNotInsideIt) {
    GameMap const map = halfHeightDivider();
    FootprintCylinder const cylinder =
        bodyCylinder(Vec3<Length>{0.0 * mm, 0.0 * mm, k_divider_top_mm * mm}, lightRadiusMm() * mm,
                     lightHeight());
    EXPECT_TRUE(boundaryPushOuts(map, cylinder).empty());
}

// --- the pinch constraint -----------------------------------------------------

// convergingGap's ceiling falls linearly from 5 m at the west edge to the floor
// at the east: the column where a body of `body_height_mm` stops fitting.
double convergingPinchXMm(double body_height_mm) {
    return 16'000.0 * (1.0 - body_height_mm / 5000.0) - 8000.0;
}

// The depth is the interval pair's own arithmetic, read off the layers so it
// keeps growing past the column where they cross; a map with no layer above the
// bearing one reports a body as fitting exactly, so it can never open a column
// that does not.
TEST(VolumeContactPinch, DepthIsBodyHeightLessTheVoidAndZeroWhereNothingClosesIt) {
    GameMap const map = convergingGap();
    MilliMeterF64 const height = lightHeight();
    double const pinch_x_mm = convergingPinchXMm(height.numerical_value_in(mm));
    EXPECT_NEAR(
        pinchDepth(map, 0, pinch_x_mm * mm, 0.0 * mm, height, 0.0 * mm).numerical_value_in(mm), 0.0,
        1e-6);
    EXPECT_LT(pinchDepth(map, 0, -7000.0 * mm, 0.0 * mm, height, 0.0 * mm).numerical_value_in(mm),
              0.0);
    EXPECT_GT(pinchDepth(map, 0, 6000.0 * mm, 0.0 * mm, height, 0.0 * mm).numerical_value_in(mm),
              0.0);
    // Layer 1 is the topmost, and a single-layer map has no pair at all.
    EXPECT_DOUBLE_EQ(
        pinchDepth(map, 1, 6000.0 * mm, 0.0 * mm, height, 0.0 * mm).numerical_value_in(mm), 0.0);
    EXPECT_DOUBLE_EQ(pinchDepth(makeTerrainMap(), 0, 0.0 * mm, 0.0 * mm, height, 0.0 * mm)
                         .numerical_value_in(mm),
                     0.0);
}

// The clip is closed form on the two endpoint depths: it lands exactly on the
// crossing, holds a body that already does not fit exactly where it is, and
// never obstructs one moving back toward room.
TEST(VolumeContactPinch, ClipLandsOnTheCrossingHoldsTheStuckAndFreesTheEscaping) {
    EXPECT_FALSE(clipPinch(-300.0 * mm, -100.0 * mm).blocked);
    EXPECT_FALSE(clipPinch(400.0 * mm, 400.0 * mm).blocked);
    EXPECT_FALSE(clipPinch(400.0 * mm, 100.0 * mm).blocked);

    PinchClip const crossing = clipPinch(-300.0 * mm, 100.0 * mm);
    EXPECT_TRUE(crossing.blocked);
    EXPECT_DOUBLE_EQ(crossing.travel, 0.75);

    PinchClip const stuck = clipPinch(400.0 * mm, 900.0 * mm);
    EXPECT_TRUE(stuck.blocked);
    EXPECT_DOUBLE_EQ(stuck.travel, 0.0);
}

// --- pinchDepth's classes, one per \detail case -------------------------------

// Where the body's lowest point is never changes the answer when the depth is
// zero for want of a pair, or negative because the body fits.
std::vector<double> const k_bottoms_mm = {-50'000.0, -1000.0, 0.0, 1000.0, 50'000.0};

/// \brief A flat 16 m square on 2 m cells with flat layers at `heights_mm`, and, when
///   `carve_slab_one` is set, a square void region (x, y in [-2000, 2000] mm, `k_layer_gap`,
///   `base_layer` 1) that removes the slab between layers 1 and 2 over the middle.
GameMap flatStack(std::vector<double> const& heights_mm, bool carve_slab_one) {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double const h : heights_mm) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    if (carve_slab_one) {
        Region carve;
        carve.shape = RegionShape::k_polygon;
        carve.sign = RegionSign::k_void;
        carve.extent = RegionExtent::k_layer_gap;
        carve.base_layer = 1;
        carve.first_point = static_cast<std::uint32_t>(map.region_points.size());
        carve.point_count = 4;
        map.region_points.push_back(RegionPoint{-2000.0, -2000.0});
        map.region_points.push_back(RegionPoint{2000.0, -2000.0});
        map.region_points.push_back(RegionPoint{2000.0, 2000.0});
        map.region_points.push_back(RegionPoint{-2000.0, 2000.0});
        map.regions.push_back(carve);
    }
    buildRegionIndex(&map);
    return map;
}

// --- nearestOpenFeetZ: the solid backstop's target ---

TEST(NearestOpenFeetZ, NulloptOutsideTheSolid) {
    GameMap const map = flatStack({0.0, 2000.0, 8000.0}, false);
    for (double const z : {1000.0, 9000.0, 0.0, 8000.0}) {
        EXPECT_FALSE(
            nearestOpenFeetZ(map, 0.0 * mm, 0.0 * mm, z * mm, 1800.0 * mm, k_ground_epsilon_mm * mm)
                .has_value())
            << z;
    }
}

TEST(NearestOpenFeetZ, InsideAFloatingSlabTheNearerSideWins) {
    GameMap const map = flatStack({0.0, 2000.0, 8000.0}, false);
    std::optional<MilliMeterF64> const near_top = nearestOpenFeetZ(
        map, 0.0 * mm, 0.0 * mm, 7000.0 * mm, 1800.0 * mm, k_ground_epsilon_mm * mm);
    ASSERT_TRUE(near_top.has_value());
    EXPECT_QUANTITY_EQ(*near_top, 8000.0 * mm);
    std::optional<MilliMeterF64> const near_bottom = nearestOpenFeetZ(
        map, 0.0 * mm, 0.0 * mm, 2500.0 * mm, 1800.0 * mm, k_ground_epsilon_mm * mm);
    ASSERT_TRUE(near_bottom.has_value());
    EXPECT_QUANTITY_EQ(*near_bottom, (2000.0 - 1800.0) * mm);
}

TEST(NearestOpenFeetZ, ADownwardTargetInsideTheRockBelowIsNotTaken) {
    GameMap const map = flatStack({0.0, 1000.0, 8000.0}, false);
    std::optional<MilliMeterF64> const open = nearestOpenFeetZ(
        map, 0.0 * mm, 0.0 * mm, 1500.0 * mm, 1800.0 * mm, k_ground_epsilon_mm * mm);
    ASSERT_TRUE(open.has_value());
    EXPECT_QUANTITY_EQ(*open, 8000.0 * mm);
}

TEST(NearestOpenFeetZ, UnboundedRockBelowTheGroundLeavesUpward) {
    GameMap const map = flatStack({0.0}, false);
    std::optional<MilliMeterF64> const open = nearestOpenFeetZ(
        map, 0.0 * mm, 0.0 * mm, -30'000.0 * mm, 1800.0 * mm, k_ground_epsilon_mm * mm);
    ASSERT_TRUE(open.has_value());
    EXPECT_QUANTITY_EQ(*open, 0.0 * mm);
}

TEST(VolumeContactPinch, NoUpperLayerIsExactlyZeroWhereverTheBodysBottomIs) {
    MilliMeterF64 const height = lightHeight();
    GameMap const gap = convergingGap();
    GameMap const terrain = makeTerrainMap();
    for (double const bottom : k_bottoms_mm) {
        EXPECT_QUANTITY_EQ(0.0 * mm,
                           pinchDepth(gap, 1, 6000.0 * mm, 0.0 * mm, height, bottom * mm));
        EXPECT_QUANTITY_EQ(0.0 * mm,
                           pinchDepth(terrain, 0, 0.0 * mm, 0.0 * mm, height, bottom * mm));
    }
}

TEST(VolumeContactPinch, AVoidTallerThanTheBodyGivesTheNegativeRawDepth) {
    GameMap const map = flatSlabWithShaft();
    MilliMeterF64 const height = lightHeight();
    for (double const bottom : k_bottoms_mm) {
        EXPECT_QUANTITY_NEAR(
            height - (k_slab_ceiling_mm - k_slab_floor_mm) * mm,
            pinchDepth(map, 0, k_solid_x_mm * mm, k_solid_y_mm * mm, height, bottom * mm),
            1e-6 * mm);
    }
}

// The upper layer still bounds the void above the body, so the rule that frees
// an enclosing-nothing pair never applies, however high or low the body is.
TEST(VolumeContactPinch, AConvergingPairStaysPositiveWhateverTheBodysBottom) {
    GameMap const map = convergingGap();
    MilliMeterF64 const height = lightHeight();
    MilliMeterF64 const reference = pinchDepth(map, 0, 6000.0 * mm, 0.0 * mm, height, 0.0 * mm);
    EXPECT_GT(reference, 0.0 * mm);
    for (double const bottom : k_bottoms_mm) {
        EXPECT_QUANTITY_EQ(reference,
                           pinchDepth(map, 0, 6000.0 * mm, 0.0 * mm, height, bottom * mm));
    }
}

// Layers 0 and 1 coincide under layer 2: the merged rock's top is layer 2. The
// pair encloses nothing for a body that reaches that top, and is the full body
// height deep (the raw depth, the gap being zero) for one that does not.
TEST(VolumeContactPinch, AMergedPairUnderATopLayerIsFreeOnlyWithinTheBodysReach) {
    constexpr double k_top_mm = 500.0;
    GameMap const map = flatStack({0.0, 0.0, k_top_mm}, false);
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        MilliMeterF64 const height = suitCapsule(type).heightMm();
        double const h_mm = height.numerical_value_in(mm);
        EXPECT_QUANTITY_EQ(0.0 * mm, pinchDepth(map, 0, 0.0 * mm, 0.0 * mm, height, k_top_mm * mm));
        EXPECT_QUANTITY_EQ(
            0.0 * mm, pinchDepth(map, 0, 0.0 * mm, 0.0 * mm, height, (k_top_mm - h_mm + 1.0) * mm));
        EXPECT_QUANTITY_NEAR(
            height, pinchDepth(map, 0, 0.0 * mm, 0.0 * mm, height, (k_top_mm - h_mm - 1.0) * mm),
            1e-6 * mm);
    }
}

// A void region carving slab 1..2 leaves layer 1 bounding nothing inside its
// footprint, so a low ceiling there does not pinch; outside the footprint the
// same layers still do.
TEST(VolumeContactPinch, ASlabCarvedByAVoidRegionDoesNotPinchInsideItsFootprint) {
    constexpr double k_low_ceiling_mm = 1000.0;
    GameMap const map = flatStack({0.0, k_low_ceiling_mm, 4000.0}, true);
    MilliMeterF64 const height = lightHeight();
    ASSERT_GT(height, k_low_ceiling_mm * mm);
    EXPECT_QUANTITY_EQ(0.0 * mm, pinchDepth(map, 0, 0.0 * mm, 0.0 * mm, height, 0.0 * mm));
    EXPECT_QUANTITY_NEAR(height - k_low_ceiling_mm * mm,
                         pinchDepth(map, 0, -6000.0 * mm, 0.0 * mm, height, 0.0 * mm), 1e-6 * mm);
}

// --- case (5): a floor surface a void region removed ---------------------------

// Fixture for case (5): 16 m square on 2 m cells; layers 0 and 1 coincide at `floor_mm(x, y)`
// (merged rock, no void between them), layer 2 a top at k_open_top_mm, and a square void k_z_span
// region (x, y in [-k_cut_half_mm, k_cut_half_mm]) spanning [cut_floor_mm, k_cut_top_mm].
constexpr double k_cut_half_mm = 5000.0;
constexpr double k_cut_top_mm = 3000.0;
constexpr double k_open_top_mm = 5000.0;

GameMap cutMergedPair(std::function<double(double, double)> const& floor_mm, double cut_floor_mm,
                      double cut_top_mm = k_cut_top_mm) {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell, floor_mm));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell, floor_mm));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [](double, double) { return k_open_top_mm; }));
    Region cut;
    cut.shape = RegionShape::k_polygon;
    cut.sign = RegionSign::k_void;
    cut.extent = RegionExtent::k_z_span;
    cut.z_min_mm = cut_floor_mm;
    cut.z_max_mm = cut_top_mm;
    cut.first_point = 0;
    cut.point_count = 4;
    map.region_points = {{-k_cut_half_mm, -k_cut_half_mm},
                         {k_cut_half_mm, -k_cut_half_mm},
                         {k_cut_half_mm, k_cut_half_mm},
                         {-k_cut_half_mm, k_cut_half_mm}};
    map.regions.push_back(cut);
    buildRegionIndex(&map);
    return map;
}

// The raw floor is 0 west of x = 0 and rises to 1000 mm over the one cell to x = 2000 mm; the cut's
// floor is the low height, so it removes the whole rise.
constexpr double k_rise_mm = 1000.0;
double risingFloor(double x_mm, double) { return std::clamp(x_mm / 2000.0, 0.0, 1.0) * k_rise_mm; }

// A body bottom far enough below every surface that case (3) never applies: the pair's raw depth is
// what the other cases give.
constexpr double k_deep_bottom_mm = -50'000.0;

TEST(VolumeContactPinch, AFloorSurfaceAVoidRegionRemovedDoesNotPinchAtAnyBottom) {
    GameMap const map = cutMergedPair(risingFloor, 0.0);
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        MilliMeterF64 const height = suitCapsule(type).heightMm();
        // Every column across the rise whose raw floor lies more than 2 mm above the cut's floor.
        for (double x = 100.0; x <= 4000.0; x += 100.0) {
            ASSERT_GT(risingFloor(x, 0.0), 2.0) << x;
            for (double const bottom : k_bottoms_mm) {
                EXPECT_QUANTITY_EQ(0.0 * mm,
                                   pinchDepth(map, 0, x * mm, 1000.0 * mm, height, bottom * mm))
                    << "x " << x << " bottom " << bottom;
            }
        }
    }
}

// Outside the cut's footprint the same merged pair under the top layer keeps the result the other
// cases give: the full body height (the gap is zero) for a body that does not reach the top.
TEST(VolumeContactPinch, OutsideTheRegionTheMergedPairKeepsItsDepth) {
    GameMap const cut = cutMergedPair(risingFloor, 0.0);
    GameMap const merged = flatStack({k_rise_mm, k_rise_mm, k_open_top_mm}, false);
    MilliMeterF64 const height = lightHeight();
    for (double const bottom : {k_deep_bottom_mm, 0.0, k_rise_mm}) {
        MilliMeterF64 const outside =
            pinchDepth(cut, 0, 7000.0 * mm, 7000.0 * mm, height, bottom * mm);
        EXPECT_QUANTITY_EQ(pinchDepth(merged, 0, 0.0 * mm, 0.0 * mm, height, bottom * mm), outside)
            << bottom;
        EXPECT_QUANTITY_NEAR(height, outside, 1e-6 * mm) << bottom;
    }
}

// The widened interval ends are closed: a raw floor exactly k_ground_epsilon_mm above the rock's
// top under the cut (the widened upper end) or below the rock's underside above it (the widened
// lower end) is still a floor surface and keeps the positive depth; 1 mm beyond either end lies in
// open air and gives 0.
TEST(VolumeContactPinch, AFloorAtEitherWidenedEndOfAnIntervalStillPinches) {
    auto const flat = [](double, double) { return k_rise_mm; };
    double const eps = k_ground_epsilon_mm;
    MilliMeterF64 const height = lightHeight();
    auto const depth = [&](GameMap const& map) {
        return pinchDepth(map, 0, 0.0 * mm, 0.0 * mm, height, k_deep_bottom_mm * mm);
    };
    // Upper end: the cut's floor (the rock's top) just below the raw floor.
    EXPECT_QUANTITY_NEAR(height, depth(cutMergedPair(flat, k_rise_mm - eps)), 1e-6 * mm);
    EXPECT_QUANTITY_EQ(0.0 * mm, depth(cutMergedPair(flat, k_rise_mm - eps - 1.0)));
    // Lower end: the cut's top (the underside of the rock above) just above the raw floor.
    EXPECT_QUANTITY_NEAR(height, depth(cutMergedPair(flat, 0.0, k_rise_mm + eps)), 1e-6 * mm);
    EXPECT_QUANTITY_EQ(0.0 * mm, depth(cutMergedPair(flat, 0.0, k_rise_mm + eps + 1.0)));
}

// A round rolling on the cut's floor across the columns where the raw floor rises through the cut
// is not held: it rolls on along the floor past the rise.
TEST(VolumeContactPinch, ARoundRollingIntoTheCutColumnsIsNotClipped) {
    GameMap const map = cutMergedPair(risingFloor, 0.0);
    double const radius_mm = TestBall::collisionVolume().radiusMm().numerical_value_in(mm);
    ProjectileState state =
        makeProjectile(weapon::ProjectileType::k_ball, -3000.0, 1000.0, std::ceil(radius_mm), 0.0);
    state.live.velocity = Vec3<ExactSpeed>{5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    double furthest_mm = -3000.0;
    for (int t = 1; t <= 150 && !state.live.should_despawn; ++t) {
        state = stepProjectile(state, map, tickFromNanos(t * k_physics_tick_ns));
        furthest_mm =
            std::max(furthest_mm, static_cast<double>(toMillimeters(state.live.position.x)));
        EXPECT_LT(static_cast<double>(toMillimeters(state.live.position.z)), k_rise_mm) << t;
    }
    EXPECT_FALSE(state.live.should_despawn);
    // Past the top of the rise (x = 2000 mm), still on the cut's floor.
    EXPECT_GT(furthest_mm, 2000.0 + radius_mm);
}

// --- property: the pinch encloses ---------------------------------------------

// The wedge, as a fundamental: a body skiing into a converging cavern stops at
// the column where it stops fitting, at any speed, is never lifted onto the
// rock above, and never passes through.
TEST(VolumeContactProperty, AConvergingCavernEnclosesAndNeverLiftsAtAnySpeed) {
    GameMap const map = convergingGap();
    double const pinch_x_mm = convergingPinchXMm(lightHeight().numerical_value_in(mm));
    PlayerInputState ski;
    ski.controls.ski_held = true;
    ski.controls.attach_held = true;
    for (double const speed : {4000.0, 30'000.0, 200'000.0, 900'000.0}) {
        PlayerState state = makeAgent(-7000.0, 0.0, 0.0);
        setVelocity(state, speed, 0.0, 0.0);
        double furthest_mm = xMm(state);
        for (int t = 0; t < 240; ++t) {
            state = stepAgent(state, ski, map);
            furthest_mm = std::max(furthest_mm, xMm(state));
            ASSERT_LE(xMm(state), pinch_x_mm + 1.0)
                << "walked into the wedge at " << speed << " mm/s, tick " << t;
            ASSERT_LE(zMm(state), (k_ski_layer + k_ski_layer_ramp).numerical_value_in(mm))
                << "lifted onto the rock at " << speed << " mm/s, tick " << t;
        }
        // And it really did travel far enough to be stopped BY the pinch rather
        // than by drag: the stop is the constraint, not the physics running out.
        EXPECT_GT(furthest_mm, pinch_x_mm - 1000.0) << "never reached the pinch at " << speed;
    }
}

// Block, never eject: a body that starts inside a column too tight for it is
// held where it is -- not flung out onto the rock, not shoved deeper -- while
// still being free to leave the way it came. This is what makes a cavern
// enclose rather than spit.
TEST(VolumeContactProperty, ABodyAlreadyInATooTightColumnIsHeldNotFlung) {
    GameMap const map = convergingGap();
    // Where the void is 1 m: well under the body, well clear of the column
    // where the two faces actually meet.
    double const start_x_mm = convergingPinchXMm(1000.0);
    PlayerState resting = makeAgent(start_x_mm, 0.0, 0.0);
    for (int t = 0; t < 120; ++t) {
        resting = stepAgent(resting, PlayerInputState{}, map);
        ASSERT_NEAR(xMm(resting), start_x_mm, 1.0) << "moved itself sideways at tick " << t;
        ASSERT_NEAR(zMm(resting), 0.0, 1.0) << "flung off the floor at tick " << t;
    }

    // Pressing further in spends its motion against the wedge instead of
    // gaining ground: the block is a wall, not a spring that ejects.
    PlayerState pressing = makeAgent(start_x_mm, 0.0, 0.0);
    setVelocity(pressing, 100'000.0, 0.0, 0.0);
    for (int t = 0; t < 120; ++t) {
        pressing = stepAgent(pressing, PlayerInputState{}, map);
        ASSERT_LE(xMm(pressing), start_x_mm + 1.0) << "pushed deeper at tick " << t;
        ASSERT_LE(zMm(pressing), 1.0) << "flung upward at tick " << t;
    }

    // The same body carrying motion the other way is free to leave.
    PlayerState leaving = makeAgent(start_x_mm, 0.0, 0.0);
    setVelocity(leaving, -100'000.0, 0.0, 0.0);
    for (int t = 0; t < 20; ++t) leaving = stepAgent(leaving, PlayerInputState{}, map);
    EXPECT_LT(xMm(leaving), start_x_mm - 1000.0) << "trapped instead of blocked";
}

// --- property: the pinch encloses a round too ---------------------------------

constexpr weapon::ProjectileType k_all_kinds[] = {
    weapon::ProjectileType::k_ball, weapon::ProjectileType::k_bullet_light,
    weapon::ProjectileType::k_disc, weapon::ProjectileType::k_grenade,
    weapon::ProjectileType::k_mortar_shell};

double projectileRadiusMm(weapon::ProjectileType kind) {
    return weapon::describe(kind).radius.numerical_value_in(mm);
}

// Flies `state` into the wedge until it detonates, leaves the map or the ticks run out,
// asserting every tick that it is neither inside rock nor past the column where
// the void closes to less than its own diameter. Returns how far east it got.
double flyIntoTheWedge(GameMap const& map, ProjectileState state, char const* what) {
    double const radius_mm = projectileRadiusMm(projectileBody(state));
    double const limit_mm = convergingPinchXMm(2.0 * radius_mm);
    double furthest_mm = static_cast<double>(toMillimeters(state.live.position.x));
    for (int t = 0; t < 200 && !state.live.should_despawn; ++t) {
        state = stepProjectile(state, map, tickFromNanos(0));
        if (state.live.left_map_at.has_value()) break;
        double const x_mm = static_cast<double>(toMillimeters(state.live.position.x));
        double const y_mm = static_cast<double>(toMillimeters(state.live.position.y));
        double const z_mm = static_cast<double>(toMillimeters(state.live.position.z));
        furthest_mm = std::max(furthest_mm, x_mm);
        EXPECT_FALSE(insideSolid(map, x_mm * mm, y_mm * mm, z_mm * mm, k_ground_epsilon_mm * mm))
            << what << ": buried at tick " << t << " (" << x_mm << ", " << y_mm << ", " << z_mm
            << ")";
        EXPECT_LE(x_mm, limit_mm + 2.0) << what << ": past its own pinch column at tick " << t
                                        << " (" << x_mm << ", " << y_mm << ", " << z_mm << ")";
        if (::testing::Test::HasFailure()) break;
    }
    return furthest_mm;
}

// The wedge as a fundamental for ROUNDS: whatever the kind, the speed or the
// angle, a round fired into a converging cavern stops (or detonates) at the
// column where the void closes to less than its OWN diameter, and never ends a
// tick on the far side of the rock. The kinds differ in radius and in whether
// gravity acts on them, and the rule is blind to both.
TEST(VolumeContactProperty, EveryProjectileKindIsEnclosedByAConvergingCavern) {
    GameMap const map = convergingGap();
    for (weapon::ProjectileType const kind : k_all_kinds) {
        double const radius_mm = projectileRadiusMm(kind);
        for (double const speed : {6000.0, 60'000.0, 300'000.0, 900'000.0}) {
            for (double const angle_deg : {-40.0, -12.0, 0.0, 12.0, 40.0}) {
                for (double const climb : {-0.4, 0.0, 0.4}) {
                    double const angle = angle_deg * M_PI / 180.0;
                    ProjectileState state =
                        makeProjectile(kind, -7000.0, 0.0, radius_mm + 800.0, climb * speed);
                    state.live.velocity.x =
                        static_cast<std::int64_t>(std::llround(std::cos(angle) * speed)) * (mm / s);
                    state.live.velocity.y =
                        static_cast<std::int64_t>(std::llround(std::sin(angle) * speed)) * (mm / s);
                    std::string const what = "kind " + std::to_string(static_cast<int>(kind)) +
                                             " speed " + std::to_string(speed) + " angle " +
                                             std::to_string(angle_deg) + " climb " +
                                             std::to_string(climb);
                    flyIntoTheWedge(map, state, what.c_str());
                    if (HasFailure()) return;
                }
            }
        }
    }
}

// Size-dependence is the RULE, not a bug to file off: the pinch reads the
// body's own vertical extent, so a small round legitimately reaches columns a
// bigger one -- and a player -- cannot. Skimmed along the floor at one speed,
// each kind stops within a tick's motion of ITS OWN pinch column, which orders
// them by radius and puts every one of them past where the capsule fits.
TEST(VolumeContactProperty, ARoundIsPinchedByItsOwnExtentNotTheCapsules) {
    GameMap const map = convergingGap();
    double const capsule_limit_mm = convergingPinchXMm(lightHeight().numerical_value_in(mm));
    constexpr double k_speed_mm_per_s = 20'000.0;
    double const tick_mm = k_speed_mm_per_s * k_physics_tick.numerical_value_in(s);

    for (weapon::ProjectileType const kind :
         {weapon::ProjectileType::k_ball, weapon::ProjectileType::k_mortar_shell,
          weapon::ProjectileType::k_disc, weapon::ProjectileType::k_grenade}) {
        double const radius_mm = projectileRadiusMm(kind);
        double const limit_mm = convergingPinchXMm(2.0 * radius_mm);
        ProjectileState state = makeProjectile(kind, -7000.0, 0.0, radius_mm, 0.0);
        state.live.velocity.x =
            static_cast<std::int64_t>(std::llround(k_speed_mm_per_s)) * (mm / s);
        double const reach_mm = flyIntoTheWedge(map, state, "sized reach");
        EXPECT_GT(reach_mm, limit_mm - tick_mm - 2.0)
            << "radius " << radius_mm << " stopped short of its own pinch column " << limit_mm;
        EXPECT_GT(reach_mm, capsule_limit_mm)
            << "a round " << radius_mm * 2.0 << " mm across stopped where a player does";
    }
}

// --- property: two-sided symmetry --------------------------------------------

// A solid region blocks from BOTH sides (not a one-sided wall plane).
// Approaching halfHeightDivider from +y and from -y must
// resolve mirror-identically, at every speed.
TEST(VolumeContactProperty, DividerResolvesMirrorIdenticallyFromEitherSide) {
    GameMap const map = halfHeightDivider();
    for (double const speed : {3000.0, 30'000.0, 300'000.0}) {
        PlayerState north = makeAgent(0.0, 4000.0, 0.0);
        PlayerState south = makeAgent(0.0, -4000.0, 0.0);
        setVelocity(north, 0.0, -speed, 0.0);
        setVelocity(south, 0.0, speed, 0.0);
        for (int t = 0; t < 60; ++t) {
            north = stepAgent(north, PlayerInputState{}, map);
            south = stepAgent(south, PlayerInputState{}, map);
            ASSERT_EQ(toMillimeters(north.live.body.position.y),
                      -toMillimeters(south.live.body.position.y))
                << "asymmetric at " << speed << " mm/s, tick " << t;
            ASSERT_EQ(toMillimeters(north.live.body.position.z),
                      toMillimeters(south.live.body.position.z));
            // And neither crosses into the divider's own solid.
            ASSERT_GE(std::abs(yMm(north)), k_divider_half_width_mm + lightRadiusMm() - 1.0)
                << "entered the divider at " << speed << " mm/s, tick " << t;
        }
    }
}

// --- property: a solid region's top is a surface ------------------------------

// A solid region's top is a standable face like any other, over its WHOLE
// footprint -- not just the strip where the body's centre is deeper inside than
// its own radius. Landing on it anywhere must leave the body standing on it.
//
// The divider here is narrower than the body's radius, so no landing on it is
// ever "embedded": every one of them goes through the lateral push-out, which is
// exactly the resolution that must not fire. classifyVolumeContact must agree,
// selecting the region-origin face as GROUND rather than merely as something to
// attach to.
TEST(VolumeContactProperty, ASolidRegionTopBearsABodyLandingAnywhereOnIt) {
    GameMap const map = halfHeightDivider();
    for (double const y_mm :
         {-k_divider_half_width_mm, -100.0, 0.0, 100.0, k_divider_half_width_mm}) {
        VolumeContact const resting =
            classifyVolumeContact(map, discAt(0.0, y_mm, lightRadiusMm()), k_divider_top_mm * mm);
        ASSERT_TRUE(resting.ground.has_value()) << y_mm;
        EXPECT_EQ(resting.ground->height_mm.numerical_value_in(mm), k_divider_top_mm) << y_mm;
        EXPECT_EQ(resting.ground->normal.z, 1.0) << y_mm;

        // And the sim agrees: dropped onto it, the body lands and stays put.
        PlayerState state = makeAgent(0.0, y_mm, k_divider_top_mm + 400.0);
        for (int t = 0; t < 120; ++t) state = stepAgent(state, PlayerInputState{}, map);
        EXPECT_NEAR(zMm(state), k_divider_top_mm, 1.0) << "fell off at y " << y_mm;
        EXPECT_NEAR(yMm(state), y_mm, 1.0) << "shoved sideways off the top at y " << y_mm;
        EXPECT_TRUE(state.live.body.grounded) << "not standing at y " << y_mm;
    }
}

// --- property: no tunnelling -------------------------------------------------

// True iff the feet are strictly inside a solid interval by more than the
// grounded tolerance -- the state a swept body must never end a tick in.
bool feetInsideSolid(GameMap const& map, double x_mm, double y_mm, double z_mm) {
    for (SolidInterval const& interval : solidIntervals(map, x_mm * mm, y_mm * mm)) {
        double const bottom =
            interval.lower.has_value() ? interval.lower->height_mm.numerical_value_in(mm) : -1e30;
        double const top =
            interval.upper.has_value() ? interval.upper->height_mm.numerical_value_in(mm) : 1e30;
        if (z_mm > bottom + k_ground_epsilon_mm && z_mm < top - k_ground_epsilon_mm) return true;
    }
    return false;
}

// The furthest a tick may legitimately move a body vertically: the motion it
// carries, plus one body height of depenetration. Anything beyond that is not a
// resolution, it is a fall -- the failure mode a thin fixture slab cannot
// express and a mountain-thick one can.
double maxVerticalStepMm(PlayerState const& before) {
    Vec3<Speed> const v{before.live.body.velocity};
    double const dt = k_physics_tick.numerical_value_in(s);
    return magnitude(v).numerical_value_in(mm / s) * dt + lightHeight().numerical_value_in(mm) +
           100.0;
}

// Deterministic pseudo-random high-velocity flights across every fixture with
// a well-formed column everywhere: whatever the speed or heading, a body never
// ends a tick buried inside solid rock, and no tick ever displaces it further
// vertically than its own motion could carry it. These are the two fundamentals
// the closed-form sweep and the interval clamps exist to guarantee.
TEST(VolumeContactProperty, HighSpeedFlightsNeverEndInsideSolid) {
    struct Fixture {
        char const* name;
        GameMap map;
    };
    std::vector<Fixture> fixtures;
    fixtures.push_back({"flatSlabWithShaft", flatSlabWithShaft()});
    fixtures.push_back({"thickSlabWithShaft", thickSlabWithShaft()});
    fixtures.push_back({"hillyGroundWithRoundShaft", hillyGroundWithRoundShaft()});
    fixtures.push_back({"halfHeightDivider", halfHeightDivider()});
    fixtures.push_back({"twoStackedGaps", twoStackedGaps()});
    fixtures.push_back({"convergingGap", convergingGap()});
    fixtures.push_back({"verticalSideCavern", verticalSideCavern()});

    std::uint32_t seed = 0x5eed'1234u;
    auto const next = [&seed]() {
        seed = seed * 1'664'525u + 1'013'904'223u;
        return static_cast<double>(seed >> 8) / static_cast<double>(1u << 24);
    };
    for (Fixture const& fixture : fixtures) {
        double const half_extent_mm = fixture.map.width_m * 1000.0 / 2.0;
        for (int flight = 0; flight < 40; ++flight) {
            PlayerState state = makeAgent((next() * 2.0 - 1.0) * half_extent_mm,
                                          (next() * 2.0 - 1.0) * half_extent_mm, next() * 6000.0);
            // A flight that STARTS buried proves nothing about the sweep, and
            // the fixtures deliberately include columns of unbounded rock.
            if (feetInsideSolid(fixture.map, xMm(state), yMm(state), zMm(state))) continue;
            double const angle = next() * 2.0 * M_PI;
            double const speed = 20'000.0 + next() * 400'000.0;
            setVelocity(state, std::cos(angle) * speed, std::sin(angle) * speed,
                        (next() * 2.0 - 1.0) * speed);
            PlayerInputState input;
            input.controls.jet_held = next() > 0.5;
            input.controls.ski_held = next() > 0.5;
            input.controls.attach_held = next() > 0.5;
            for (int t = 0; t < 40; ++t) {
                state.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
                PlayerState const before = state;
                state = stepAgent(state, input, fixture.map);
                ASSERT_FALSE(feetInsideSolid(fixture.map, xMm(state), yMm(state), zMm(state)))
                    << fixture.name << ": flight " << flight << " tick " << t << " at ("
                    << xMm(state) << ", " << yMm(state) << ", " << zMm(state) << ")";
                ASSERT_LE(std::abs(zMm(state) - zMm(before)), maxVerticalStepMm(before))
                    << fixture.name << ": flight " << flight << " tick " << t << " teleported from "
                    << zMm(before) << " to " << zMm(state);
            }
        }
    }
}

// --- property: leaving a void region laterally -------------------------------

// The plan-view centre of a region's own shape -- where a body inside a carve
// starts from, whatever the shape.
void regionCentre(Region const& region, double* x_mm, double* y_mm) {
    if (region.shape == RegionShape::k_circle) {
        *x_mm = region.center_x_mm;
        *y_mm = region.center_y_mm;
        return;
    }
    *x_mm = 0.5 * (region.ax_mm + region.bx_mm);
    *y_mm = 0.5 * (region.ay_mm + region.by_mm);
}

// The shaft case, as a property rather than a coordinate: a body standing in
// the open air of a VOID carve and flying out of it laterally, at every height
// the carve reaches and every speed. The rock it is heading into is the carve's
// own boundary, so at every one of those heights the tick must end with the
// body still in open air -- blocked at the wall, or genuinely above the solid --
// never buried, and never dropped further than its own motion could carry it.
//
// This is the case the plain random-flight property above cannot reach on its
// own: a random start almost never lands inside a carve at a height where the
// surrounding rock is solid, which is exactly where a shaft's wall is the only
// thing holding the body up.
TEST(VolumeContactProperty, LeavingAVoidRegionLaterallyNeverTunnelsOrTeleports) {
    struct Fixture {
        char const* name;
        GameMap map;
    };
    std::vector<Fixture> fixtures;
    fixtures.push_back({"flatSlabWithShaft", flatSlabWithShaft()});
    fixtures.push_back({"thickSlabWithShaft", thickSlabWithShaft()});
    fixtures.push_back({"hillyGroundWithRoundShaft", hillyGroundWithRoundShaft()});
    fixtures.push_back({"tiltedSlabWithSolidGapWall", tiltedSlabWithSolidGapWall()});

    for (Fixture const& fixture : fixtures) {
        for (Region const& region : fixture.map.regions) {
            if (region.sign != RegionSign::k_void) continue;
            double cx_mm = 0.0, cy_mm = 0.0;
            regionCentre(region, &cx_mm, &cy_mm);

            // Every height the map reaches at that column, plus clear sky above
            // it: heights inside the surrounding rock and heights above it are
            // both in play, and only the geometry knows which is which.
            double highest_mm = 0.0;
            for (std::size_t li = 0; li < fixture.map.layers.size(); ++li) {
                highest_mm =
                    std::max(highest_mm, layerSurfaceAt(fixture.map, li, cx_mm * mm, cy_mm * mm)
                                             .height_mm.numerical_value_in(mm));
            }
            for (int step_index = 0; step_index <= 12; ++step_index) {
                double const z_mm = (highest_mm + 6000.0) * step_index / 12.0;
                for (int spoke = 0; spoke < 8; ++spoke) {
                    double const angle = spoke * M_PI / 4.0 + 0.17;
                    for (double const speed : {3000.0, 30'000.0, 120'000.0, 400'000.0}) {
                        PlayerState state = makeAgent(cx_mm, cy_mm, z_mm);
                        if (feetInsideSolid(fixture.map, xMm(state), yMm(state), zMm(state))) {
                            continue;
                        }
                        setVelocity(state, std::cos(angle) * speed, std::sin(angle) * speed, 0.0);
                        PlayerInputState hover;
                        hover.controls.jet_held = true;
                        for (int t = 0; t < 60; ++t) {
                            state.live.vitals.energy =
                                suit::describe(suit::SuitType::k_light).energy;
                            PlayerState const before = state;
                            state = stepAgent(state, hover, fixture.map);
                            ASSERT_FALSE(
                                feetInsideSolid(fixture.map, xMm(state), yMm(state), zMm(state)))
                                << fixture.name << ": z " << z_mm << " spoke " << spoke << " speed "
                                << speed << " tick " << t << " buried at (" << xMm(state) << ", "
                                << yMm(state) << ", " << zMm(state) << ")";
                            ASSERT_LE(std::abs(zMm(state) - zMm(before)), maxVerticalStepMm(before))
                                << fixture.name << ": z " << z_mm << " spoke " << spoke << " speed "
                                << speed << " tick " << t << " teleported from " << zMm(before)
                                << " to " << zMm(state);
                        }
                    }
                }
            }
        }
    }
}

// --- property: ski on the surface above a cavern -----------------------------

// The shipped regression, stated as a fundamental: a skier crossing the surface
// ABOVE a cavern rides that surface and never interacts with the void below --
// no dropping through, no attaching to anything down there.
TEST(VolumeContactProperty, SkiingTheSurfaceAboveACavernNeverTouchesTheVoid) {
    GameMap const map = hillyGroundWithRoundShaft();
    // The topmost layer of that fixture is the slab's walkable top; start well
    // clear of the shaft and ski across it.
    double const start_x_mm = -8000.0;
    double const start_y_mm = 6000.0;
    double const top_mm =
        layerSurfaceAt(map, 2, start_x_mm * mm, start_y_mm * mm).height_mm.numerical_value_in(mm);
    PlayerState state = makeAgent(start_x_mm, start_y_mm, top_mm);
    setVelocity(state, 20'000.0, 0.0, 0.0);
    PlayerInputState ski;
    ski.controls.ski_held = true;
    ski.controls.attach_held = true;
    ski.controls.move_forward = true;

    for (int t = 0; t < 200; ++t) {
        state = stepAgent(state, ski, map);
        double const surface_mm = layerSurfaceAt(map, 2, xMm(state) * mm, yMm(state) * mm)
                                      .height_mm.numerical_value_in(mm);
        ASSERT_GE(zMm(state), surface_mm - 2.0) << "sank through the top surface at tick " << t;
        ASSERT_FALSE(state.live.body.ski_locked) << "locked onto the cavern below at tick " << t;
        ASSERT_LE(zMm(state) - surface_mm, (k_ski_layer + k_ski_layer_ramp).numerical_value_in(mm))
            << "left the top surface at tick " << t;
    }
}

// --- property: support continuity across a rim -------------------------------

// Walking a capsule off the slab into the shaft: the slab bears the body while
// any part of the footprint is still over it, the reported height
// never jumps, and the instant the footprint fully clears the rim the body
// falls -- a clean cliff, not a flicker.
TEST(VolumeContactProperty, SupportIsContinuousUpToTheRimThenACleanFall) {
    GameMap const map = flatSlabWithShaft();
    double const radius_mm = lightRadiusMm();
    std::optional<FaceId> prev;
    bool fell = false;
    for (double x_mm = -8000.0; x_mm <= -2000.0; x_mm += 25.0) {
        VolumeContact const contact =
            classifyVolumeContact(map, discAt(x_mm, 0.0, radius_mm), k_slab_top_mm * mm, prev);
        ASSERT_TRUE(contact.ground.has_value()) << x_mm;
        double const height_mm = contact.ground->height_mm.numerical_value_in(mm);
        prev = contact.face;
        if (x_mm < -k_slab_shaft_radius_mm - radius_mm) {
            ASSERT_DOUBLE_EQ(height_mm, k_slab_top_mm) << "lost the slab early at " << x_mm;
        } else if (height_mm == k_slab_floor_mm) {
            fell = true;
        }
        // Never anything in between: the two faces are the only answers.
        ASSERT_TRUE(height_mm == k_slab_top_mm || height_mm == k_slab_floor_mm) << x_mm;
    }
    EXPECT_TRUE(fell) << "the footprint never actually cleared the rim";
}

// --- classifyFaceSupport's `solids`-taking overload (deployables) -----------
// \detail: "classifies structure support against `solids` ... instead of
// `map.structures` directly, so a deployable in `solids` past
// `map.structures.size()` can be stood/skied on exactly like a map
// structure." -- pinned with a box that exists ONLY in the `solids` span,
// never added to the map, standing in for a deployable.

namespace {
StructurePrimitive solidBox(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}
}  // namespace

TEST(VolumeContactSolidsOverload, AgentStandsOnADeployableLikeBoxNotPresentInMapStructures) {
    constexpr double k_box_top_mm = 1000.0;
    std::vector<StructurePrimitive> const solids = {
        solidBox(0.0, 0.0, 500.0, 1000.0, 1000.0, 500.0)};  // top at z=1000

    // `feet` is the capsule's own lowest point: 1mm into the box top, the
    // same true-contact margin classifyStructureSupport's own
    // RoofSupportsOnlyInTrueContact test uses (the capsule radius cancels
    // out between `feet` and the capsule-axis endpoint that check is framed
    // in terms of).
    Vec3<Length> const feet{0.0 * mm, 0.0 * mm, (k_box_top_mm - 1.0) * mm};
    FaceSupport const rest =
        classifyFaceSupport(feet, suitCapsule(suit::SuitType::k_light), solids);
    EXPECT_TRUE(rest.supported);
    EXPECT_NEAR(rest.normal.z, 1.0, 1e-6);
    EXPECT_NEAR(rest.height_mm, 1000.0, 1e-6);

    // The very same query with an EMPTY solids span (and no map structure
    // either) finds nothing to stand on: the support came from `solids`, not
    // from terrain or from map.structures.
    FaceSupport const without_solid = classifyFaceSupport(
        feet, suitCapsule(suit::SuitType::k_light), std::vector<StructurePrimitive>{});
    EXPECT_FALSE(without_solid.supported);
}

// --- a ledge abutting a taller wall -------------------------------------------

namespace {

constexpr double k_ledge_bottom_mm = 10'000.0;
constexpr double k_ledge_top_mm = 11'000.0;

/// \brief A flat floor at z = 0 with two solid z_span boxes sharing the face x = 0: a ledge
///   (x -2 m to 0, z 10 m to 11 m) and a wall (x 0 to 2 m, z 0 to 30 m), both 6 m long in y.
GameMap ledgeAgainstAWall() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    auto const add_box = [&map](double x0, double x1, double z0, double z1) {
        Region r;
        r.shape = RegionShape::k_polygon;
        r.sign = RegionSign::k_solid;
        r.extent = RegionExtent::k_z_span;
        r.z_min_mm = z0;
        r.z_max_mm = z1;
        r.first_point = static_cast<std::uint32_t>(map.region_points.size());
        r.point_count = 4;
        map.region_points.push_back(RegionPoint{x0, -3000.0});
        map.region_points.push_back(RegionPoint{x1, -3000.0});
        map.region_points.push_back(RegionPoint{x1, 3000.0});
        map.region_points.push_back(RegionPoint{x0, 3000.0});
        map.regions.push_back(r);
    };
    add_box(-2000.0, 0.0, k_ledge_bottom_mm, k_ledge_top_mm);
    add_box(0.0, 2000.0, 0.0, 30'000.0);
    buildRegionIndex(&map);
    return map;
}

/// \brief Whether any push in `pushes` points into the wall (+x).
bool pushesIntoTheWall(std::vector<BoundaryPush> const& pushes) {
    for (BoundaryPush const& p : pushes) {
        if (p.normal.x > 0.0 && p.penetration > 0.0 * mm) return true;
    }
    return false;
}

}  // namespace

// A body beside the wall whose head pokes into the ledge's underside is bumping it: the ledge's
// nearest boundary is the face it shares with the wall, and ejecting through it would bury the
// body in the wall (whose top then lifts it there).
TEST(VolumeContactAbuttingRegions, AHeadInTheLedgesUndersideIsNotPushedIntoTheWall) {
    GameMap const map = ledgeAgainstAWall();
    double const feet_mm = k_ledge_bottom_mm + 50.0 - lightHeight().numerical_value_in(mm);
    FootprintCylinder const cylinder =
        bodyCylinder(Vec3<Length>{(50.0 - lightRadiusMm()) * mm, 0.0 * mm, feet_mm * mm},
                     lightRadiusMm() * mm, lightHeight());
    EXPECT_FALSE(pushesIntoTheWall(boundaryPushOuts(map, cylinder)));
}

// The same from above: feet dipped into the ledge's top beside the wall land on the ledge.
TEST(VolumeContactAbuttingRegions, FeetInTheLedgesTopAreNotPushedIntoTheWall) {
    GameMap const map = ledgeAgainstAWall();
    FootprintCylinder const cylinder = bodyCylinder(
        Vec3<Length>{(50.0 - lightRadiusMm()) * mm, 0.0 * mm, (k_ledge_top_mm - 5.0) * mm},
        lightRadiusMm() * mm, lightHeight());
    EXPECT_FALSE(pushesIntoTheWall(boundaryPushOuts(map, cylinder)));
}

// A body rising along the wall into the ledge from below is stopped under it, not lifted onto the
// wall's top.
TEST(VolumeContactAbuttingRegions, ABodyRisingAlongTheWallIntoTheLedgeStaysUnderIt) {
    GameMap const map = ledgeAgainstAWall();
    double const start_feet_mm = k_ledge_bottom_mm - 20.0 - lightHeight().numerical_value_in(mm);
    PlayerState state = makeAgent(1.0 - lightRadiusMm(), 0.0, start_feet_mm);
    state.live.body.velocity.z = 8000 * (mm / s);
    state = stepAgent(state, PlayerInputState{}, map);
    EXPECT_LE(static_cast<double>(toMillimeters(state.live.body.position.z)) +
                  lightHeight().numerical_value_in(mm),
              k_ledge_bottom_mm + 1.0);
    EXPECT_LE(static_cast<double>(toMillimeters(state.live.body.position.x)), 0.0);
}

// --- a tunnel mouth: the floor rises through a carved trench onto a hillside ---

namespace {

// Where the trench's carve ends and the outside surface begins (a grid line).
constexpr double k_mouth_x_mm = 2000.0;
// West of here the tunnel has its own ceiling; the carve starts here (a grid line).
constexpr double k_trench_start_x_mm = -2000.0;
constexpr double k_tunnel_start_x_mm = -6000.0;
// Far enough past the mouth that a body there is plainly outside on the hillside.
constexpr double k_outside_x_mm = 5000.0;

/// \brief Piecewise-linear in x through (xs[i], zs[i]), clamped at both ends.
double rampMm(double x_mm, std::vector<double> const& xs, std::vector<double> const& zs) {
    if (x_mm <= xs.front()) return zs.front();
    for (std::size_t i = 1; i < xs.size(); ++i) {
        if (x_mm <= xs[i]) {
            double const t = (x_mm - xs[i - 1]) / (xs[i] - xs[i - 1]);
            return zs[i - 1] + t * (zs[i] - zs[i - 1]);
        }
    }
    return zs.back();
}

/// \brief A tunnel running east along y = 0 (32 m x 16 m, 2 m cells): its floor (layer 0) ramps up
///   through a trench whose slab (layers 1..2) a `k_layer_gap` void region with `base_layer` 1
///   carves away, and meets the outside surface at the mouth. East of the mouth layers 0 and 1 lie
///   merged a little under layer 2, the hillside surface.
GameMap trenchMouth() {
    constexpr std::uint32_t k_nx = 17;
    constexpr std::uint32_t k_ny = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_nx, k_ny, k_cell);
    auto const layer = [&](std::vector<double> const& xs, std::vector<double> const& zs) {
        return map_fixtures_detail::buildLayer(
            k_nx, k_ny, k_cell, [xs, zs](double x_mm, double) { return rampMm(x_mm, xs, zs); });
    };
    map.layers.push_back(layer({k_trench_start_x_mm, k_mouth_x_mm}, {0.0, 1500.0}));
    map.layers.push_back(layer({k_trench_start_x_mm, k_mouth_x_mm}, {3000.0, 1500.0}));
    map.layers.push_back(
        layer({k_trench_start_x_mm, k_mouth_x_mm, 8000.0}, {5000.0, 1500.0, 2100.0}));

    Region trench;
    trench.shape = RegionShape::k_polygon;
    trench.sign = RegionSign::k_void;
    trench.extent = RegionExtent::k_layer_gap;
    trench.base_layer = 1;
    trench.first_point = 0;
    trench.point_count = 4;
    map.region_points.push_back(RegionPoint{k_trench_start_x_mm, -2000.0});
    map.region_points.push_back(RegionPoint{k_mouth_x_mm, -2000.0});
    map.region_points.push_back(RegionPoint{k_mouth_x_mm, 2000.0});
    map.region_points.push_back(RegionPoint{k_trench_start_x_mm, 2000.0});
    map.regions.push_back(trench);
    buildRegionIndex(&map);
    return map;
}

PlayerState suitedAgent(suit::SuitType type, double x_mm, double z_mm) {
    PlayerState s = makeAgent(x_mm, 0.0, z_mm);
    s.spawn.suit_type = type;
    s.live.vitals.energy = suit::describe(type).energy;
    return s;
}

double outsideSurfaceMm(GameMap const& map, double x_mm, double y_mm) {
    return layerSurfaceAt(map, 2, x_mm * mm, y_mm * mm).height_mm.numerical_value_in(mm);
}

// The capsule centre, half a body height above the feet.
bool centreInsideSolid(GameMap const& map, PlayerState const& s) {
    double const half_mm = 0.5 * suitCapsule(s.spawn.suit_type).heightMm().numerical_value_in(mm);
    return insideSolid(map, xMm(s) * mm, yMm(s) * mm, (zMm(s) + half_mm) * mm,
                       k_ground_epsilon_mm * mm);
}

constexpr suit::SuitType k_all_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                          suit::SuitType::k_heavy};

// Drives `state` with `input` until it is k_outside_x_mm east or the ticks run out, then lets
// it settle with no input; asserts it is never buried. Returns the settled state.
PlayerState runOut(GameMap const& map, PlayerState state, PlayerInputState const& input,
                   char const* what) {
    for (int t = 0; t < 1500 && xMm(state) < k_outside_x_mm; ++t) {
        state = stepAgent(state, input, map);
        EXPECT_FALSE(centreInsideSolid(map, state))
            << what << ": buried at tick " << t << " (" << xMm(state) << ", " << zMm(state) << ")";
        if (::testing::Test::HasFailure()) return state;
    }
    for (int t = 0; t < 300; ++t) {
        state = stepAgent(state, PlayerInputState{}, map);
        EXPECT_FALSE(centreInsideSolid(map, state)) << what << ": buried settling, tick " << t;
        if (::testing::Test::HasFailure()) return state;
    }
    return state;
}

void expectStandingOutside(GameMap const& map, PlayerState const& s, char const* what) {
    EXPECT_GT(xMm(s), k_outside_x_mm - 1.0) << what << ": stopped at x " << xMm(s);
    EXPECT_LT(xMm(s), map.width_m * 500.0) << what << ": left the map";
    EXPECT_NEAR(zMm(s), outsideSurfaceMm(map, xMm(s), yMm(s)), 30.0) << what;
    EXPECT_TRUE(s.live.body.grounded) << what;
}

}  // namespace

// The fixture is what the plan says it is: the trench's raw pair depth at the
// mouth exceeds every body, and the outside surface lies above the merged pair.
TEST(VolumeContactTrenchMouth, TheMergedApronIsRawDeepForEveryBody) {
    GameMap const map = trenchMouth();
    double const apron_x_mm = 0.5 * (k_mouth_x_mm + k_outside_x_mm);
    EXPECT_GT(outsideSurfaceMm(map, apron_x_mm, 0.0),
              layerSurfaceAt(map, 1, apron_x_mm * mm, 0.0 * mm).height_mm.numerical_value_in(mm));
    for (suit::SuitType const type : k_all_suits) {
        MilliMeterF64 const height = suitCapsule(type).heightMm();
        double const ground_mm = outsideSurfaceMm(map, apron_x_mm, 0.0);
        EXPECT_QUANTITY_EQ(0.0 * mm,
                           pinchDepth(map, 0, apron_x_mm * mm, 0.0 * mm, height, ground_mm * mm));
    }
}

TEST(VolumeContactTrenchMouth, EverySuitWalksOutOfTheTunnelOntoTheHillside) {
    GameMap const map = trenchMouth();
    PlayerInputState walk;
    walk.controls.move_forward = true;  // view_yaw 0 faces +x
    for (suit::SuitType const type : k_all_suits) {
        std::string const what = "walk, suit " + std::to_string(static_cast<int>(type));
        PlayerState const end =
            runOut(map, suitedAgent(type, k_tunnel_start_x_mm, 0.0), walk, what.c_str());
        expectStandingOutside(map, end, what.c_str());
    }
}

TEST(VolumeContactTrenchMouth, EverySuitSkisOutOfTheTunnelAtSpeed) {
    GameMap const map = trenchMouth();
    PlayerInputState ski;
    ski.controls.ski_held = true;
    ski.controls.move_forward = true;
    for (suit::SuitType const type : k_all_suits) {
        std::string const what = "ski, suit " + std::to_string(static_cast<int>(type));
        PlayerState start = suitedAgent(type, k_tunnel_start_x_mm, 0.0);
        setVelocity(start, 12'000.0, 0.0, 0.0);
        PlayerState const end = runOut(map, start, ski, what.c_str());
        expectStandingOutside(map, end, what.c_str());
    }
}

// A round skimming up the trench floor crosses the mouth instead of stopping
// where the merged pair's raw depth exceeds its diameter.
TEST(VolumeContactTrenchMouth, ARoundLeavesTheTrenchAlongItsFloor) {
    GameMap const map = trenchMouth();
    for (weapon::ProjectileType const kind :
         {weapon::ProjectileType::k_ball, weapon::ProjectileType::k_bullet_light}) {
        double const radius_mm = projectileRadiusMm(kind);
        constexpr double k_start_x_mm = 0.0;
        double const floor_mm =
            layerSurfaceAt(map, 0, k_start_x_mm * mm, 0.0 * mm).height_mm.numerical_value_in(mm);
        ProjectileState state =
            makeProjectile(kind, k_start_x_mm, 0.0, floor_mm + radius_mm + 50.0, 0.0);
        // Along the ramp's own slope.
        state.live.velocity.x = 30'000 * (mm / s);
        state.live.velocity.z = 11'250 * (mm / s);
        double furthest_mm = k_start_x_mm;
        for (int t = 0; t < 200 && !state.live.should_despawn; ++t) {
            state = stepProjectile(state, map, tickFromNanos(0));
            if (state.live.left_map_at.has_value()) break;
            furthest_mm =
                std::max(furthest_mm, static_cast<double>(toMillimeters(state.live.position.x)));
        }
        EXPECT_GT(furthest_mm, k_outside_x_mm) << "kind " << static_cast<int>(kind);
    }
}

// Smoke: the app's per-tick agent path, one agent holding forward from deep in
// the tunnel, ends on the hillside.
TEST(VolumeContactTrenchMouthSmoke, AnAgentHoldingForwardWalksOutOfTheTunnel) {
    GameMap const map = trenchMouth();
    PlayerState state = suitedAgent(suit::SuitType::k_medium, k_tunnel_start_x_mm, 0.0);
    PlayerInputState walk;
    walk.controls.move_forward = true;
    for (int t = 0; t < 2000 && xMm(state) < k_outside_x_mm; ++t) {
        state = step(state, walk, k_step_now, map, freeHeading()).state;
    }
    EXPECT_GT(xMm(state), k_mouth_x_mm);
    EXPECT_FALSE(centreInsideSolid(map, state));
}

// The column-holding forms answer exactly as the plain ones: classifyVolumeContact hands back the
// centre column it classified, and insideSolid over that column equals the map query.
TEST(VolumeContactHeldColumn, ClassifyAndInsideSolidOverTheHeldColumnMatchThePlainQueries) {
    std::vector<GameMap> fixtures;
    fixtures.push_back(flatSlabWithShaft());
    fixtures.push_back(halfHeightDivider());
    fixtures.push_back(twoStackedGaps());
    fixtures.push_back(tiltedSlabWithSolidGapWall());
    fixtures.push_back(curvedFloorHalfHeightDivider());
    std::uint32_t lcg = 12345;
    auto const next_unit = [&lcg] {
        lcg = lcg * 1664525u + 1013904223u;
        return static_cast<double>(lcg >> 8) / static_cast<double>(1u << 24);
    };
    std::vector<SolidInterval> held(3);
    for (GameMap const& map : fixtures) {
        double const half_w_mm = map.width_m * 1000.0 / 2.0;
        double const half_d_mm = map.depth_m * 1000.0 / 2.0;
        for (int i = 0; i < 200; ++i) {
            FootprintDisc const disc{(2.0 * next_unit() - 1.0) * half_w_mm * mm,
                                     (2.0 * next_unit() - 1.0) * half_d_mm * mm, 0.0 * mm};
            MilliMeterF64 const z = (-1000.0 + 12'000.0 * next_unit()) * mm;
            std::optional<FaceId> const prev =
                i % 3 == 0 ? std::nullopt
                           : std::optional<FaceId>{
                                 FaceId{FaceOrigin::k_layer, static_cast<std::uint32_t>(i % 3)}};
            VolumeContact const plain = classifyVolumeContact(map, disc, z, prev);
            VolumeContact const with = classifyVolumeContact(map, disc, z, prev, &held);
            ASSERT_EQ(with.face, plain.face);
            ASSERT_EQ(with.ground.has_value(), plain.ground.has_value());
            if (plain.ground.has_value()) {
                EXPECT_EQ(with.ground->height_mm.numerical_value_in(mm),
                          plain.ground->height_mm.numerical_value_in(mm));
            }
            ASSERT_EQ(with.ceiling.has_value(), plain.ceiling.has_value());
            if (plain.ceiling.has_value()) {
                EXPECT_EQ(with.ceiling->height_mm.numerical_value_in(mm),
                          plain.ceiling->height_mm.numerical_value_in(mm));
            }
            EXPECT_EQ(held.size(), solidIntervals(map, disc.x_mm, disc.y_mm).size());
            for (double const tolerance : {0.0, k_ground_epsilon_mm}) {
                EXPECT_EQ(insideSolid(held, z, tolerance * mm),
                          insideSolid(map, disc.x_mm, disc.y_mm, z, tolerance * mm));
            }
        }
    }
}

}  // namespace
}  // namespace unbound
