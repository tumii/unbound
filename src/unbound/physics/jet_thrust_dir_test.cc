/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/jet_hover.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

// AgentBody::jet_thrust_dir as step() writes it (agent.hpp): the unit direction of the tick's
// jet acceleration on the k_attach_normal_scale grid -- (0, 0, 1) for a hover, else
// normalized(walk.x, walk.y, thrust_z) -- and zero whenever the body is not jetting or is held.
// Every case runs for the light, medium and heavy suit, airborne over flat ground so no ground
// projection enters the walk direction.
namespace unbound {
namespace {

constexpr TickPoint k_step_now = tickFromNanos(k_physics_tick_ns);

GameMap flatMap() {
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

// An airborne body 5 m over the origin with the suit's full energy pool.
PlayerState airborne(suit::SuitType suit) {
    PlayerState s;
    s.spawn.suit_type = suit;
    s.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    s.live.body.prev_position = s.live.body.position;
    s.live.vitals.energy = suit::describe(suit).energy;
    return s;
}

// True iff every component times k_attach_normal_scale is an integer.
bool onGrid(Vec3<double> const& v) {
    for (double const c : {v.x, v.y, v.z}) {
        double const scaled = c * k_attach_normal_scale;
        if (std::abs(scaled - std::round(scaled)) > 1e-9) return false;
    }
    return true;
}

// `got` is `expected` (unit) stored on the grid: on the grid and within half a grid step of it
// per component.
void expectStoredDirection(Vec3<double> const& got, Vec3<double> const& expected) {
    EXPECT_TRUE(onGrid(got)) << got.x << " " << got.y << " " << got.z;
    double const half_step = 0.5 / k_attach_normal_scale + 1e-12;
    EXPECT_NEAR(got.x, expected.x, half_step);
    EXPECT_NEAR(got.y, expected.y, half_step);
    EXPECT_NEAR(got.z, expected.z, half_step);
}

void expectZero(Vec3<double> const& v) {
    EXPECT_EQ(v.x, 0.0);
    EXPECT_EQ(v.y, 0.0);
    EXPECT_EQ(v.z, 0.0);
}

class JetThrustDirTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    GameMap const m_map = flatMap();

    PlayerState stepFree(PlayerState const& prev, PlayerControls const& controls) const {
        PlayerInputState in;
        in.controls = controls;
        return step(prev, in, k_step_now, m_map, freeHeading()).state;
    }
};

// A non-axis heading so both horizontal components are non-zero.
std::uint16_t const k_yaw = yawToQuantum(0.3 * std::numbers::pi);

TEST_P(JetThrustDirTest, HoverPointsStraightUp) {
    PlayerControls c;
    c.jet_held = true;
    PlayerState const out = stepFree(airborne(GetParam()), c);
    ASSERT_TRUE(out.live.body.jetting);
    expectStoredDirection(out.live.body.jet_thrust_dir, Vec3<double>{0.0, 0.0, 1.0});
}

// A moving hover stores normalized(hoverJetAccel(prev velocity)): tilted against a horizontal
// velocity, downward in a fast straight climb.
TEST_P(JetThrustDirTest, AMovingHoverPointsAlongItsHoverJetAccel) {
    using namespace mp_units::si::unit_symbols;
    PlayerControls c;
    c.jet_held = true;
    for (std::int64_t const vx : {std::int64_t{5000}, std::int64_t{-30'000}}) {
        PlayerState prev = airborne(GetParam());
        prev.live.body.velocity = Vec3<ExactSpeed>{vx * mm / s, 0 * mm / s, 0 * mm / s};
        Vec3<Acceleration> const a =
            hoverJetAccel(GetParam(), Vec3<Speed>{prev.live.body.velocity});
        double const ax = a.x.numerical_value_in(mm / (s * s));
        double const az = a.z.numerical_value_in(mm / (s * s));
        double const len = std::hypot(ax, az);
        PlayerState const out = stepFree(prev, c);
        ASSERT_TRUE(out.live.body.jetting);
        expectStoredDirection(out.live.body.jet_thrust_dir, Vec3<double>{ax / len, 0.0, az / len});
        // Tilted against the motion.
        EXPECT_LT(out.live.body.jet_thrust_dir.x * static_cast<double>(vx), 0.0) << vx;
    }
}

TEST_P(JetThrustDirTest, AFastStraightClimbHoverPointsDown) {
    using namespace mp_units::si::unit_symbols;
    PlayerControls c;
    c.jet_held = true;
    PlayerState prev = airborne(GetParam());
    prev.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 30'000 * mm / s};
    PlayerState const out = stepFree(prev, c);
    ASSERT_TRUE(out.live.body.jetting);
    expectStoredDirection(out.live.body.jet_thrust_dir, Vec3<double>{0.0, 0.0, -1.0});
}

TEST_P(JetThrustDirTest, ForwardAtAYawPointsAlongTheQuantizedHeading) {
    PlayerControls c;
    c.jet_held = true;
    c.move_forward = true;
    c.view_yaw = k_yaw;
    double const h = yawFromQuantum(k_yaw);
    PlayerState const out = stepFree(airborne(GetParam()), c);
    ASSERT_TRUE(out.live.body.jetting);
    expectStoredDirection(out.live.body.jet_thrust_dir,
                          normalized(Vec3<double>{std::cos(h), std::sin(h), 0.0}));
}

TEST_P(JetThrustDirTest, StrafeRightAndLeftPointPerpendicularToTheHeading) {
    double const h = yawFromQuantum(k_yaw);
    Vec3<double> const right = normalized(Vec3<double>{std::sin(h), -std::cos(h), 0.0});
    PlayerControls c;
    c.jet_held = true;
    c.view_yaw = k_yaw;
    c.move_right = true;
    PlayerState const out_right = stepFree(airborne(GetParam()), c);
    ASSERT_TRUE(out_right.live.body.jetting);
    expectStoredDirection(out_right.live.body.jet_thrust_dir, right);

    c.move_right = false;
    c.move_left = true;
    PlayerState const out_left = stepFree(airborne(GetParam()), c);
    ASSERT_TRUE(out_left.live.body.jetting);
    expectStoredDirection(out_left.live.body.jet_thrust_dir, right * -1.0);
}

TEST_P(JetThrustDirTest, ForwardPlusThrustUpVectorsBetweenHeadingAndUp) {
    PlayerControls c;
    c.jet_held = true;
    c.move_forward = true;
    c.thrust_z = 1;
    c.view_yaw = k_yaw;
    double const h = yawFromQuantum(k_yaw);
    PlayerState const out = stepFree(airborne(GetParam()), c);
    ASSERT_TRUE(out.live.body.jetting);
    expectStoredDirection(out.live.body.jet_thrust_dir,
                          normalized(Vec3<double>{std::cos(h), std::sin(h), 1.0}));
}

TEST_P(JetThrustDirTest, ThrustDownAlonePointsStraightDown) {
    PlayerControls c;
    c.jet_held = true;
    c.thrust_z = -1;
    PlayerState const out = stepFree(airborne(GetParam()), c);
    ASSERT_TRUE(out.live.body.jetting);
    expectStoredDirection(out.live.body.jet_thrust_dir, Vec3<double>{0.0, 0.0, -1.0});
}

TEST_P(JetThrustDirTest, ClampedLeftRightPointAlongTheSliceDirection) {
    Slice slice;
    slice.direction = Vec3d{0.6, 0.8, 0.0};
    for (bool const right : {true, false}) {
        SCOPED_TRACE(right ? "right" : "left");
        PlayerInputState in;
        in.controls.jet_held = true;
        in.controls.move_right = right;
        in.controls.move_left = !right;
        in.controls.view_yaw = k_yaw;  // ignored when clamped
        PlayerState const out =
            step(airborne(GetParam()), in, k_step_now, m_map, clampedTo(slice)).state;
        ASSERT_TRUE(out.live.body.jetting);
        Vec3<double> const along{slice.direction.x, slice.direction.y, 0.0};
        expectStoredDirection(out.live.body.jet_thrust_dir, right ? along : along * -1.0);
    }
}

TEST_P(JetThrustDirTest, NotHoldingTheJetWritesZero) {
    PlayerState prev = airborne(GetParam());
    prev.live.body.jetting = true;
    prev.live.body.jet_thrust_dir = Vec3<double>{0.0, 0.0, 1.0};
    PlayerControls c;
    c.move_forward = true;
    c.view_yaw = k_yaw;
    PlayerState const out = stepFree(prev, c);
    EXPECT_FALSE(out.live.body.jetting);
    expectZero(out.live.body.jet_thrust_dir);
}

TEST_P(JetThrustDirTest, AFreshPressBelowTheInitiateThresholdWritesZero) {
    PlayerState prev = airborne(GetParam());
    prev.live.vitals.energy = 1;  // far below k_jet_initiate_ms worth at any drain rate
    PlayerControls c;
    c.jet_held = true;
    c.move_forward = true;
    c.view_yaw = k_yaw;
    PlayerState const out = stepFree(prev, c);
    EXPECT_FALSE(out.live.body.jetting);
    expectZero(out.live.body.jet_thrust_dir);
}

TEST_P(JetThrustDirTest, AHeldSpawnBodyWritesZero) {
    PlayerState prev = airborne(GetParam());
    prev.live.vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    PlayerControls c;
    c.jet_held = true;
    c.thrust_z = 1;
    PlayerState const out = stepFree(prev, c);
    expectZero(out.live.body.jet_thrust_dir);
}

INSTANTIATE_TEST_SUITE_P(Suits, JetThrustDirTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy),
                         [](::testing::TestParamInfo<suit::SuitType> const& info) {
                             std::string out;
                             for (char const ch : suit::name(info.param)) {
                                 if (std::isalnum(static_cast<unsigned char>(ch)) != 0) {
                                     out += ch;
                                 }
                             }
                             return out;
                         });

}  // namespace
}  // namespace unbound
