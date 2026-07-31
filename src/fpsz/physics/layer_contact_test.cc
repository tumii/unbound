#include "src/fpsz/physics/layer_contact.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/movement_constraint.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {
namespace {

// 7x7 grid of 4 m cells: the map spans +-12 m, cell (3, 3) (index 24) sits at
// world (0, 0), and the cave's shaft is punched there. Row 0 is south (-y).
constexpr std::uint32_t k_grid = 7;
constexpr std::size_t k_cells = k_grid * k_grid;
constexpr double k_cell_size_m = 4.0;
constexpr std::size_t k_shaft_cell = 24;

// Cave geometry: floor, the slab's underside (a ceiling), the slab's walkable
// top. Named so the tests read as geometry rather than magic numbers.
constexpr double k_floor_mm = 1000.0;
constexpr double k_ceiling_mm = 5000.0;
constexpr double k_slab_top_mm = 6000.0;

MapLayer makeLayer(float height_m) {
    MapLayer layer;
    layer.grid_width = k_grid;
    layer.grid_height = k_grid;
    layer.heights_m.assign(k_cells, height_m);
    layer.kinds.assign(k_cells, CellKind::k_surface);
    layer.normals_xyz_m.assign(k_cells * 3, 0.0f);
    for (std::size_t i = 0; i < k_cells; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    return layer;
}

void punchHole(MapLayer& layer, std::size_t cell) {
    layer.kinds[cell] = CellKind::k_hole;
    layer.heights_m[cell] = std::numeric_limits<float>::quiet_NaN();
}

// Records must land sorted by cell, so callers add them in ascending order.
void makeWall(MapLayer& layer, std::size_t cell, double bottom_mm, double top_mm, float nx,
              float ny) {
    WallCell wall;
    wall.cell = static_cast<std::uint32_t>(cell);
    wall.bottom_m = static_cast<float>(bottom_mm / 1000.0);
    wall.top_m = static_cast<float>(top_mm / 1000.0);
    wall.normal_x = nx;
    wall.normal_y = ny;
    wall.normal_z = 0.0f;
    layer.walls.push_back(wall);
}

GameMap makeMap(std::vector<MapLayer> layers) {
    GameMap map;
    map.cell_size_m = k_cell_size_m;
    map.width_m = (k_grid - 1) * k_cell_size_m;
    map.depth_m = (k_grid - 1) * k_cell_size_m;
    map.layers = std::move(layers);
    return map;
}

// The shape the compiler bakes for a cave: floor, a ceiling holed by one shaft,
// and the slab top at `top_mm` with the matching hole. The ceiling owns the
// rim's wall records; the rim cells themselves stay ordinary surfaces on both
// layers, so a body can stand on the shaft edge.
GameMap makeShaftMap(double top_mm) {
    MapLayer floor = makeLayer(static_cast<float>(k_floor_mm / 1000.0));
    MapLayer ceiling = makeLayer(static_cast<float>(k_ceiling_mm / 1000.0));
    MapLayer top = makeLayer(static_cast<float>(top_mm / 1000.0));
    punchHole(ceiling, k_shaft_cell);
    punchHole(top, k_shaft_cell);
    struct Rim {
        std::size_t cell;
        float nx;
        float ny;
    };
    // The four orthogonal neighbours of the shaft, each normal pointing into it,
    // in ascending cell order.
    for (Rim const& rim :
         {Rim{k_shaft_cell - k_grid, 0.0f, 1.0f}, Rim{k_shaft_cell - 1, 1.0f, 0.0f},
          Rim{k_shaft_cell + 1, -1.0f, 0.0f}, Rim{k_shaft_cell + k_grid, 0.0f, -1.0f}}) {
        makeWall(ceiling, rim.cell, k_ceiling_mm, top_mm, rim.nx, rim.ny);
    }
    return makeMap({std::move(floor), std::move(ceiling), std::move(top)});
}

// World x/y of a grid cell's lattice point (the map is centred on world 0).
double cellWorldMm(std::size_t index) {
    return static_cast<double>(index) * k_cell_size_m * 1000.0 -
           (k_grid - 1) * k_cell_size_m * 1000.0 / 2.0;
}

GameMap makeCaveMap() { return makeShaftMap(k_slab_top_mm); }

// The shaft geometry the wall tests reason about: one hole cell 4 m across,
// centered on world (0, 0), so each rim cell's face lies half a cell out from
// its column and the opening is |x| < 2 m, |y| < 2 m.
constexpr double k_shaft_face_mm = 2000.0;
// A slab thick enough that its shaft walls span a z range a body can ride,
// rather than the one-metre band the cave fixture's thin slab gives.
constexpr double k_deep_top_mm = 41'000.0;

// Varied heights and tilted normals, so a blended sample is distinguishable
// from any nearest-cell or reordered arithmetic.
GameMap makeTerrainMap() {
    MapLayer layer = makeLayer(0.0f);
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
    return makeMap({std::move(layer)});
}

// Well clear of the shaft, and of any quad touching it: an all-surface column
// on every layer.
constexpr double k_solid_x_mm = -8000.0;
constexpr double k_solid_y_mm = -8000.0;

PlayerState makeAgent(double x_mm, double y_mm, double z_mm) {
    PlayerState s;
    s.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                        exactLengthFromMm(std::llround(y_mm)),
                                        exactLengthFromMm(std::llround(z_mm))};
    s.prev_position = s.position;
    return s;
}

double xMm(PlayerState const& s) { return static_cast<double>(toMillimeters(s.position.x)); }
double zMm(PlayerState const& s) { return static_cast<double>(toMillimeters(s.position.z)); }
double zMm(ProjectileState const& s) { return static_cast<double>(toMillimeters(s.position.z)); }

PlayerState stepAgent(PlayerState const& s, PlayerInputState const& input, GameMap const& map) {
    return step<LightSuit>(s, input, map, LightSuit{}, freeHeading());
}

MilliMeterF64 lightSuitHeight() { return LightSuit::collisionVolume().heightMm(); }

ProjectileState makeProjectile(ProjectileKind kind, double x_mm, double y_mm, double z_mm,
                               double vz_mm_per_s) {
    ProjectileState p;
    p.id = 1;
    p.owner = 99;
    p.kind = kind;
    p.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                        exactLengthFromMm(std::llround(y_mm)),
                                        exactLengthFromMm(std::llround(z_mm))};
    p.prev_position = p.position;
    p.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s),
                                  static_cast<std::int64_t>(std::llround(vz_mm_per_s)) * (mm / s)};
    return p;
}

// --- terrain-only invariance -------------------------------------------------

// The one non-negotiable: on a single-layer map the classification the sim
// consumes is the layer-0 heightfield sample, bit for bit, at every position
// and every body height -- above the surface, exactly on it, and below it. A
// single layer also never yields a ceiling, so no new clamp can ever fire.
TEST(LayerContactTerrain, GroundIsSampleGroundBitExactAndNeverHasACeiling) {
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
                LayerContact const contact = classifyLayerContact(map, x * mm, y * mm, z);
                EXPECT_EQ(contact.ground.height_mm.numerical_value_in(mm),
                          expected.height_mm.numerical_value_in(mm))
                    << x << ", " << y << ", dz " << dz;
                EXPECT_EQ(contact.ground.normal.x, expected.normal_x) << x << ", " << y;
                EXPECT_EQ(contact.ground.normal.y, expected.normal_y) << x << ", " << y;
                EXPECT_EQ(contact.ground.normal.z, expected.normal_z) << x << ", " << y;
                EXPECT_FALSE(contact.ceiling.has_value()) << x << ", " << y << ", dz " << dz;
            }
        }
    }
}

// --- classification across layers --------------------------------------------

TEST(LayerContactCave, SupportIsTheNearestSurfaceBelowAndCeilingTheOneAbove) {
    GameMap const map = makeCaveMap();
    MilliMeterF64 const x = k_solid_x_mm * mm;
    MilliMeterF64 const y = k_solid_y_mm * mm;

    LayerContact const in_cave = classifyLayerContact(map, x, y, 2000.0 * mm);
    EXPECT_DOUBLE_EQ(in_cave.ground.height_mm.numerical_value_in(mm), k_floor_mm);
    EXPECT_DOUBLE_EQ(in_cave.ground.normal.z, 1.0);
    ASSERT_TRUE(in_cave.ceiling.has_value());
    EXPECT_DOUBLE_EQ(in_cave.ceiling->height_mm.numerical_value_in(mm), k_ceiling_mm);
    // A ceiling's baked up normal is turned to face the body beneath it.
    EXPECT_DOUBLE_EQ(in_cave.ceiling->normal.z, -1.0);

    LayerContact const on_top = classifyLayerContact(map, x, y, k_slab_top_mm * mm);
    EXPECT_DOUBLE_EQ(on_top.ground.height_mm.numerical_value_in(mm), k_slab_top_mm);
    EXPECT_FALSE(on_top.ceiling.has_value());
}

TEST(LayerContactCave, ShaftColumnHasNoSupportAboveTheFloor) {
    GameMap const map = makeCaveMap();
    LayerContact const shaft = classifyLayerContact(map, 0.0 * mm, 0.0 * mm, k_slab_top_mm * mm);
    EXPECT_DOUBLE_EQ(shaft.ground.height_mm.numerical_value_in(mm), k_floor_mm);
    EXPECT_FALSE(shaft.ceiling.has_value());
}

// The rim column is SOLID: it lines the shaft and carries the slab's walkable
// top at the same time, so it holds a body up instead of dropping it to the
// floor 5 m below.
TEST(LayerContactCave, RimColumnSupportsAtTheSlabTopNotTheFloor) {
    GameMap const map = makeCaveMap();
    MilliMeterF64 const rim_x = cellWorldMm(k_shaft_cell % k_grid - 1) * mm;
    MilliMeterF64 const rim_y = cellWorldMm(k_shaft_cell / k_grid) * mm;

    LayerContact const on_rim = classifyLayerContact(map, rim_x, rim_y, k_slab_top_mm * mm);
    EXPECT_DOUBLE_EQ(on_rim.ground.height_mm.numerical_value_in(mm), k_slab_top_mm);
    EXPECT_DOUBLE_EQ(on_rim.ground.normal.z, 1.0);
    EXPECT_FALSE(on_rim.ceiling.has_value());
}

// Under every surface in the column (a body pushed below the floor), the face
// above is what resolves it back out -- with its up normal, exactly as the
// terrain-only path did -- and the pair is completed from THERE, so the body is
// told about the gap it is about to be pushed into rather than nothing at all.
TEST(LayerContactCave, BelowEverythingResolvesAgainstTheSurfaceAbove) {
    GameMap const map = makeCaveMap();
    LayerContact const under =
        classifyLayerContact(map, k_solid_x_mm * mm, k_solid_y_mm * mm, (k_floor_mm - 500.0) * mm);
    EXPECT_DOUBLE_EQ(under.ground.height_mm.numerical_value_in(mm), k_floor_mm);
    EXPECT_DOUBLE_EQ(under.ground.normal.z, 1.0);
    ASSERT_TRUE(under.ceiling.has_value());
    EXPECT_DOUBLE_EQ(under.ceiling->height_mm.numerical_value_in(mm), k_ceiling_mm);
}

// The stand surface's normal comes from whichever layer actually bears the
// body: a tilted slab top drives the slope, not the flat floor below it.
TEST(LayerContactCave, StandSurfaceNormalComesFromTheBearingLayer) {
    GameMap map = makeCaveMap();
    double const tilt = 0.4;
    double const len = std::sqrt(tilt * tilt + 1.0);
    for (std::size_t i = 0; i < k_cells; ++i) {
        if (map.layers[2].kinds[i] != CellKind::k_surface) continue;
        map.layers[2].normals_xyz_m[i * 3 + 0] = static_cast<float>(tilt / len);
        map.layers[2].normals_xyz_m[i * 3 + 2] = static_cast<float>(1.0 / len);
    }
    LayerContact const on_top =
        classifyLayerContact(map, k_solid_x_mm * mm, k_solid_y_mm * mm, k_slab_top_mm * mm);
    EXPECT_NEAR(on_top.ground.normal.x, tilt / len, 1e-6);
    EXPECT_NEAR(on_top.ground.normal.z, 1.0 / len, 1e-6);
}

// --- the sim on a multi-layer map --------------------------------------------

TEST(LayerContactStep, BodyRestsOnTheSlabTopInsteadOfFallingToTheFloor) {
    GameMap const map = makeCaveMap();
    PlayerState state = makeAgent(k_solid_x_mm, k_solid_y_mm, k_slab_top_mm + 1500.0);
    PlayerInputState const input;
    for (int t = 0; t < 300; ++t) state = stepAgent(state, input, map);

    EXPECT_NEAR(zMm(state), k_slab_top_mm, 2.0);
    EXPECT_TRUE(state.grounded);
}

// The user-visible defect, driven through step(): a body dropped onto a shaft's
// rim rests on it, and then walking across that rim never loses the slab.
TEST(LayerContactStep, BodyRestsOnAShaftRimInsteadOfFallingThroughIt) {
    GameMap const map = makeCaveMap();
    double const rim_x_mm = cellWorldMm(k_shaft_cell % k_grid - 1);
    double const rim_y_mm = cellWorldMm(k_shaft_cell / k_grid);

    PlayerState state = makeAgent(rim_x_mm, rim_y_mm, k_slab_top_mm + 1500.0);
    PlayerInputState const input;
    for (int t = 0; t < 300; ++t) state = stepAgent(state, input, map);

    EXPECT_NEAR(zMm(state), k_slab_top_mm, 2.0);
    EXPECT_TRUE(state.grounded);
}

// Walking speed across a run of rim cells toward the shaft: the slab bears the
// body the whole way to the lip, never dropping it into the cave below.
TEST(LayerContactStep, WalkingOntoAShaftRimNeverFallsThroughTheSlab) {
    GameMap const map = makeCaveMap();
    double const start_x_mm = cellWorldMm(k_shaft_cell % k_grid - 2);
    double const rim_y_mm = cellWorldMm(k_shaft_cell / k_grid);
    // The shaft's boundary: half a cell in from the rim column that lines it.
    double const lip_x_mm = cellWorldMm(k_shaft_cell % k_grid - 1) + k_cell_size_m * 1000.0 / 2.0;

    PlayerState state = makeAgent(start_x_mm, rim_y_mm, k_slab_top_mm);
    // Free heading with the default view_yaw walks along +x, straight at the
    // shaft.
    PlayerInputState walk;
    walk.move_forward = true;
    double furthest_mm = xMm(state);
    for (int t = 0; t < 600; ++t) {
        state = stepAgent(state, walk, map);
        if (xMm(state) >= lip_x_mm) break;  // over the void: the cliff, not a bug
        furthest_mm = xMm(state);
        ASSERT_NEAR(zMm(state), k_slab_top_mm, 2.0)
            << "lost the slab at x " << furthest_mm << ", tick " << t;
        ASSERT_TRUE(state.grounded) << "left the ground at x " << furthest_mm;
    }
    // It really did cross onto the rim cell, not merely start next to it.
    EXPECT_GT(furthest_mm, lip_x_mm - k_cell_size_m * 1000.0);
}

TEST(LayerContactStep, BodyOverAHoleFallsThroughToTheFloor) {
    GameMap const map = makeCaveMap();
    PlayerState state = makeAgent(0.0, 0.0, k_slab_top_mm + 1500.0);
    PlayerInputState const input;
    bool passed_the_slab = false;
    for (int t = 0; t < 300; ++t) {
        state = stepAgent(state, input, map);
        if (zMm(state) < k_ceiling_mm) passed_the_slab = true;
    }

    EXPECT_TRUE(passed_the_slab);
    EXPECT_NEAR(zMm(state), k_floor_mm, 2.0);
    EXPECT_TRUE(state.grounded);
}

TEST(LayerContactStep, JettingBodyBonksItsHeadOnTheCeiling) {
    GameMap const map = makeCaveMap();
    PlayerState state = makeAgent(k_solid_x_mm, k_solid_y_mm, k_floor_mm);
    PlayerInputState input;
    input.jet_modifier_held = true;
    input.jump_key_held = true;  // thrust straight up

    double const head_room_mm = k_ceiling_mm - lightSuitHeight().numerical_value_in(mm);
    double highest_mm = zMm(state);
    for (int t = 0; t < 200; ++t) {
        state = stepAgent(state, input, map);
        highest_mm = std::max(highest_mm, zMm(state));
        ASSERT_LE(zMm(state), head_room_mm + 1.0) << "rose through the ceiling at tick " << t;
    }
    // It really did reach the ceiling rather than merely failing to climb.
    EXPECT_NEAR(highest_mm, head_room_mm, 2.0);
}

// The same jets, over the shaft: with the slab's faces punched out there is
// nothing to bonk, so the body climbs past the ceiling and out of the top.
TEST(LayerContactStep, JettingUpTheShaftIsNotBlocked) {
    GameMap const map = makeCaveMap();
    PlayerState state = makeAgent(0.0, 0.0, k_floor_mm);
    PlayerInputState input;
    input.jet_modifier_held = true;
    input.jump_key_held = true;

    double highest_mm = zMm(state);
    for (int t = 0; t < 200; ++t) {
        state = stepAgent(state, input, map);
        highest_mm = std::max(highest_mm, zMm(state));
    }
    EXPECT_GT(highest_mm, k_slab_top_mm);
}

// --- projectiles on a multi-layer map ----------------------------------------

TEST(LayerContactProjectile, RisingRoundStopsUnderTheCeiling) {
    GameMap const map = makeCaveMap();
    ProjectileState state =
        makeProjectile(ProjectileKind::k_test_ball, k_solid_x_mm, k_solid_y_mm, 2000.0, 20000.0);
    double const radius_mm = TestBall::collisionVolume().radiusMm().numerical_value_in(mm);

    bool bounced_down = false;
    for (int t = 0; t < 60; ++t) {
        state = stepProjectile(state, map, tickFromNanos(0));
        ASSERT_LE(zMm(state), k_ceiling_mm - radius_mm + 1.0) << "flew through the ceiling";
        if (state.velocity.z < 0 * (mm / s)) bounced_down = true;
    }
    EXPECT_TRUE(bounced_down);
}

TEST(LayerContactProjectile, NonBouncingRoundDetonatesOnTheCeiling) {
    GameMap const map = makeCaveMap();
    ProjectileState state =
        makeProjectile(ProjectileKind::k_disc, k_solid_x_mm, k_solid_y_mm, 4000.0, 20000.0);
    double const radius_mm = DiscProjectile::collisionVolume().radiusMm().numerical_value_in(mm);

    bool despawned = false;
    for (int t = 0; t < 100 && !despawned; ++t) {
        state = stepProjectile(state, map, tickFromNanos(0));
        despawned = state.should_despawn;
        ASSERT_LE(zMm(state), k_ceiling_mm - radius_mm + 1.0) << "flew through the ceiling";
    }
    EXPECT_TRUE(despawned);
}

TEST(LayerContactProjectile, FallingRoundLandsOnTheSlabTop) {
    GameMap const map = makeCaveMap();
    ProjectileState state = makeProjectile(ProjectileKind::k_test_ball, k_solid_x_mm, k_solid_y_mm,
                                           k_slab_top_mm + 4000.0, 0.0);
    double const radius_mm = TestBall::collisionVolume().radiusMm().numerical_value_in(mm);

    double lowest_mm = zMm(state);
    for (int t = 0; t < 400; ++t) {
        state = stepProjectile(state, map, tickFromNanos(0));
        lowest_mm = std::min(lowest_mm, zMm(state));
    }
    // It rests on (or bounces off) the slab top, never sinking into the slab.
    EXPECT_NEAR(lowest_mm, k_slab_top_mm + radius_mm, 2.0);
}

// A round dropped down the shaft is not stopped by the slab it passes through.
TEST(LayerContactProjectile, FallingRoundThroughTheShaftReachesTheFloor) {
    GameMap const map = makeCaveMap();
    ProjectileState state =
        makeProjectile(ProjectileKind::k_test_ball, 0.0, 0.0, k_slab_top_mm + 4000.0, 0.0);
    double const radius_mm = TestBall::collisionVolume().radiusMm().numerical_value_in(mm);

    double lowest_mm = zMm(state);
    for (int t = 0; t < 400; ++t) {
        state = stepProjectile(state, map, tickFromNanos(0));
        lowest_mm = std::min(lowest_mm, zMm(state));
    }
    EXPECT_NEAR(lowest_mm, k_floor_mm + radius_mm, 2.0);
}

// --- shaft walls -------------------------------------------------------------

Vec3<Length> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3<Length>{x_mm * mm, y_mm * mm, z_mm * mm};
}

WallFootprint lightSuitFootprint() {
    Capsule const volume = LightSuit::collisionVolume();
    return WallFootprint{volume.radiusMm(), 0.0 * mm, volume.heightMm()};
}

double lightSuitRadiusMm() {
    return LightSuit::collisionVolume().radiusMm().numerical_value_in(mm);
}

void setVelocity(PlayerState& agent, double vx, double vy, double vz) {
    agent.velocity = Vec3<ExactSpeed>{static_cast<std::int64_t>(std::llround(vx)) * (mm / s),
                                      static_cast<std::int64_t>(std::llround(vy)) * (mm / s),
                                      static_cast<std::int64_t>(std::llround(vz)) * (mm / s)};
}

// The face a rim cell presents is the shaft boundary -- half a cell in from the
// rim column, where the opening actually starts -- not the column itself.
TEST(LayerContactWall, FaceSitsOnTheShaftBoundaryNotTheRimColumn) {
    GameMap const map = makeShaftMap(k_deep_top_mm);
    WallFootprint const footprint = lightSuitFootprint();
    double const overlap_mm = 100.0;
    Vec3<Length> const straddling =
        pointAt(k_shaft_face_mm - lightSuitRadiusMm() + overlap_mm, 0.0, 20'000.0);

    double hit_t = -1.0;
    std::vector<WallContact> const contacts =
        sweepWallContacts(map, straddling, straddling, footprint, &hit_t);
    ASSERT_EQ(contacts.size(), 1U);
    EXPECT_DOUBLE_EQ(contacts.front().normal.x, -1.0);
    EXPECT_DOUBLE_EQ(contacts.front().normal.z, 0.0);
    EXPECT_NEAR(contacts.front().penetration.numerical_value_in(mm), overlap_mm, 1e-6);
    EXPECT_DOUBLE_EQ(hit_t, 0.0);
}

// The wall lines an opening; it is not a slab with thickness. A body already
// inside the solid must be left alone rather than shoved out into the shaft.
TEST(LayerContactWall, AFaceIsSolidOnlyFromTheOpeningItLines) {
    GameMap const map = makeShaftMap(k_deep_top_mm);
    Vec3<Length> const inside_the_slab = pointAt(3000.0, 0.0, 20'000.0);
    double hit_t = -1.0;
    EXPECT_TRUE(
        sweepWallContacts(map, inside_the_slab, inside_the_slab, lightSuitFootprint(), &hit_t)
            .empty());
    EXPECT_DOUBLE_EQ(hit_t, -1.0);  // untouched when nothing is met
}

// A wall face is out of reach once the body is past its z span.
TEST(LayerContactWall, FaceIsIgnoredOutsideItsZSpan) {
    GameMap const map = makeShaftMap(k_deep_top_mm);
    Vec3<Length> const under_the_shaft =
        pointAt(k_shaft_face_mm - lightSuitRadiusMm() + 100.0, 0.0, 2000.0);
    double hit_t = -1.0;
    EXPECT_TRUE(
        sweepWallContacts(map, under_the_shaft, under_the_shaft, lightSuitFootprint(), &hit_t)
            .empty());
}

// The tunneling guard, stated on the sweep itself: a motion that starts clear
// of a face and ends well PAST it is caught at the crossing, not missed for
// having no overlap at either end. Without the sweep the end pose is behind a
// one-sided face and reports nothing at all.
TEST(LayerContactWall, ASweepRightThroughAWallIsCaughtAtTheCrossing) {
    GameMap const map = makeShaftMap(k_deep_top_mm);
    WallFootprint const footprint = lightSuitFootprint();
    Vec3<Length> const start = pointAt(-1000.0, 0.0, 20'000.0);
    Vec3<Length> const end = pointAt(9000.0, 0.0, 20'000.0);  // deep inside the slab

    double sweep_hit_t = -1.0;
    std::vector<WallContact> const swept =
        sweepWallContacts(map, start, end, footprint, &sweep_hit_t);
    ASSERT_EQ(swept.size(), 1U);
    EXPECT_DOUBLE_EQ(swept.front().normal.x, -1.0);
    EXPECT_GT(sweep_hit_t, 0.0);
    EXPECT_LT(sweep_hit_t, 1.0);
    // The crossing is where the footprint first touches the face.
    double const travelled_mm = -1000.0 + 10'000.0 * sweep_hit_t;
    EXPECT_NEAR(travelled_mm, k_shaft_face_mm - lightSuitRadiusMm(), 1e-6);

    double end_only_hit_t = -1.0;
    EXPECT_TRUE(sweepWallContacts(map, end, end, footprint, &end_only_hit_t).empty());
}

// The correctness half: lateral motion out of the shaft into the slab's solid
// interior stops at the face it crossed, at any speed. The fastest case covers
// several cells of travel in one tick -- the tunneling guard.
TEST(LayerContactWall, LateralMotionIntoTheSlabIsBlockedAtEverySpeed) {
    GameMap const map = makeShaftMap(k_deep_top_mm);
    double const limit_mm = k_shaft_face_mm - lightSuitRadiusMm();
    for (double const speed : {2000.0, 40'000.0, 400'000.0}) {
        PlayerState state = makeAgent(0.0, 0.0, 20'000.0);
        setVelocity(state, speed, 0.0, 0.0);
        double furthest_mm = xMm(state);
        for (int t = 0; t < 30; ++t) {
            state = stepAgent(state, PlayerInputState{}, map);
            furthest_mm = std::max(furthest_mm, xMm(state));
        }
        EXPECT_LE(furthest_mm, limit_mm + 1.0) << "at " << speed << " mm/s";
    }
}

// A round crossing the shaft buries itself in the rim instead of flying through
// solid rock -- fired fast enough to clear the whole opening in one tick.
TEST(LayerContactWall, RoundStopsAgainstAShaftWall) {
    GameMap const map = makeShaftMap(k_deep_top_mm);
    ProjectileState state =
        makeProjectile(ProjectileKind::k_test_ball, -1500.0, 0.0, 20'000.0, 0.0);
    state.velocity = Vec3<ExactSpeed>{300'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    double const radius_mm = TestBall::collisionVolume().radiusMm().numerical_value_in(mm);

    double furthest_mm = static_cast<double>(toMillimeters(state.position.x));
    for (int t = 0; t < 30; ++t) {
        state = stepProjectile(state, map, tickFromNanos(0));
        furthest_mm = std::max(furthest_mm, static_cast<double>(toMillimeters(state.position.x)));
    }
    EXPECT_LE(furthest_mm, k_shaft_face_mm - radius_mm + 1.0);
}

// The payoff: holding ski against a shaft wall makes it the stand/ski surface,
// riding its baked horizontal normal. Releasing ski drops it -- a vertical face
// is never standable.
TEST(LayerContactWall, SkiKeyAttachesToAShaftWallAndReleasingDropsIt) {
    GameMap const map = makeShaftMap(k_deep_top_mm);
    PlayerState state = makeAgent(k_shaft_face_mm - lightSuitRadiusMm(), 0.0, 30'000.0);
    PlayerInputState ski;
    ski.ski_key_held = true;

    state = stepAgent(state, ski, map);
    EXPECT_TRUE(state.wall_supported);
    EXPECT_TRUE(state.grounded);
    EXPECT_FALSE(state.structure_supported);
    EXPECT_NEAR(state.attach_normal.x, -1.0, 1e-3);
    EXPECT_NEAR(state.attach_normal.z, 0.0, 1e-3);

    state = stepAgent(state, PlayerInputState{}, map);
    EXPECT_FALSE(state.wall_supported);
    EXPECT_FALSE(state.grounded);
}

// A floor underfoot outranks a wall beside it: standing in the shaft with ski
// held rides the floor, not the wall.
TEST(LayerContactWall, GroundUnderfootOutranksAWallBesideIt) {
    GameMap const map = makeShaftMap(k_deep_top_mm);
    PlayerState state = makeAgent(k_shaft_face_mm - lightSuitRadiusMm(), 0.0, k_floor_mm);
    PlayerInputState ski;
    ski.ski_key_held = true;

    state = stepAgent(state, ski, map);
    EXPECT_FALSE(state.wall_supported);
    EXPECT_TRUE(state.grounded);
}

// Attach and detach distances are a band, not a knife-edge: a gap between them
// holds a ride that is already on but never starts a fresh one. Pinned against
// the constants themselves, so retuning them cannot make this stale.
TEST(LayerContactWall, AttachAndDetachDistancesAreAHysteresisBand) {
    GameMap const map = makeShaftMap(k_deep_top_mm);
    WallFootprint const footprint = lightSuitFootprint();
    auto const at_gap = [&](double gap_mm, bool was_attached) {
        Vec3<Length> const position =
            pointAt(k_shaft_face_mm - lightSuitRadiusMm() - gap_mm, 0.0, 20'000.0);
        return classifyWallSupport(map, position, footprint, /*ski_held=*/true, was_attached);
    };
    ASSERT_LT(k_support_attach_mm, k_support_detach_mm);
    double const inside_the_band = 0.5 * (k_support_attach_mm + k_support_detach_mm);

    EXPECT_TRUE(at_gap(0.5 * k_support_attach_mm, false).supported);
    EXPECT_FALSE(at_gap(inside_the_band, false).supported);
    EXPECT_TRUE(at_gap(inside_the_band, true).supported);
    EXPECT_FALSE(at_gap(2.0 * k_support_detach_mm, true).supported);
}

// Walking never stands on a wall, however close: the baked normal is horizontal,
// so it can never pass the walkable-slope cutoff.
TEST(LayerContactWall, WalkingNeverStandsOnAWall) {
    GameMap const map = makeShaftMap(k_deep_top_mm);
    Vec3<Length> const touching = pointAt(k_shaft_face_mm - lightSuitRadiusMm(), 0.0, 20'000.0);
    EXPECT_FALSE(classifyWallSupport(map, touching, lightSuitFootprint(), /*ski_held=*/false,
                                     /*was_attached=*/false)
                     .supported);
    EXPECT_FALSE(classifyWallSupport(map, touching, lightSuitFootprint(), /*ski_held=*/false,
                                     /*was_attached=*/true)
                     .supported);
}

// A single-layer map has no wall cell to find, so the wall path can never fire
// on terrain: the guard the whole plan rests on, restated for this phase.
TEST(LayerContactWall, TerrainOnlyMapsHaveNoWallContactOrSupportAnywhere) {
    GameMap const map = makeTerrainMap();
    WallFootprint const footprint = lightSuitFootprint();
    std::vector<double> const axis = {-40'000.0, -12'000.0, -4000.0, -1.0, 0.0, 3333.0, 12'000.0};
    for (double const x : axis) {
        for (double const y : axis) {
            for (double const z : {-5000.0, 0.0, 5000.0}) {
                Vec3<Length> const p = pointAt(x, y, z);
                double hit_t = -1.0;
                EXPECT_TRUE(
                    sweepWallContacts(map, pointAt(-40'000.0, -40'000.0, z), p, footprint, &hit_t)
                        .empty());
                EXPECT_FALSE(classifyWallSupport(map, p, footprint, true, true).supported);
            }
        }
    }
}

// --- converging surfaces: a cavern closed by terrain, not by a wall ring -----

// The mountain's outer top, far enough above the cavern that it is never the
// face a body in the cave is meant to meet.
constexpr double k_mountain_top_mm = 41'000.0;

// Ceiling height per grid COLUMN for the converging fixtures: an 8 m cavern in
// the west narrowing eastward. `makeConvergingMap` builds the slab from one of
// these, so a test names the column it stands under rather than a height.
//
// Gap over the 1 m floor, by column: 8000, 6000, 4000, 2400, 1200, 400, 0 --
// the light suit (1.8 m) stops fitting between columns 3 and 4.
constexpr double k_touching_ceiling_mm[k_grid] = {9000.0, 7000.0, 5000.0, 3400.0,
                                                  2200.0, 1400.0, 1000.0};
// The same ramp carried past the floor, so the last two columns put the cavern
// ceiling BELOW the cave floor -- the two faces cross rather than merely touch.
constexpr double k_crossed_ceiling_mm[k_grid] = {9000.0, 7000.0, 5000.0, 3400.0,
                                                 2200.0, 600.0,  -600.0};

// Floor, a ceiling ramped by column, and a flat mountain top: the shape a map
// authored to close its cavern with rock rather than a vertical wall ring
// produces. Normals are baked from the column slope, as map_compile does, so a
// tilted ceiling arrives with the normal the sim would really see.
GameMap makeConvergingMap(double const (&ceiling_mm)[k_grid]) {
    MapLayer floor = makeLayer(static_cast<float>(k_floor_mm / 1000.0));
    MapLayer ceiling = makeLayer(0.0f);
    MapLayer top = makeLayer(static_cast<float>(k_mountain_top_mm / 1000.0));
    double const cell_mm = k_cell_size_m * 1000.0;
    for (std::size_t i = 0; i < k_cells; ++i) {
        std::size_t const ix = i % k_grid;
        ceiling.heights_m[i] = static_cast<float>(ceiling_mm[ix] / 1000.0);
        double const lo = ceiling_mm[ix > 0 ? ix - 1 : ix];
        double const hi = ceiling_mm[ix + 1 < k_grid ? ix + 1 : ix];
        double const dhdx = (hi - lo) / ((ix > 0 && ix + 1 < k_grid ? 2.0 : 1.0) * cell_mm);
        double const len = std::sqrt(dhdx * dhdx + 1.0);
        ceiling.normals_xyz_m[i * 3 + 0] = static_cast<float>(-dhdx / len);
        ceiling.normals_xyz_m[i * 3 + 2] = static_cast<float>(1.0 / len);
    }
    return makeMap({std::move(floor), std::move(ceiling), std::move(top)});
}

double columnXMm(std::size_t ix) { return cellWorldMm(ix); }

// While the cavern is still open the pair is the ordinary one: floor below,
// cavern ceiling above with its normal turned down at the body.
TEST(LayerContactConverging, AnOpenGapReportsTheCavernCeiling) {
    GameMap const map = makeConvergingMap(k_touching_ceiling_mm);
    LayerContact const contact =
        classifyLayerContact(map, columnXMm(1) * mm, 0.0 * mm, k_floor_mm * mm);
    EXPECT_DOUBLE_EQ(contact.ground.height_mm.numerical_value_in(mm), k_floor_mm);
    ASSERT_TRUE(contact.ceiling.has_value());
    EXPECT_NEAR(contact.ceiling->height_mm.numerical_value_in(mm), k_touching_ceiling_mm[1], 1e-3);
    EXPECT_LT(contact.ceiling->normal.z, 0.0);
}

// The boundary case the whole convergence rests on: where the cavern ceiling has
// descended to MEET the floor, both faces sit at exactly the body's z. Support
// takes it (the lower layer wins that tie) and the coincident face above stays
// the ceiling, so the closure keeps blocking instead of handing back the
// mountain's OUTER top 40 m of solid rock away.
TEST(LayerContactConverging, ATouchingCeilingIsStillACeiling) {
    GameMap const map = makeConvergingMap(k_touching_ceiling_mm);
    LayerContact const contact =
        classifyLayerContact(map, columnXMm(6) * mm, 0.0 * mm, k_floor_mm * mm);

    EXPECT_DOUBLE_EQ(contact.ground.height_mm.numerical_value_in(mm), k_floor_mm);
    EXPECT_DOUBLE_EQ(contact.ground.normal.z, 1.0);  // the floor's own normal, not the ceiling's
    ASSERT_TRUE(contact.ceiling.has_value());
    EXPECT_NEAR(contact.ceiling->height_mm.numerical_value_in(mm), k_touching_ceiling_mm[6], 1e-3);
    EXPECT_LT(contact.ceiling->normal.z, 0.0);  // turned to face the body under it
}

// Carried past the touch, the two faces cross and the cavern ceiling vanishes
// from the classification entirely -- it is neither ceiling (not above) nor
// support (the floor is higher). A body standing in what is geometrically solid
// rock would be told it has 40 m of headroom, which is why bakeMap now rejects a
// crossed authoring outright (MapCompileLayers.*); this pins what the sim would
// otherwise be handed.
TEST(LayerContactConverging, ACrossedCeilingDisappearsFromTheClassification) {
    GameMap const map = makeConvergingMap(k_crossed_ceiling_mm);
    LayerContact const contact =
        classifyLayerContact(map, columnXMm(6) * mm, 0.0 * mm, k_floor_mm * mm);

    EXPECT_DOUBLE_EQ(contact.ground.height_mm.numerical_value_in(mm), k_floor_mm);
    ASSERT_TRUE(contact.ceiling.has_value());
    EXPECT_DOUBLE_EQ(contact.ceiling->height_mm.numerical_value_in(mm), k_mountain_top_mm);
}

// The inversion the crossing creates: below BOTH faces the lowest surface above
// is the crossed ceiling, so it is handed back as `ground` with its up normal.
// A body pushed under the floor there is resolved up to a face 1.6 m BELOW the
// floor and left under it, instead of being returned to the floor. The reason
// the crossed shape is rejected at bake time rather than defended against here:
// from a face alone there is nothing to tell it apart from a legal stack.
TEST(LayerContactConverging, UnderACrossedCeilingItActsAsGroundBelowTheFloor) {
    GameMap const map = makeConvergingMap(k_crossed_ceiling_mm);
    LayerContact const contact = classifyLayerContact(map, columnXMm(6) * mm, 0.0 * mm,
                                                      (k_crossed_ceiling_mm[6] - 900.0) * mm);

    EXPECT_NEAR(contact.ground.height_mm.numerical_value_in(mm), k_crossed_ceiling_mm[6], 1e-3);
    EXPECT_GT(contact.ground.normal.z, 0.0);
    EXPECT_LT(contact.ground.height_mm.numerical_value_in(mm), k_floor_mm);
    // And the floor, which ought to BE the ground, comes back as the ceiling.
    ASSERT_TRUE(contact.ceiling.has_value());
    EXPECT_DOUBLE_EQ(contact.ceiling->height_mm.numerical_value_in(mm), k_floor_mm);
}

// The ordering the clamp relies on, exercised where the gap is genuinely
// shorter than the body: the ceiling clamp pushes the head down, the ground
// snap puts the feet back on the floor, and the result is a fixed point -- no
// pinch, no per-tick fight, no ejection.
TEST(LayerContactConvergingStep, ABodyTallerThanTheGapRestsStablyOnTheFloor) {
    GameMap const map = makeConvergingMap(k_touching_ceiling_mm);
    PlayerState state = makeAgent(columnXMm(5), 0.0, k_floor_mm);
    PlayerInputState const input;
    for (int t = 0; t < 120; ++t) state = stepAgent(state, input, map);

    EXPECT_NEAR(zMm(state), k_floor_mm, 2.0);
    EXPECT_TRUE(state.grounded);
    // A fixed point, not an oscillation: another 60 ticks move it nowhere.
    double const settled_z = zMm(state);
    double const settled_x = xMm(state);
    for (int t = 0; t < 60; ++t) {
        state = stepAgent(state, input, map);
        ASSERT_DOUBLE_EQ(zMm(state), settled_z) << "z oscillates in the pinch at tick " << t;
        ASSERT_DOUBLE_EQ(xMm(state), settled_x) << "x drifts in the pinch at tick " << t;
    }
}

// Where the ceiling's descent leaves the body no room, expressed in the fixture
// itself: the x at which the cavern gap has narrowed to exactly a light suit,
// on the ramp between columns 3 and 4. Past it the column is solid rock.
double pinchFitXMm() {
    double const fitting_ceiling_mm = k_floor_mm + lightSuitHeight().numerical_value_in(mm);
    double const span = k_touching_ceiling_mm[3] - k_touching_ceiling_mm[4];
    return columnXMm(3) +
           (k_touching_ceiling_mm[3] - fitting_ceiling_mm) / span * k_cell_size_m * 1000.0;
}

// The finding that decides whether terrain can close a cavern at all: walking at
// the pinch is blocked, by the ceiling's own tilt, exactly where the gap stops
// admitting the body -- and stays blocked, without ever being squeezed under the
// floor on the way.
TEST(LayerContactConvergingStep, WalkingIntoThePinchStopsWhereTheBodyStopsFitting) {
    GameMap const map = makeConvergingMap(k_touching_ceiling_mm);
    PlayerState state = makeAgent(columnXMm(1), 0.0, k_floor_mm);
    PlayerInputState walk;
    walk.move_forward = true;  // free heading's default view_yaw walks along +x
    for (int t = 0; t < 600; ++t) {
        state = stepAgent(state, walk, map);
        ASSERT_GE(zMm(state), k_floor_mm - 2.0) << "squeezed below the floor at tick " << t;
        ASSERT_LE(xMm(state), pinchFitXMm() + 2.0) << "walked into the rock at tick " << t;
    }

    EXPECT_NEAR(xMm(state), pinchFitXMm(), 2.0);
    EXPECT_NEAR(zMm(state), k_floor_mm, 2.0);
    EXPECT_TRUE(state.grounded);

    // Blocked AND still: a body leaning on the closure must not creep or buzz.
    double const settled_x = xMm(state);
    double const settled_z = zMm(state);
    for (int t = 0; t < 240; ++t) {
        state = stepAgent(state, walk, map);
        ASSERT_DOUBLE_EQ(xMm(state), settled_x) << "creeps into the closure at tick " << t;
        ASSERT_DOUBLE_EQ(zMm(state), settled_z) << "z buzzes at the closure at tick " << t;
    }
}

// And it stops in open cavern, not in rock: the classification at the settled
// pose still has the cavern ceiling overhead, one body height up, rather than
// the mountain's outer top 40 m away.
TEST(LayerContactConvergingStep, TheBodyStopsWithTheCavernCeilingStillOverhead) {
    GameMap const map = makeConvergingMap(k_touching_ceiling_mm);
    PlayerState state = makeAgent(columnXMm(1), 0.0, k_floor_mm);
    PlayerInputState walk;
    walk.move_forward = true;
    for (int t = 0; t < 600; ++t) state = stepAgent(state, walk, map);

    LayerContact const contact =
        classifyLayerContact(map, state.position.x, state.position.y, state.position.z);
    ASSERT_TRUE(contact.ceiling.has_value());
    EXPECT_NEAR(contact.ceiling->height_mm.numerical_value_in(mm),
                k_floor_mm + lightSuitHeight().numerical_value_in(mm), 2.0);
}

// The same closure seen vertically: standing on the touch column, where the
// cavern ceiling has reached the floor, jets have nothing to climb into. The
// coincident face is still the ceiling, so the head clamp holds the body on the
// floor for as long as the energy lasts.
TEST(LayerContactConvergingStep, JettingWhereTheCavernHasClosedGoesNowhere) {
    GameMap const map = makeConvergingMap(k_touching_ceiling_mm);
    PlayerState state = makeAgent(columnXMm(6), 0.0, k_floor_mm);
    PlayerInputState input;
    input.jet_modifier_held = true;
    input.jump_key_held = true;

    double highest_mm = zMm(state);
    for (int t = 0; t < 200; ++t) {
        state = stepAgent(state, input, map);
        highest_mm = std::max(highest_mm, zMm(state));
    }
    EXPECT_NEAR(highest_mm, k_floor_mm, 2.0);

    // What holds it there: the closed column's own coincident ceiling.
    LayerContact const closed =
        classifyLayerContact(map, columnXMm(6) * mm, 0.0 * mm, k_floor_mm * mm);
    EXPECT_DOUBLE_EQ(closed.ground.height_mm.numerical_value_in(mm), k_floor_mm);
    ASSERT_TRUE(closed.ceiling.has_value());
    EXPECT_NEAR(closed.ceiling->height_mm.numerical_value_in(mm), k_touching_ceiling_mm[6], 1e-3);
}

// The counterpart to the block: a body that is ALREADY inside a column too tight
// for it is held where it is, not flung out. A closure refuses to be entered; it
// never ejects, because the ground snap would fight any downward push anyway.
TEST(LayerContactConvergingStep, ABodyInsideTheClosureIsHeldNotEjected) {
    GameMap const map = makeConvergingMap(k_touching_ceiling_mm);
    PlayerState state = makeAgent(columnXMm(5), 0.0, k_floor_mm);
    PlayerInputState walk;
    walk.move_forward = true;  // pushing further into the narrowing, not out
    for (int t = 0; t < 120; ++t) state = stepAgent(state, walk, map);

    EXPECT_NEAR(xMm(state), columnXMm(5), 2.0);
    EXPECT_NEAR(zMm(state), k_floor_mm, 2.0);
    EXPECT_TRUE(state.grounded);
}

}  // namespace
}  // namespace fpsz
