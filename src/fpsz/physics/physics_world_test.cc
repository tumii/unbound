#include "src/fpsz/physics/physics_world.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {
namespace {

// A tiny flat map, just enough for step()-level tests that don't care
// about terrain shape.
GameMap MakeFlatTestMap() {
    GameMap map;
    map.width_m = 100.0;
    map.depth_m = 100.0;
    map.cell_size_m = 50.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);
    return map;
}

// A linear, tilted plane: height(x,y) = 0.05*x + 0.08*y (meters, x/y in
// meters). The gradient has *both* x and y components, so a slice along
// pure x will experience a real sideways (y-direction) slope force --
// exactly the case that drifted the player off the line before the
// position/velocity projection fix.
GameMap MakeTiltedTestMap() {
    GameMap map;
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.cell_size_m = 100.0;
    MapLayer layer;
    layer.grid_width = 3;
    layer.grid_height = 3;
    layer.heights_m.resize(9);
    layer.normals_xyz_m.resize(27);
    // Steep on purpose: a gentle slope's per-tick tangential nudge from
    // gravity is small enough that stiction (intentionally strong below
    // 3 m/s, to kill residual creep) can legitimately hold the player at
    // rest -- that's correct behavior, not a bug, but it would make this
    // test's "did it actually move" sanity check meaningless.
    constexpr double kSlopeX = 1.5;
    constexpr double kSlopeY = 2.0;
    const double normal_len = std::sqrt(kSlopeX * kSlopeX + kSlopeY * kSlopeY + 1.0);
    for (int iy = 0; iy < 3; ++iy) {
        const double y = -100.0 + iy * 100.0;
        for (int ix = 0; ix < 3; ++ix) {
            const double x = -100.0 + ix * 100.0;
            const std::size_t idx = static_cast<std::size_t>(iy) * 3 + ix;
            layer.heights_m[idx] = static_cast<float>(kSlopeX * x + kSlopeY * y);
            layer.normals_xyz_m[idx * 3 + 0] = static_cast<float>(-kSlopeX / normal_len);
            layer.normals_xyz_m[idx * 3 + 1] = static_cast<float>(-kSlopeY / normal_len);
            layer.normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / normal_len);
        }
    }
    map.layers.push_back(layer);
    return map;
}

double Length(const Vec3d& v) { return std::sqrt(Dot(v, v)); }

Vec3d NormalizedForTest(const Vec3d& v) {
    const double len = Length(v);
    return len > 1e-9 ? v * (1.0 / len) : Vec3d{};
}

Vec3d Cross(const Vec3d& a, const Vec3d& b) {
    return Vec3d{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// Builds a velocity hitting `normal` at sin(impact angle)=s (0=grazing,
// 1=head-on), moving in the `tangent` direction tangentially. `normal`
// and `tangent` must be orthogonal unit vectors.
Vec3d MakeImpactVelocity(const Vec3d& normal, const Vec3d& tangent, double speed, double s) {
    const double cos_theta = std::sqrt(std::max(0.0, 1.0 - s * s));
    return tangent * (speed * cos_theta) - normal * (speed * s);
}

struct Surface {
    Vec3d normal;
    Vec3d tangent;  // orthogonal to normal
};

std::vector<Surface> TestSurfaces() {
    const Vec3d diagonal_normal = NormalizedForTest(Vec3d{1.0, 2.0, 3.0});
    return {
        {Vec3d{0, 0, 1}, Vec3d{1, 0, 0}},                            // flat ground
        {Vec3d{1, 0, 0}, Vec3d{0, 0, 1}},                            // a vertical wall
        {NormalizedForTest(Vec3d{1, 0, 1}), Vec3d{0, 1, 0}},         // 45-degree slope
        {diagonal_normal, NormalizedForTest(Cross(diagonal_normal, Vec3d{0, 1, 0}))},  // arbitrary 3D
    };
}

}  // namespace

// The bug this guards against: an earlier version of ResolveImpactVelocity
// summed speed deltas directly across what were orthogonal velocity
// components, which could produce a resultant speed *larger* than the
// incoming speed at intermediate impact angles -- i.e. landing could make
// you faster. This sweeps angles, speeds, and surface orientations
// (including non-axis-aligned 3D normals, which can't be checked visually
// in this 2D-rendered PoC) to verify that never happens.
TEST(ResolveImpactVelocityTest, NeverIncreasesSpeed) {
    const std::vector<double> speeds = {10.0, 100.0, 1000.0, 5000.0, 20000.0};

    for (const Surface& surface : TestSurfaces()) {
        for (double speed : speeds) {
            for (int i = 0; i <= 20; ++i) {
                const double s = static_cast<double>(i) / 20.0;  // sweep 0..1
                const Vec3d incoming =
                    MakeImpactVelocity(surface.normal, surface.tangent, speed, s);
                const Vec3d result = ResolveImpactVelocity(incoming, surface.normal);

                const double incoming_speed = Length(incoming);
                const double result_speed = Length(result);
                EXPECT_LE(result_speed, incoming_speed + 1e-6)
                    << "speed increased after impact: s=" << s << " incoming_speed="
                    << incoming_speed << " result_speed=" << result_speed;
            }
        }
    }
}

TEST(ResolveImpactVelocityTest, HeadOnImpactRetainsExactlyTheBounceFraction) {
    const Vec3d normal{0, 0, 1};
    const Vec3d incoming{0, 0, -1000.0};  // straight down: pure perpendicular impact

    const Vec3d result = ResolveImpactVelocity(incoming, normal);

    EXPECT_NEAR(Length(result), 1000.0 * kImpactBounceFraction, 1e-6);
    EXPECT_NEAR(result.x, 0.0, 1e-6);
    EXPECT_NEAR(result.y, 0.0, 1e-6);
    EXPECT_GT(result.z, 0.0);  // bounced back outward, along +normal
}

TEST(ResolveImpactVelocityTest, NotMovingIntoSurfaceIsUnchanged) {
    const Vec3d normal{0, 0, 1};
    const Vec3d incoming{500.0, 0.0, 100.0};  // moving away from the surface

    const Vec3d result = ResolveImpactVelocity(incoming, normal);

    EXPECT_DOUBLE_EQ(result.x, incoming.x);
    EXPECT_DOUBLE_EQ(result.y, incoming.y);
    EXPECT_DOUBLE_EQ(result.z, incoming.z);
}

TEST(ResolveImpactVelocityTest, GrazingImpactPreservesMostSpeed) {
    const Vec3d normal{0, 0, 1};
    const Vec3d tangent{1, 0, 0};
    const Vec3d incoming = MakeImpactVelocity(normal, tangent, 5000.0, 0.02);  // near-grazing

    const Vec3d result = ResolveImpactVelocity(incoming, normal);

    EXPECT_GT(Length(result), 5000.0 * 0.95);
}

TEST(ResolveImpactVelocityTest, PreservesTangentialDirection) {
    const Vec3d normal{0, 0, 1};
    const Vec3d tangent{0, 1, 0};
    const Vec3d incoming = MakeImpactVelocity(normal, tangent, 4000.0, 0.5);

    const Vec3d result = ResolveImpactVelocity(incoming, normal);

    EXPECT_GT(result.y, 0.0);  // still along +tangent, not flipped/rotated
    EXPECT_NEAR(result.x, 0.0, 1e-6);
}

TEST(ResolveImpactVelocityTest, WorksForArbitraryThreeDimensionalNormals) {
    const Vec3d normal = NormalizedForTest(Vec3d{1.0, 2.0, 3.0});
    const Vec3d tangent = NormalizedForTest(Cross(normal, Vec3d{0, 1, 0}));
    const Vec3d incoming = MakeImpactVelocity(normal, tangent, 8000.0, 0.6);

    const Vec3d result = ResolveImpactVelocity(incoming, normal);

    EXPECT_LE(Length(result), 8000.0 + 1e-6);
    EXPECT_GT(Length(result), 0.0);
}

// Regression test: a wall hit must never touch vertical (falling)
// motion. ResolveImpactVelocity's tangential plane for a horizontal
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
            const Vec3d result = ResolveWallImpact(incoming, wall_normal);
            EXPECT_DOUBLE_EQ(result.z, vz) << "inward=" << inward << " vz=" << vz;
        }
    }
}

TEST(ResolveWallImpactTest, StillResolvesHorizontalComponent) {
    const Vec3d wall_normal{1, 0, 0};
    const Vec3d incoming{-2000.0, 300.0, -500.0};  // into the wall, sliding in y, falling

    const Vec3d result = ResolveWallImpact(incoming, wall_normal);

    EXPECT_GT(result.x, -2000.0);  // inward speed reduced (bounced/dissipated), not increased
    EXPECT_DOUBLE_EQ(result.z, -500.0);
    EXPECT_LE(std::sqrt(result.x * result.x + result.y * result.y),
              std::sqrt(2000.0 * 2000.0 + 300.0 * 300.0) + 1e-6);
}

// Regression test: kZeroVelocityThresholdMmPerSecond must stay well
// below gravity's per-tick contribution (kGravityMmPerSecond2 *
// kPhysicsTickSeconds = 98.1 mm/s), or free-fall starting from rest gets
// hard-zeroed back to 0 every tick before it can build up any speed --
// falling in a sawtooth of ~1mm steps forever instead of accelerating.
TEST(StepTest, FreeFallAcceleratesFromRest) {
    const GameMap map = MakeFlatTestMap();
    PlayerState state;
    state.position = Vec3i{0, 0, 5000};  // 5m up, clear of the ground
    const PlayerInputState input;        // nothing held

    for (int i = 0; i < 5; ++i) {
        state = step(state, input, map);
    }

    // 5 ticks of ~-98.1 mm/s each ~= -490 mm/s; generous margin for drag.
    EXPECT_LT(state.velocity.z, -300);
}

// Regression test: stiction's extra deceleration doesn't vanish as v->0
// (that's the point), so naively integrating it for a full tick could
// decelerate *past* zero into the opposite direction -- then do the same
// thing in reverse next tick, forever. That shows up as speed toggling
// at high frequency around zero instead of settling. With the fix
// (clamping so a tick can't remove more speed than currently exists),
// this should settle to exactly zero quickly.
TEST(StepTest, StictionSettlesWithoutOscillating) {
    const GameMap map = MakeFlatTestMap();
    PlayerState state;
    state.position = Vec3i{0, 0, 0};
    state.velocity = Vec3iVel{50, 0, 0};  // small residual creep, no input held
    const PlayerInputState input;

    for (int i = 0; i < 50; ++i) {
        state = step(state, input, map);
    }

    EXPECT_EQ(state.velocity.x, 0);
    EXPECT_EQ(state.velocity.y, 0);
    EXPECT_EQ(state.velocity.z, 0);
}

// Slice.direction reorients what "left/right" means in world space (so
// the playable slice through the map can be any angle, not just along
// the x-axis) without changing the physics itself -- this checks
// running actually follows it.
TEST(StepTest, RunningFollowsSliceDirection) {
    const GameMap map = MakeFlatTestMap();
    PlayerState state;
    state.position = Vec3i{0, 0, 0};
    PlayerInputState input;
    input.move_right = true;

    const Slice slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};  // "right" now means world +y

    for (int i = 0; i < 50; ++i) {
        state = step(state, input, map, slice);
    }

    EXPECT_GT(state.position.y, 1000);
    EXPECT_NEAR(static_cast<double>(state.position.x), 0.0, 1.0);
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
    const GameMap map = MakeTiltedTestMap();
    PlayerState state;
    state.position = Vec3i{0, 0, 50};  // just above the tilted surface at (0,0)
    const PlayerInputState input;      // nothing held -- gravity + the slope do the work

    const Slice slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};  // along x, through the origin

    for (int i = 0; i < 200; ++i) {
        state = step(state, input, map, slice);
        EXPECT_EQ(state.position.y, 0) << "tick " << i;
        EXPECT_EQ(state.velocity.y, 0) << "tick " << i;
    }

    // Sanity check that the slope actually did something (the player
    // should have slid some distance along x), so this isn't just
    // trivially passing because nothing moved at all.
    EXPECT_NE(state.position.x, 0);
}

}  // namespace fpsz
