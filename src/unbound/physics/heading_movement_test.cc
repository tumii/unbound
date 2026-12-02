/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cmath>
#include <cstdint>

#include "gtest/gtest.h"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

// Acceptance tests for the free-heading (unclamped) sim mode: with the plane
// clamp dropped, horizontal accel follows the input's quantized view_yaw (W/S
// along the heading, A/D strafing perpendicular to it), momentum stays
// world-space (turning re-aims thrust, never rotates velocity), and camera
// pitch has zero effect on movement. The clamped default is verified unchanged
// (move_forward held is a no-op there).
namespace unbound {
namespace {

// The tick a direct step() call below produces; these calls do not depend on the world clock.
constexpr TickPoint k_step_now = tickFromNanos(k_physics_tick_ns);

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

// Constant slope height(x,y) = k_slope * y (meters): gradient points purely
// along +y, so the down-slope direction is perpendicular to a +x heading.
// Normals are the analytic (0, -k_slope, 1) normalized, consistent everywhere.
GameMap makeYSlopedMap(double k_slope) {
    GameMap map;
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.cell_size_m = 100.0;
    MapLayer layer;
    layer.grid_width = 3;
    layer.grid_height = 3;
    layer.heights_m.resize(9);
    layer.normals_xyz_m.resize(27);
    double const normal_len = std::sqrt(k_slope * k_slope + 1.0);
    for (int iy = 0; iy < 3; ++iy) {
        for (int ix = 0; ix < 3; ++ix) {
            double const y = -100.0 + iy * 100.0;
            std::size_t const idx = static_cast<std::size_t>(iy) * 3 + ix;
            layer.heights_m[idx] = static_cast<float>(k_slope * y);
            layer.normals_xyz_m[idx * 3 + 0] = 0.0F;
            layer.normals_xyz_m[idx * 3 + 1] = static_cast<float>(-k_slope / normal_len);
            layer.normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / normal_len);
        }
    }
    map.layers.push_back(layer);
    return map;
}

PlayerState agentAt(double x_mm, double y_mm, double z_mm) {
    PlayerState s;
    s.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                                  exactLengthFromMm(std::llround(y_mm)),
                                                  exactLengthFromMm(std::llround(z_mm))};
    s.live.body.prev_position = s.live.body.position;
    s.spawn.suit_type = suit::SuitType::k_light;
    return s;
}

std::uint16_t yawQuanta(double turns) {
    return static_cast<std::uint16_t>(std::llround(turns * k_angle_units_per_turn));
}

double dtSeconds() { return k_physics_tick.numerical_value_in(s); }
double vx(PlayerState const& state) {
    return state.live.body.velocity.x.numerical_value_in(mm / s);
}
double vy(PlayerState const& state) {
    return state.live.body.velocity.y.numerical_value_in(mm / s);
}
double vz(PlayerState const& state) {
    return state.live.body.velocity.z.numerical_value_in(mm / s);
}

// Advance `ticks` unclamped steps holding a fixed input (the timestamp the
// step derives isn't consumed by these tests, so a static input is fine).
PlayerState stepN(PlayerState state, PlayerInputState const& in, GameMap const& map, int ticks) {
    for (int i = 0; i < ticks; ++i) state = step(state, in, k_step_now, map, freeHeading()).state;
    return state;
}

// One unclamped step from rest, grounded on flat ground, holding move_forward
// at `view_yaw`. Drive alone acts (friction/stiction/gravity/drag all vanish at
// rest on flat ground), so the resulting velocity is exactly
// runAccel * dt * (cos h, sin h) -- the hand-computed reference below.
PlayerState stepForwardFromRest(GameMap const& map, std::uint16_t view_yaw) {
    PlayerState const start = agentAt(0.0, 0.0, 0.0);  // z=0 == ground => grounded
    PlayerInputState in;
    in.controls.move_forward = true;
    in.controls.view_yaw = view_yaw;
    return step(start, in, k_step_now, map, freeHeading()).state;
}

TEST(HeadingMovementTest, ForwardLandsAlongTheQuantizedHeading) {
    GameMap const map = makeFlatMap();
    double const drive = k_run_accel.numerical_value_in(mm / (s * s)) * dtSeconds();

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
    right.controls.move_right = true;
    right.controls.view_yaw = yaw;
    PlayerState const out_right = step(start, right, k_step_now, map, freeHeading()).state;

    // Ego's right of a +y heading is +x. Velocity must be along +x with no +y.
    EXPECT_GT(vx(out_right), 0.0);
    EXPECT_NEAR(vy(out_right), 0.0, 2.0);
    // Perpendicular to the forward heading (cos h, sin h).
    double const dot_fwd = vx(out_right) * std::cos(h) + vy(out_right) * std::sin(h);
    EXPECT_NEAR(dot_fwd, 0.0, 2.0);

    // move_left is the exact opposite (ego's left).
    PlayerInputState left;
    left.controls.move_left = true;
    left.controls.view_yaw = yaw;
    PlayerState const out_left = step(start, left, k_step_now, map, freeHeading()).state;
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
    start.live.body.velocity = Vec3<ExactSpeed>{20000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};

    PlayerInputState in;
    in.controls.move_forward = true;
    in.controls.view_yaw = yawQuanta(0.25);  // heading +y, 90 deg off the +x velocity
    PlayerState const out = step(start, in, k_step_now, map, freeHeading()).state;

    EXPECT_GT(vx(out), 0.0);      // still moving +x
    EXPECT_LT(vx(out), 20000.0);  // air drag shaved it a little
    EXPECT_EQ(vy(out), 0.0);      // the +y heading added NO sideways velocity
}

TEST(HeadingMovementTest, PitchHasNoMovementEffect) {
    GameMap const map = makeFlatMap();
    PlayerState const start = agentAt(0.0, 0.0, 0.0);
    PlayerInputState base;
    base.controls.move_forward = true;
    base.controls.move_right = true;
    base.controls.jet_held = true;  // exercise the thrust path too
    base.controls.view_yaw = yawQuanta(0.3);

    PlayerInputState level = base;
    level.controls.view_pitch = 0;
    PlayerInputState looking_up = base;
    looking_up.controls.view_pitch = k_pitch_quarter_turn_units;  // straight up
    PlayerInputState looking_down = base;
    looking_down.controls.view_pitch = -k_pitch_quarter_turn_units;  // straight down

    PlayerState const a = step(start, level, k_step_now, map, freeHeading()).state;
    PlayerState const b = step(start, looking_up, k_step_now, map, freeHeading()).state;
    PlayerState const c = step(start, looking_down, k_step_now, map, freeHeading()).state;

    EXPECT_EQ(vx(a), vx(b));
    EXPECT_EQ(vy(a), vy(b));
    EXPECT_EQ(vz(a), vz(b));
    EXPECT_EQ(vx(a), vx(c));
    EXPECT_EQ(vy(a), vy(c));
    EXPECT_EQ(vz(a), vz(c));
    EXPECT_EQ(toMillimeters(a.live.body.position.x), toMillimeters(b.live.body.position.x));
    EXPECT_EQ(toMillimeters(a.live.body.position.y), toMillimeters(b.live.body.position.y));
    EXPECT_EQ(toMillimeters(a.live.body.position.z), toMillimeters(b.live.body.position.z));
}

// The clamped (today's) path must be byte-identical whether or not the new
// free-heading axis is held: in clamped mode move_forward/move_back and
// view_yaw are ignored entirely.
TEST(HeadingMovementTest, ClampedIgnoresForwardBackAndHeading) {
    GameMap const map = makeFlatMap();
    PlayerState const start = agentAt(0.0, 0.0, 0.0);

    PlayerInputState plain;
    plain.controls.move_right = true;
    plain.controls.jet_held = true;

    PlayerInputState with_axis = plain;
    with_axis.controls.move_forward = true;
    with_axis.controls.move_back = true;
    with_axis.controls.view_yaw = yawQuanta(0.37);  // a heading the clamped sim must ignore
    with_axis.controls.view_pitch = 4000;

    // Default constraint == clamped to the origin/+x slice (today's behavior).
    PlayerState const a = step(start, plain, k_step_now, map).state;
    PlayerState const b = step(start, with_axis, k_step_now, map).state;

    EXPECT_EQ(toMillimeters(a.live.body.position.x), toMillimeters(b.live.body.position.x));
    EXPECT_EQ(toMillimeters(a.live.body.position.y), toMillimeters(b.live.body.position.y));
    EXPECT_EQ(toMillimeters(a.live.body.position.z), toMillimeters(b.live.body.position.z));
    EXPECT_EQ(vx(a), vx(b));
    EXPECT_EQ(vy(a), vy(b));
    EXPECT_EQ(vz(a), vz(b));
    EXPECT_EQ(a.live.vitals.energy, b.live.vitals.energy);
}

// Same map and speed, but NO movement key: unclamped skiing stays
// omnidirectional and follows the slope, so the perpendicular (+y) component of
// the ski accel survives -- the free-slide behavior we keep when not steering.
TEST(HeadingMovementTest, UnclampedSkiWithoutKeysFollowsSlope) {
    GameMap const map = makeYSlopedMap(0.5);
    PlayerState start = agentAt(0.0, 0.0, 0.0);
    start.live.body.velocity = Vec3<ExactSpeed>{10000 * (mm / s), 10000 * (mm / s), 0 * (mm / s)};

    PlayerInputState in;
    in.controls.ski_held = true;  // no move_* keys => omnidirectional
    in.controls.attach_held = true;
    in.controls.view_yaw = yawQuanta(0.0);
    AgentStep const out_step = step(start, in, k_step_now, map, freeHeading());
    PlayerState const out = out_step.state;

    ASSERT_TRUE(out.live.body.skiing);
    // Omni ski accel is (-100, -80, -40) mm/s^2: the -80 down-slope (+y) term is
    // retained, unlike the steered case above.
    EXPECT_GT(std::abs(out_step.debug.movement_accel.y), 10.0);
}

// Carve eases to zero once the velocity aligns with the held axis: moving +x at
// 20 m/s while holding the axis toward +x adds no perpendicular (no +y) drift.
TEST(HeadingMovementTest, UnclampedSkiAlignedAxisAddsNoCarve) {
    GameMap const map = makeFlatMap();
    PlayerState start = agentAt(0.0, 0.0, 0.0);
    start.live.body.velocity = Vec3<ExactSpeed>{20000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};

    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;
    in.controls.view_yaw = yawQuanta(0.0);  // heading +x, aligned with the velocity

    PlayerState const out = stepN(start, in, map, 20);

    ASSERT_TRUE(out.live.body.skiing);
    EXPECT_NEAR(vy(out), 0.0, 1.0);  // no sideways wobble when already aligned
    EXPECT_GT(vx(out), 0.0);
}

// No movement key held: unclamped skiing stays the untouched omnidirectional
// path -- the new carve reads walk_direction/heading, so with no key held the
// step must be byte-identical regardless of view_yaw.
TEST(HeadingMovementTest, UnclampedSkiWithoutKeysIsUnaffectedByHeading) {
    GameMap const map = makeYSlopedMap(0.5);
    PlayerState start = agentAt(0.0, 0.0, 0.0);
    start.live.body.velocity = Vec3<ExactSpeed>{10000 * (mm / s), 10000 * (mm / s), 0 * (mm / s)};

    PlayerInputState plain;
    plain.controls.ski_held = true;  // no move_* keys
    plain.controls.attach_held = true;

    PlayerInputState with_heading = plain;
    with_heading.controls.view_yaw = yawQuanta(0.37);  // irrelevant without a movement key

    PlayerState const a = step(start, plain, k_step_now, map, freeHeading()).state;
    PlayerState const b = step(start, with_heading, k_step_now, map, freeHeading()).state;

    EXPECT_EQ(vx(a), vx(b));
    EXPECT_EQ(vy(a), vy(b));
    EXPECT_EQ(vz(a), vz(b));
    EXPECT_EQ(toMillimeters(a.live.body.position.x), toMillimeters(b.live.body.position.x));
    EXPECT_EQ(toMillimeters(a.live.body.position.y), toMillimeters(b.live.body.position.y));
    EXPECT_EQ(toMillimeters(a.live.body.position.z), toMillimeters(b.live.body.position.z));
}

// The clamped path already skis along the slice; the new steering branch must
// not touch it. Holding the free-heading keys must leave a clamped ski step
// byte-identical.
TEST(HeadingMovementTest, ClampedSkiIgnoresHeadingKeys) {
    GameMap const map = makeYSlopedMap(0.5);
    PlayerState start = agentAt(0.0, 0.0, 0.0);
    start.live.body.velocity = Vec3<ExactSpeed>{10000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};

    PlayerInputState plain;
    plain.controls.ski_held = true;
    plain.controls.attach_held = true;
    plain.controls.move_right = true;  // along the default +x slice

    PlayerInputState with_axis = plain;
    with_axis.controls.move_forward = true;
    with_axis.controls.view_yaw = yawQuanta(0.37);  // a heading the clamped sim must ignore

    // Default constraint == clamped to the origin/+x slice.
    PlayerState const a = step(start, plain, k_step_now, map).state;
    PlayerState const b = step(start, with_axis, k_step_now, map).state;

    EXPECT_EQ(a.live.body.skiing, b.live.body.skiing);
    EXPECT_EQ(vx(a), vx(b));
    EXPECT_EQ(vy(a), vy(b));
    EXPECT_EQ(vz(a), vz(b));
    EXPECT_EQ(toMillimeters(a.live.body.position.x), toMillimeters(b.live.body.position.x));
    EXPECT_EQ(toMillimeters(a.live.body.position.y), toMillimeters(b.live.body.position.y));
    EXPECT_EQ(toMillimeters(a.live.body.position.z), toMillimeters(b.live.body.position.z));
}

// -- AgentStep::presentation.ski_axis -------------------------------------

double axisLength(Vec3<double> const& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

void expectQuantizedLikeAttachNormal(Vec3<double> const& a) {
    for (double const c : {a.x, a.y, a.z}) {
        double const scaled = c * k_attach_normal_scale;
        EXPECT_NEAR(scaled, std::round(scaled), 1e-6) << c;
    }
}

TEST(SkiAxisTest, IsZeroWhenNotSkiing) {
    GameMap const map = makeFlatMap();
    PlayerState start = agentAt(0.0, 0.0, 0.0);
    start.live.body.velocity = Vec3<ExactSpeed>{10000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    PlayerInputState in;
    in.controls.move_forward = true;  // walking, no ski
    AgentStep const stepped = step(start, in, k_step_now, map, freeHeading());
    PlayerState const out = stepped.state;
    ASSERT_FALSE(out.live.body.skiing);
    EXPECT_EQ(stepped.presentation.ski_axis.x, 0.0);
    EXPECT_EQ(stepped.presentation.ski_axis.y, 0.0);
    EXPECT_EQ(stepped.presentation.ski_axis.z, 0.0);
}

TEST(SkiAxisTest, IsZeroWhileSkiingOmnidirectionally) {
    GameMap const map = makeYSlopedMap(0.5);
    PlayerState start = agentAt(0.0, 0.0, 0.0);
    start.live.body.velocity = Vec3<ExactSpeed>{10000 * (mm / s), 10000 * (mm / s), 0 * (mm / s)};
    PlayerInputState in;
    in.controls.ski_held = true;  // no direction key
    in.controls.attach_held = true;
    AgentStep const stepped = step(start, in, k_step_now, map, freeHeading());
    PlayerState const out = stepped.state;
    ASSERT_TRUE(out.live.body.skiing);
    EXPECT_EQ(stepped.presentation.ski_axis.x, 0.0);
    EXPECT_EQ(stepped.presentation.ski_axis.y, 0.0);
    EXPECT_EQ(stepped.presentation.ski_axis.z, 0.0);
}

TEST(SkiAxisTest, DirectionalSkiIsAUnitAxisAlongTheHeldWalkDirection) {
    GameMap const map = makeFlatMap();
    for (double const turns : {0.0, 0.25, 0.625}) {
        PlayerState start = agentAt(0.0, 0.0, 0.0);
        double const h =
            static_cast<double>(yawQuanta(turns)) / k_angle_units_per_turn * 2.0 * std::acos(-1.0);
        start.live.body.velocity = Vec3<ExactSpeed>{
            static_cast<std::int64_t>(std::llround(15000.0 * std::cos(h))) * (mm / s),
            static_cast<std::int64_t>(std::llround(15000.0 * std::sin(h))) * (mm / s),
            0 * (mm / s)};
        PlayerInputState in;
        in.controls.ski_held = true;
        in.controls.attach_held = true;
        in.controls.move_forward = true;
        in.controls.view_yaw = yawQuanta(turns);
        AgentStep const stepped = step(start, in, k_step_now, map, freeHeading());
        PlayerState const out = stepped.state;
        ASSERT_TRUE(out.live.body.skiing) << turns;
        Vec3<double> const a = stepped.presentation.ski_axis;
        EXPECT_NEAR(axisLength(a), 1.0, 1e-3) << turns;
        EXPECT_GT(std::abs(a.x * std::cos(h) + a.y * std::sin(h)), 0.999) << turns;
        expectQuantizedLikeAttachNormal(a);
    }
}

TEST(SkiAxisTest, ClampedSkiIsParallelToTheSliceDirection) {
    GameMap const map = makeYSlopedMap(0.5);
    PlayerState start = agentAt(0.0, 0.0, 0.0);
    start.live.body.velocity = Vec3<ExactSpeed>{10000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_right = true;
    // Default constraint == clamped to the origin/+x slice.
    AgentStep const stepped = step(start, in, k_step_now, map);
    PlayerState const out = stepped.state;
    ASSERT_TRUE(out.live.body.skiing);
    Vec3<double> const a = stepped.presentation.ski_axis;
    EXPECT_NEAR(axisLength(a), 1.0, 1e-3);
    EXPECT_GT(std::abs(a.x), 0.999);
    expectQuantizedLikeAttachNormal(a);
}

// Smoke: a held directional ski keeps a non-zero, constant ski_axis tick after tick.
TEST(SkiAxisTest, AHeldDirectionalSkiKeepsAConstantAxisFor100Ticks) {
    GameMap const map = makeFlatMap();
    PlayerState state = agentAt(0.0, 0.0, 0.0);
    state.live.body.velocity = Vec3<ExactSpeed>{20000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;
    in.controls.view_yaw = yawQuanta(0.0);
    AgentStep stepped = step(state, in, k_step_now, map, freeHeading());
    state = stepped.state;
    ASSERT_TRUE(state.live.body.skiing);
    Vec3<double> const first = stepped.presentation.ski_axis;
    ASSERT_GT(axisLength(first), 0.5);
    for (int tick = 1; tick < 100; ++tick) {
        stepped = step(state, in, k_step_now, map, freeHeading());
        state = stepped.state;
        ASSERT_TRUE(state.live.body.skiing) << "tick " << tick;
        EXPECT_EQ(stepped.presentation.ski_axis.x, first.x) << "tick " << tick;
        EXPECT_EQ(stepped.presentation.ski_axis.y, first.y) << "tick " << tick;
        EXPECT_EQ(stepped.presentation.ski_axis.z, first.z) << "tick " << tick;
    }
}

// Regression: projectiles must fly their true 3D trajectory in an unclamped
// session. An unconditional projectOntoSlice in stepProjectile pins every
// shot (including its spawn tick) to the session's stale slice plane --
// shots appear "in the 2D plane, not from the ego".
TEST(HeadingMovementTest, UnclampedProjectileIsNotProjectedOntoAPlane) {
    GameMap const map = makeFlatMap();
    // Default slice = origin (0,0), direction +x => the clamped plane is y=0.
    // Start well off that plane, flying further away from it, high above
    // ground so nothing collides.
    ProjectileState start;
    start.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_ball);
    start.live.position = Vec3Point<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(5'000),
                                                 exactLengthFromMm(50'000)};
    start.live.prev_position = start.live.position;
    start.live.velocity = Vec3<ExactSpeed>{0 * (mm / s), 2'000 * (mm / s), 0 * (mm / s)};

    // stepProjectile's own OMITTED-argument default is freeHeading() (a bare projectile is a free
    // 3D body; the one production call site, world_step.cpp, always forwards its own explicit
    // session constraint), so the clamped arm here must ask for it explicitly.
    ProjectileState const clamped =
        stepProjectile(start, map, tickFromNanos(0), clampedTo(Slice{}));
    ProjectileState const free = stepProjectile(start, map, tickFromNanos(0), freeHeading());

    // Clamped: projected back onto y=0.
    EXPECT_EQ(toMillimeters(clamped.live.position.y), 0);
    // Unclamped: keeps moving off-plane (y grows from 5000 by ~2000mm/s * dt).
    EXPECT_GT(toMillimeters(free.live.position.y), 5'000);
    EXPECT_GT(free.live.velocity.y.numerical_value_in(mm / s), 0);
}

}  // namespace
}  // namespace unbound
