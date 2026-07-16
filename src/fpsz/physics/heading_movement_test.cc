#include <cmath>
#include <cstdint>

#include "gtest/gtest.h"
#include "src/fpsz/core/angle.hpp"
#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/movement_constraint.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/world/map_data.hpp"

// Phase 1 acceptance for the free-heading (unclamped) sim mode: with the plane
// clamp dropped, horizontal accel follows the input's quantized view_yaw (W/S
// along the heading, A/D strafing perpendicular to it), momentum stays
// world-space (turning re-aims thrust, never rotates velocity), and camera
// pitch has zero effect on movement. The clamped default is verified unchanged
// (move_forward held is a no-op there). See docs/PLAN-first-person.md.
namespace fpsz {
namespace {

// Flat 2x2 heightfield, ground at z=0, up-normal everywhere -- no map asset.
GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

PlayerState agentAt(double x_mm, double y_mm, double z_mm) {
    PlayerState s;
    s.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                        exactLengthFromMm(std::llround(y_mm)),
                                        exactLengthFromMm(std::llround(z_mm))};
    s.prev_position = s.position;
    s.suit_type = SuitType::k_light;
    return s;
}

std::uint16_t yawQuanta(double turns) {
    return static_cast<std::uint16_t>(std::llround(turns * k_angle_units_per_turn));
}

double dtSeconds() { return k_physics_tick.numerical_value_in(s); }
double vx(PlayerState const& state) { return state.velocity.x.numerical_value_in(mm / s); }
double vy(PlayerState const& state) { return state.velocity.y.numerical_value_in(mm / s); }
double vz(PlayerState const& state) { return state.velocity.z.numerical_value_in(mm / s); }

// One unclamped step from rest, grounded on flat ground, holding move_forward
// at `view_yaw`. Drive alone acts (friction/stiction/gravity/drag all vanish at
// rest on flat ground), so the resulting velocity is exactly
// runAccel * dt * (cos h, sin h) -- the hand-computed reference below.
PlayerState stepForwardFromRest(GameMap const& map, std::uint16_t view_yaw) {
    PlayerState const start = agentAt(0.0, 0.0, 0.0);  // z=0 == ground => grounded
    PlayerInputState in;
    in.move_forward = true;
    in.view_yaw = view_yaw;
    return step(start, in, map, LightSuit{}, freeHeading());
}

TEST(HeadingMovementTest, ForwardLandsAlongTheQuantizedHeading) {
    GameMap const map = makeFlatMap();
    LightSuit const suit;
    double const drive = suit.runAccel().numerical_value_in(mm / (s * s)) * dtSeconds();

    struct Case {
        char const* name;
        double turns;  // fraction of a full circle
    };
    // E, N, W, S plus NE and SE diagonals.
    Case const cases[] = {{"E", 0.0},  {"N", 0.25},   {"W", 0.5},
                          {"S", 0.75}, {"NE", 0.125}, {"SE", -0.125}};
    for (Case const& c : cases) {
        std::uint16_t const yaw = yawQuanta(c.turns);
        double const h = yawFromQuantum(yaw);
        PlayerState const out = stepForwardFromRest(map, yaw);
        EXPECT_NEAR(vx(out), drive * std::cos(h), 2.0) << c.name;
        EXPECT_NEAR(vy(out), drive * std::sin(h), 2.0) << c.name;
        EXPECT_NEAR(vz(out), 0.0, 1e-6) << c.name;
    }
}

TEST(HeadingMovementTest, StrafeIsPerpendicularToHeading) {
    GameMap const map = makeFlatMap();
    std::uint16_t const yaw = yawQuanta(0.25);  // heading +y (North)
    double const h = yawFromQuantum(yaw);

    PlayerState const start = agentAt(0.0, 0.0, 0.0);
    PlayerInputState right;
    right.move_right = true;
    right.view_yaw = yaw;
    PlayerState const out_right = step(start, right, map, LightSuit{}, freeHeading());

    // Ego's right of a +y heading is +x. Velocity must be along +x with no +y.
    EXPECT_GT(vx(out_right), 0.0);
    EXPECT_NEAR(vy(out_right), 0.0, 2.0);
    // Perpendicular to the forward heading (cos h, sin h).
    double const dot_fwd = vx(out_right) * std::cos(h) + vy(out_right) * std::sin(h);
    EXPECT_NEAR(dot_fwd, 0.0, 2.0);

    // move_left is the exact opposite (ego's left).
    PlayerInputState left;
    left.move_left = true;
    left.view_yaw = yaw;
    PlayerState const out_left = step(start, left, map, LightSuit{}, freeHeading());
    EXPECT_NEAR(vx(out_left), -vx(out_right), 2.0);
    EXPECT_NEAR(vy(out_left), -vy(out_right), 2.0);
}

TEST(HeadingMovementTest, TurningMidFlightDoesNotRotateMomentum) {
    GameMap const map = makeFlatMap();
    // Airborne (5 m up) with horizontal velocity purely along +x. Airborne =>
    // no ground drive, so the only horizontal force is air drag (antiparallel
    // to velocity). Holding move_forward toward +y must NOT bleed any +y into
    // the velocity: momentum is world-space, the heading only re-aims thrust.
    PlayerState start = agentAt(0.0, 0.0, 5000.0);
    start.velocity = Vec3<ExactSpeed>{20000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};

    PlayerInputState in;
    in.move_forward = true;
    in.view_yaw = yawQuanta(0.25);  // heading +y, 90 deg off the +x velocity
    PlayerState const out = step(start, in, map, LightSuit{}, freeHeading());

    EXPECT_GT(vx(out), 0.0);      // still moving +x
    EXPECT_LT(vx(out), 20000.0);  // air drag shaved it a little
    EXPECT_EQ(vy(out), 0.0);      // the +y heading added NO sideways velocity
}

TEST(HeadingMovementTest, PitchHasNoMovementEffect) {
    GameMap const map = makeFlatMap();
    PlayerState const start = agentAt(0.0, 0.0, 0.0);
    PlayerInputState base;
    base.move_forward = true;
    base.move_right = true;
    base.jet_modifier_held = true;  // exercise the thrust path too
    base.view_yaw = yawQuanta(0.3);

    PlayerInputState level = base;
    level.view_pitch = 0;
    PlayerInputState looking_up = base;
    looking_up.view_pitch = k_pitch_quarter_turn_units;  // straight up
    PlayerInputState looking_down = base;
    looking_down.view_pitch = -k_pitch_quarter_turn_units;  // straight down

    PlayerState const a = step(start, level, map, LightSuit{}, freeHeading());
    PlayerState const b = step(start, looking_up, map, LightSuit{}, freeHeading());
    PlayerState const c = step(start, looking_down, map, LightSuit{}, freeHeading());

    EXPECT_EQ(vx(a), vx(b));
    EXPECT_EQ(vy(a), vy(b));
    EXPECT_EQ(vz(a), vz(b));
    EXPECT_EQ(vx(a), vx(c));
    EXPECT_EQ(vy(a), vy(c));
    EXPECT_EQ(vz(a), vz(c));
    EXPECT_EQ(toMillimeters(a.position.x), toMillimeters(b.position.x));
    EXPECT_EQ(toMillimeters(a.position.y), toMillimeters(b.position.y));
    EXPECT_EQ(toMillimeters(a.position.z), toMillimeters(b.position.z));
}

// The clamped (today's) path must be byte-identical whether or not the new
// free-heading axis is held: in clamped mode move_forward/move_back and
// view_yaw are ignored entirely.
TEST(HeadingMovementTest, ClampedIgnoresForwardBackAndHeading) {
    GameMap const map = makeFlatMap();
    PlayerState const start = agentAt(0.0, 0.0, 0.0);

    PlayerInputState plain;
    plain.move_right = true;
    plain.jet_modifier_held = true;

    PlayerInputState with_axis = plain;
    with_axis.move_forward = true;
    with_axis.move_back = true;
    with_axis.view_yaw = yawQuanta(0.37);  // a heading the clamped sim must ignore
    with_axis.view_pitch = 4000;

    // Default constraint == clamped to the origin/+x slice (today's behavior).
    PlayerState const a = step(start, plain, map, LightSuit{});
    PlayerState const b = step(start, with_axis, map, LightSuit{});

    EXPECT_EQ(toMillimeters(a.position.x), toMillimeters(b.position.x));
    EXPECT_EQ(toMillimeters(a.position.y), toMillimeters(b.position.y));
    EXPECT_EQ(toMillimeters(a.position.z), toMillimeters(b.position.z));
    EXPECT_EQ(vx(a), vx(b));
    EXPECT_EQ(vy(a), vy(b));
    EXPECT_EQ(vz(a), vz(b));
    EXPECT_EQ(a.energy, b.energy);
}

// Regression: projectiles must fly their true 3D trajectory in an unclamped
// session. stepProjectile used to projectOntoSlice unconditionally, which
// pinned every shot (including its spawn tick) to the session's stale slice
// plane -- shots appeared "in the old 2D plane, not from the ego".
TEST(HeadingMovementTest, UnclampedProjectileIsNotProjectedOntoAPlane) {
    GameMap const map = makeFlatMap();
    // Default slice = origin (0,0), direction +x => the clamped plane is y=0.
    // Start well off that plane, flying further away from it, high above
    // ground so nothing collides.
    ProjectileState start;
    start.kind = ProjectileKind::k_test_ball;
    start.position = Vec3Point<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(5'000),
                                            exactLengthFromMm(50'000)};
    start.prev_position = start.position;
    start.velocity = Vec3<ExactSpeed>{0 * (mm / s), 2'000 * (mm / s), 0 * (mm / s)};

    ProjectileState const clamped = stepProjectile(start, map, tickFromNanos(0));  // default clamp
    ProjectileState const free = stepProjectile(start, map, tickFromNanos(0), freeHeading());

    // Clamped: projected back onto y=0 (the pre-plan behavior, unchanged).
    EXPECT_EQ(toMillimeters(clamped.position.y), 0);
    // Unclamped: keeps moving off-plane (y grows from 5000 by ~2000mm/s * dt).
    EXPECT_GT(toMillimeters(free.position.y), 5'000);
    EXPECT_GT(free.velocity.y.numerical_value_in(mm / s), 0);
}

}  // namespace
}  // namespace fpsz
