#include "src/fpsz/physics/physics_world.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {
namespace {

// A tiny flat map, just enough for step()-level tests that don't care
// about terrain shape.
GameMap makeFlatTestMap() {
    GameMap map;
    map.m_width_m = 100.0;
    map.m_depth_m = 100.0;
    map.m_cell_size_m = 50.0;
    MapLayer layer;
    layer.m_grid_width = 2;
    layer.m_grid_height = 2;
    layer.m_heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.m_normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.m_layers.push_back(layer);
    return map;
}

// A linear, tilted plane: height(x,y) = 0.05*x + 0.08*y (meters, x/y in
// meters). The gradient has *both* x and y components, so a slice along
// pure x will experience a real sideways (y-direction) slope force --
// exactly the case that drifted the player off the line before the
// position/velocity projection fix.
GameMap makeTiltedTestMap() {
    GameMap map;
    map.m_width_m = 200.0;
    map.m_depth_m = 200.0;
    map.m_cell_size_m = 100.0;
    MapLayer layer;
    layer.m_grid_width = 3;
    layer.m_grid_height = 3;
    layer.m_heights_m.resize(9);
    layer.m_normals_xyz_m.resize(27);
    // Steep on purpose: a gentle slope's per-tick tangential nudge from
    // gravity is small enough that stiction (intentionally strong below
    // 3 m/s, to kill residual creep) can legitimately hold the player at
    // rest -- that's correct behavior, not a bug, but it would make this
    // test's "did it actually move" sanity check meaningless.
    constexpr double k_slope_x = 1.5;
    constexpr double k_slope_y = 2.0;
    const double normal_len = std::sqrt(k_slope_x * k_slope_x + k_slope_y * k_slope_y + 1.0);
    for (int iy = 0; iy < 3; ++iy) {
        const double y = -100.0 + iy * 100.0;
        for (int ix = 0; ix < 3; ++ix) {
            const double x = -100.0 + ix * 100.0;
            const std::size_t idx = static_cast<std::size_t>(iy) * 3 + ix;
            layer.m_heights_m[idx] = static_cast<float>(k_slope_x * x + k_slope_y * y);
            layer.m_normals_xyz_m[idx * 3 + 0] = static_cast<float>(-k_slope_x / normal_len);
            layer.m_normals_xyz_m[idx * 3 + 1] = static_cast<float>(-k_slope_y / normal_len);
            layer.m_normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / normal_len);
        }
    }
    map.m_layers.push_back(layer);
    return map;
}

// A linear plane tilted purely in x: height(x,y) = kSlope*x. Unlike
// MakeTiltedTestMap (whose gradient has both x and y components, on
// purpose, to test the slice-projection fix), a slice exactly along x
// here experiences a slope force *entirely* within the slice -- no
// cross-coupling into y to muddy an uphill-vs-downhill comparison.
GameMap makeXTiltedTestMap() {
    GameMap map;
    map.m_width_m = 200.0;
    map.m_depth_m = 200.0;
    map.m_cell_size_m = 100.0;
    MapLayer layer;
    layer.m_grid_width = 3;
    layer.m_grid_height = 3;
    layer.m_heights_m.resize(9);
    layer.m_normals_xyz_m.resize(27);
    constexpr double k_slope = 0.3;
    const double normal_len = std::sqrt(k_slope * k_slope + 1.0);
    for (int iy = 0; iy < 3; ++iy) {
        for (int ix = 0; ix < 3; ++ix) {
            const double x = -100.0 + ix * 100.0;
            const std::size_t idx = static_cast<std::size_t>(iy) * 3 + ix;
            layer.m_heights_m[idx] = static_cast<float>(k_slope * x);
            layer.m_normals_xyz_m[idx * 3 + 0] = static_cast<float>(-k_slope / normal_len);
            layer.m_normals_xyz_m[idx * 3 + 1] = 0.0f;
            layer.m_normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / normal_len);
        }
    }
    map.m_layers.push_back(layer);
    return map;
}

// A smooth, parabolic half-pipe: height(x,y) = kUShapeCoeff*x^2 (meters),
// flat in y -- for testing energy conservation as gravity carries the
// player through a direction change rather than just down one constant
// slope. Deliberately curved rather than a sharp V: a kinked trough has
// a *discontinuous* normal right at the bottom, exactly where speed (and
// therefore the impact dissipated by resolveImpactVelocity if the
// integrator's straight-line step over one tick doesn't land exactly on
// the new slope) peaks -- a real half-pipe doesn't have a seam, and
// testing against one would conflate "skiing friction is too high" with
// "the test track itself has an artificial energy sink".
constexpr double k_u_shape_coeff = 0.0125;  // height(40m) = 20m

GameMap makeUShapedTestMap() {
    GameMap map;
    map.m_width_m = 160.0;
    map.m_depth_m = 20.0;
    map.m_cell_size_m = 2.0;
    constexpr int k_grid_width = 81;  // -80..80m in 2m steps
    constexpr int k_grid_height = 3;
    MapLayer layer;
    layer.m_grid_width = k_grid_width;
    layer.m_grid_height = k_grid_height;
    layer.m_heights_m.resize(k_grid_width * k_grid_height);
    layer.m_normals_xyz_m.resize(k_grid_width * k_grid_height * 3);
    for (int iy = 0; iy < k_grid_height; ++iy) {
        for (int ix = 0; ix < k_grid_width; ++ix) {
            const double x = -80.0 + ix * 2.0;
            const double slope = 2.0 * k_u_shape_coeff * x;  // dheight/dx
            const double normal_len = std::sqrt(slope * slope + 1.0);
            const std::size_t idx = static_cast<std::size_t>(iy) * k_grid_width + ix;
            layer.m_heights_m[idx] = static_cast<float>(k_u_shape_coeff * x * x);
            layer.m_normals_xyz_m[idx * 3 + 0] = static_cast<float>(-slope / normal_len);
            layer.m_normals_xyz_m[idx * 3 + 1] = 0.0f;
            layer.m_normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / normal_len);
        }
    }
    map.m_layers.push_back(layer);
    return map;
}

double length(const Vec3d& v) { return std::sqrt(dot(v, v)); }

Vec3d normalizedForTest(const Vec3d& v) {
    const double len = length(v);
    return len > 1e-9 ? v * (1.0 / len) : Vec3d{};
}

Vec3d cross(const Vec3d& a, const Vec3d& b) {
    return Vec3d{a.m_y * b.m_z - a.m_z * b.m_y, a.m_z * b.m_x - a.m_x * b.m_z,
                 a.m_x * b.m_y - a.m_y * b.m_x};
}

// Builds a velocity hitting `normal` at sin(impact angle)=s (0=grazing,
// 1=head-on), moving in the `tangent` direction tangentially. `normal`
// and `tangent` must be orthogonal unit vectors.
Vec3d makeImpactVelocity(const Vec3d& normal, const Vec3d& tangent, double speed, double s) {
    const double cos_theta = std::sqrt(std::max(0.0, 1.0 - s * s));
    return tangent * (speed * cos_theta) - normal * (speed * s);
}

struct Surface {
    Vec3d m_normal;
    Vec3d m_tangent;  // orthogonal to normal
};

std::vector<Surface> testSurfaces() {
    const Vec3d diagonal_normal = normalizedForTest(Vec3d{1.0, 2.0, 3.0});
    return {
        {Vec3d{0, 0, 1}, Vec3d{1, 0, 0}},                     // flat ground
        {Vec3d{1, 0, 0}, Vec3d{0, 0, 1}},                     // a vertical wall
        {normalizedForTest(Vec3d{1, 0, 1}), Vec3d{0, 1, 0}},  // 45-degree slope
        {diagonal_normal,
         normalizedForTest(cross(diagonal_normal, Vec3d{0, 1, 0}))},  // arbitrary 3D
    };
}

}  // namespace

// The bug this guards against: an earlier version of resolveImpactVelocity
// summed speed deltas directly across what were orthogonal velocity
// components, which could produce a resultant speed *larger* than the
// incoming speed at intermediate impact angles -- i.e. landing could make
// you faster. This sweeps angles, speeds, and surface orientations
// (including non-axis-aligned 3D normals, which can't be checked visually
// in this 2D-rendered PoC) to verify that never happens.
TEST(ResolveImpactVelocityTest, NeverIncreasesSpeed) {
    const std::vector<double> speeds = {10.0, 100.0, 1000.0, 5000.0, 20000.0};

    for (const Surface& surface : testSurfaces()) {
        for (double speed : speeds) {
            for (int i = 0; i <= 20; ++i) {
                const double s = static_cast<double>(i) / 20.0;  // sweep 0..1
                const Vec3d incoming =
                    makeImpactVelocity(surface.m_normal, surface.m_tangent, speed, s);
                const Vec3d result = resolveImpactVelocity(incoming, surface.m_normal);

                const double incoming_speed = length(incoming);
                const double result_speed = length(result);
                EXPECT_LE(result_speed, incoming_speed + 1e-6)
                    << "speed increased after impact: s=" << s
                    << " incoming_speed=" << incoming_speed << " result_speed=" << result_speed;
            }
        }
    }
}

TEST(ResolveImpactVelocityTest, HeadOnImpactRetainsExactlyTheBounceFraction) {
    const Vec3d normal{0, 0, 1};
    const Vec3d incoming{0, 0, -1000.0};  // straight down: pure perpendicular impact

    const Vec3d result = resolveImpactVelocity(incoming, normal);

    EXPECT_NEAR(length(result), 1000.0 * k_impact_bounce_fraction, 1e-6);
    EXPECT_NEAR(result.m_x, 0.0, 1e-6);
    EXPECT_NEAR(result.m_y, 0.0, 1e-6);
    EXPECT_GT(result.m_z, 0.0);  // bounced back outward, along +normal
}

TEST(ResolveImpactVelocityTest, NotMovingIntoSurfaceIsUnchanged) {
    const Vec3d normal{0, 0, 1};
    const Vec3d incoming{500.0, 0.0, 100.0};  // moving away from the surface

    const Vec3d result = resolveImpactVelocity(incoming, normal);

    EXPECT_DOUBLE_EQ(result.m_x, incoming.m_x);
    EXPECT_DOUBLE_EQ(result.m_y, incoming.m_y);
    EXPECT_DOUBLE_EQ(result.m_z, incoming.m_z);
}

TEST(ResolveImpactVelocityTest, GrazingImpactPreservesMostSpeed) {
    const Vec3d normal{0, 0, 1};
    const Vec3d tangent{1, 0, 0};
    const Vec3d incoming = makeImpactVelocity(normal, tangent, 5000.0, 0.02);  // near-grazing

    const Vec3d result = resolveImpactVelocity(incoming, normal);

    EXPECT_GT(length(result), 5000.0 * 0.95);
}

TEST(ResolveImpactVelocityTest, PreservesTangentialDirection) {
    const Vec3d normal{0, 0, 1};
    const Vec3d tangent{0, 1, 0};
    const Vec3d incoming = makeImpactVelocity(normal, tangent, 4000.0, 0.5);

    const Vec3d result = resolveImpactVelocity(incoming, normal);

    EXPECT_GT(result.m_y, 0.0);  // still along +tangent, not flipped/rotated
    EXPECT_NEAR(result.m_x, 0.0, 1e-6);
}

TEST(ResolveImpactVelocityTest, WorksForArbitraryThreeDimensionalNormals) {
    const Vec3d normal = normalizedForTest(Vec3d{1.0, 2.0, 3.0});
    const Vec3d tangent = normalizedForTest(cross(normal, Vec3d{0, 1, 0}));
    const Vec3d incoming = makeImpactVelocity(normal, tangent, 8000.0, 0.6);

    const Vec3d result = resolveImpactVelocity(incoming, normal);

    EXPECT_LE(length(result), 8000.0 + 1e-6);
    EXPECT_GT(length(result), 0.0);
}

// Regression test: a wall hit must never touch vertical (falling)
// motion. resolveImpactVelocity's tangential plane for a horizontal
// normal spans both the other horizontal axis *and* all of z, so
// feeding it the raw 3D velocity would bleed horizontal impact energy
// into fall speed -- this is the bug behind "sticks to the wall instead
// of falling".
TEST(ResolveWallImpactTest, NeverChangesVerticalSpeed) {
    const Vec3d wall_normal{1, 0, 0};
    const std::vector<double> fall_speeds = {0.0, -10.0, -500.0, -5000.0};
    const std::vector<double> inward_speeds = {1.0, 100.0, 2000.0, 20000.0};

    for (double vz : fall_speeds) {
        for (double inward : inward_speeds) {
            const Vec3d incoming{-inward, 0.0, vz};  // moving into the wall, falling at vz
            const Vec3d result = resolveWallImpact(incoming, wall_normal);
            EXPECT_DOUBLE_EQ(result.m_z, vz) << "inward=" << inward << " vz=" << vz;
        }
    }
}

TEST(ResolveWallImpactTest, StillResolvesHorizontalComponent) {
    const Vec3d wall_normal{1, 0, 0};
    const Vec3d incoming{-2000.0, 300.0, -500.0};  // into the wall, sliding in y, falling

    const Vec3d result = resolveWallImpact(incoming, wall_normal);

    EXPECT_GT(result.m_x, -2000.0);  // inward speed reduced (bounced/dissipated), not increased
    EXPECT_DOUBLE_EQ(result.m_z, -500.0);
    EXPECT_LE(std::sqrt(result.m_x * result.m_x + result.m_y * result.m_y),
              std::sqrt(2000.0 * 2000.0 + 300.0 * 300.0) + 1e-6);
}

// Regression test: kZeroVelocityThresholdMmPerSecond must stay well
// below gravity's per-tick contribution (kGravityMmPerSecond2 *
// kPhysicsTickSeconds = 98.1 mm/s), or free-fall starting from rest gets
// hard-zeroed back to 0 every tick before it can build up any speed --
// falling in a sawtooth of ~1mm steps forever instead of accelerating.
TEST(StepTest, FreeFallAcceleratesFromRest) {
    const GameMap map = makeFlatTestMap();
    PlayerState state;
    state.m_position = Vec3i{0, 0, 5000};  // 5m up, clear of the ground
    const PlayerInputState input;          // nothing held

    for (int i = 0; i < 5; ++i) {
        state = step(state, input, map);
    }

    // 5 ticks of ~-98.1 mm/s each ~= -490 mm/s; generous margin for drag.
    EXPECT_LT(state.m_velocity.m_z, -300);
}

// Regression test: stiction's extra deceleration doesn't vanish as v->0
// (that's the point), so naively integrating it for a full tick could
// decelerate *past* zero into the opposite direction -- then do the same
// thing in reverse next tick, forever. That shows up as speed toggling
// at high frequency around zero instead of settling. With the fix
// (clamping so a tick can't remove more speed than currently exists),
// this should settle to exactly zero quickly.
TEST(StepTest, StictionSettlesWithoutOscillating) {
    const GameMap map = makeFlatTestMap();
    PlayerState state;
    state.m_position = Vec3i{0, 0, 0};
    state.m_velocity = Vec3iVel{50, 0, 0};  // small residual creep, no input held
    const PlayerInputState input;

    for (int i = 0; i < 50; ++i) {
        state = step(state, input, map);
    }

    EXPECT_EQ(state.m_velocity.m_x, 0);
    EXPECT_EQ(state.m_velocity.m_y, 0);
    EXPECT_EQ(state.m_velocity.m_z, 0);
}

// Slice.direction reorients what "left/right" means in world space (so
// the playable slice through the map can be any angle, not just along
// the x-axis) without changing the physics itself -- this checks
// running actually follows it.
TEST(StepTest, RunningFollowsSliceDirection) {
    const GameMap map = makeFlatTestMap();
    PlayerState state;
    state.m_position = Vec3i{0, 0, 0};
    PlayerInputState input;
    input.m_move_right = true;

    const Slice slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};  // "right" now means world +y

    for (int i = 0; i < 50; ++i) {
        state = step(state, input, map, slice);
    }

    EXPECT_GT(state.m_position.m_y, 1000);
    EXPECT_NEAR(static_cast<double>(state.m_position.m_x), 0.0, 1.0);
}

// Regression test for "ego moves visually below or above ground since
// the ground it is experiencing is not the drawn one": on a plane tilted
// in *both* x and y, an x-aligned slice still has a real y-direction
// slope force pushing the player sideways. Without projecting back onto
// the line every tick, that drifts the player off it -- and the 2D
// renderer (which only ever draws the ground along the ideal line) goes
// out of sync with where the player actually is. The slice must be a
// hard constraint, not just a preferred control direction.
TEST(StepTest, PositionStaysExactlyOnAngledSlice) {
    const GameMap map = makeTiltedTestMap();
    PlayerState state;
    state.m_position = Vec3i{0, 0, 50};  // just above the tilted surface at (0,0)
    const PlayerInputState input;        // nothing held -- gravity + the slope do the work

    const Slice slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};  // along x, through the origin

    for (int i = 0; i < 200; ++i) {
        state = step(state, input, map, slice);
        EXPECT_EQ(state.m_position.m_y, 0) << "tick " << i;
        EXPECT_EQ(state.m_velocity.m_y, 0) << "tick " << i;
    }

    // Sanity check that the slope actually did something (the player
    // should have slid some distance along x), so this isn't just
    // trivially passing because nothing moved at all.
    EXPECT_NE(state.m_position.m_x, 0);
}

// Regression test for the refactor's "forces primary, gravity always
// applies, making it harder to go up than down" goal: running uphill
// (same leg-drive accel as running downhill) must cover less ground in
// the same time, since gravity's tangential component continuously
// opposes it, while the same component assists running downhill.
TEST(StepTest, RunningUphillCoversLessGroundThanDownhill) {
    const GameMap map = makeXTiltedTestMap();
    // height(x,y) = 0.3*x, so +x is uphill, -x is downhill.
    const Slice slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};

    PlayerState uphill;
    uphill.m_position = Vec3i{0, 0, 0};
    PlayerInputState run_uphill;
    run_uphill.m_move_right = true;  // along +slice.direction == +x == uphill

    PlayerState downhill;
    downhill.m_position = Vec3i{0, 0, 0};
    PlayerInputState run_downhill;
    run_downhill.m_move_left = true;  // -x == downhill

    for (int i = 0; i < 150; ++i) {
        uphill = step(uphill, run_uphill, map, slice);
        downhill = step(downhill, run_downhill, map, slice);
    }

    EXPECT_LT(std::abs(uphill.m_position.m_x), std::abs(downhill.m_position.m_x));
}

// Regression test: skiing must never stiction-stand. Starting from rest
// with only the ski key held (no movement key, so this is the
// omnidirectional case, which always gets near-zero friction -- no
// drive is held, so there's no exploit to gate against), stiction's
// strong v->0 decel must not be able to overpower gravity's slope pull
// and hold the player at rest forever -- that would contradict skiing's
// "no stiction etc." requirement.
TEST(StepTest, SkiingWithoutDirectionDoesNotStickViaStiction) {
    const GameMap map = makeXTiltedTestMap();  // height = 0.3*x
    PlayerState state;
    state.m_position = Vec3i{0, 0, 0};
    PlayerInputState input;
    input.m_ski_key_held = true;  // omnidirectional: no movement key held

    for (int i = 0; i < 300; ++i) {
        state = step(state, input, map);
    }

    const double speed =
        std::sqrt(static_cast<double>(state.m_velocity.m_x) * state.m_velocity.m_x +
                  static_cast<double>(state.m_velocity.m_y) * state.m_velocity.m_y +
                  static_cast<double>(state.m_velocity.m_z) * state.m_velocity.m_z);
    EXPECT_GT(speed, 100.0) << "stiction held the skiing player at rest";
}

// Regression test for the omnidirectional-skiing-friction fix: skiing
// with no direction held -- just gravity -- through a half-pipe should
// be nearly energy-conserving, like a real frictionless slide, not
// nearly stalled by full ground friction the moment speed drops below
// kSkiMinSpeedMmPerSecond (which is what happened before this fix, and
// is exactly the bug report this reproduces: "omni skiing downhill never
// gets above 0.m_x m/s" and "dead stop going uphill under 8m/s"). Drop
// from one side and check (a) speed near the bottom is clearly
// non-trivial, well above the old ~0.m_x m/s symptom, and (b) the climb up
// the far side nearly reaches the starting height (some loss to air
// drag/the small ski friction coefficient is expected, but it shouldn't
// be dramatic).
TEST(StepTest, OmniSkiingThroughUShapeNearlyConservesEnergy) {
    const GameMap map = makeUShapedTestMap();  // height = 0.0125*x^2, bottom at x=0
    const double start_height_m = 20.0;
    const Millimeters start_x_mm =
        static_cast<Millimeters>(-std::sqrt(start_height_m / k_u_shape_coeff) * 1000.0);

    PlayerState state;
    state.m_position = Vec3i{start_x_mm, 0, static_cast<Millimeters>(start_height_m * 1000.0)};
    PlayerInputState input;
    input.m_ski_key_held = true;  // omnidirectional: no movement key held

    const Slice slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};

    double max_speed_near_bottom = 0.0;
    double max_height_on_far_side_mm = 0.0;
    for (int i = 0; i < 3000; ++i) {
        state = step(state, input, map, slice);
        const double speed =
            std::sqrt(static_cast<double>(state.m_velocity.m_x) * state.m_velocity.m_x +
                      static_cast<double>(state.m_velocity.m_y) * state.m_velocity.m_y +
                      static_cast<double>(state.m_velocity.m_z) * state.m_velocity.m_z);
        if (std::abs(state.m_position.m_x) < 3000) {
            max_speed_near_bottom = std::max(max_speed_near_bottom, speed);
        }
        if (state.m_position.m_x > 5000) {  // clearly on the far side
            max_height_on_far_side_mm =
                std::max(max_height_on_far_side_mm, static_cast<double>(state.m_position.m_z));
        }
    }

    EXPECT_GT(max_speed_near_bottom, 1000.0) << "speed at the bottom should clearly exceed 1 m/s";
    // Should climb most of the way back up -- allow real loss to air
    // drag/ski friction, but it shouldn't be left far short.
    EXPECT_GT(max_height_on_far_side_mm, start_height_m * 1000.0 * 0.7);
}

}  // namespace fpsz
