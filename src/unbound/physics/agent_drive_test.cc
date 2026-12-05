/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/agent_drive.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/authored_actions.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/movement.hpp"
#include "src/unbound/physics/ski_step.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/kinematics/jet_ground_effect.hpp"
#include "unbound/kinematics/jet_hover.hpp"
#include "unbound/kinematics/steer.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// agent_drive.hpp's phase functions, from the header: relations only, no tuning value restated.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_suit = suit::SuitType::k_light;
constexpr std::int64_t k_tick_ns = 10'000'000;
constexpr std::uint16_t k_yaw_py = 16384;  // a quarter turn: MoveKeys::view_forward faces +y
constexpr double k_eps = 1e-9;
TickPoint const k_now = tickFromNanos(100 * k_tick_ns);

PlayerState bodyAt(double z_mm) {
    PlayerState p;
    p.spawn.agent_id = 3;
    p.spawn.suit_type = k_suit;
    p.live.vitals.energy = suit::describe(k_suit).energy;
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(0),
                                                  exactLengthFromMm(std::llround(z_mm))};
    p.live.body.prev_position = p.live.body.position;
    return p;
}

MovementConstraint freeHeading() { return MovementConstraint{std::nullopt}; }

AgentAction actionAt(ActionKind kind, TickPoint tick, std::uint64_t seq,
                     std::array<std::int8_t, 3> thrust) {
    AgentAction a;
    a.kind = kind;
    a.tick = tick;
    a.seq = seq;
    a.thrust = thrust;
    return a;
}

std::int32_t dashCost() { return suit::describe(k_suit).dash_energy_cost; }

// --- moveKeys / walkDirectionFor ---

TEST(MoveKeysTest, OpposedKeysCancelOnTheirAxis) {
    PlayerControls c;
    c.move_left = c.move_right = c.move_forward = c.move_back = true;
    MoveKeys const keys = moveKeys(c, freeHeading());
    EXPECT_EQ(keys.x, 0.0);
    EXPECT_EQ(keys.f, 0.0);
    EXPECT_EQ(keys.thrust[0], 0);
    EXPECT_EQ(keys.thrust[1], 0);
    EXPECT_FALSE(keys.engaged);
}

TEST(MoveKeysTest, SingleKeysGiveSignedAxesAndThrust) {
    PlayerControls c;
    c.move_left = true;
    c.move_forward = true;
    c.thrust_z = 1;
    MoveKeys const keys = moveKeys(c, freeHeading());
    EXPECT_EQ(keys.x, -1.0);
    EXPECT_EQ(keys.f, 1.0);
    EXPECT_EQ(keys.z, 1.0);
    EXPECT_EQ(keys.thrust, (std::array<std::int8_t, 3>{-1, 1, 1}));
    EXPECT_TRUE(keys.engaged);
}

TEST(MoveKeysTest, NoKeyIsNotEngaged) {
    MoveKeys const keys = moveKeys(PlayerControls{}, freeHeading());
    EXPECT_FALSE(keys.engaged);
    EXPECT_EQ(keys.thrust, (std::array<std::int8_t, 3>{0, 0, 0}));
}

TEST(MoveKeysTest, ClampedWalkIsTheSliceDirectionTimesXAndIgnoresForward) {
    Slice slice;
    slice.direction = Vec3d{0.6, 0.8, 0.0};
    MovementConstraint const clamped{slice};
    PlayerControls c;
    c.move_right = true;
    c.view_yaw = k_yaw_py;
    MoveKeys const right = moveKeys(c, clamped);
    EXPECT_NEAR(right.walk.x, 0.6, k_eps);
    EXPECT_NEAR(right.walk.y, 0.8, k_eps);
    EXPECT_NEAR(right.walk.z, 0.0, k_eps);
    c.move_forward = true;
    MoveKeys const right_forward = moveKeys(c, clamped);
    EXPECT_NEAR(right_forward.walk.x, right.walk.x, k_eps);
    EXPECT_NEAR(right_forward.walk.y, right.walk.y, k_eps);

    PlayerControls only_forward;
    only_forward.move_forward = true;
    EXPECT_FALSE(moveKeys(only_forward, clamped).engaged);
}

TEST(MoveKeysTest, UnclampedForwardFollowsTheViewAndRightIsClockwiseFromAbove) {
    PlayerControls c;
    c.view_yaw = k_yaw_py;
    c.move_forward = true;
    MoveKeys const fwd = moveKeys(c, freeHeading());
    EXPECT_NEAR(fwd.view_forward.x, 0.0, 1e-6);
    EXPECT_NEAR(fwd.view_forward.y, 1.0, 1e-6);
    EXPECT_NEAR(fwd.walk.x, fwd.view_forward.x, k_eps);
    EXPECT_NEAR(fwd.walk.y, fwd.view_forward.y, k_eps);

    c.move_forward = false;
    c.move_right = true;
    MoveKeys const right = moveKeys(c, freeHeading());
    EXPECT_NEAR(right.walk.x, right.view_forward.y, k_eps);
    EXPECT_NEAR(right.walk.y, -right.view_forward.x, k_eps);
    // Clockwise seen from +z: right x forward points up.
    EXPECT_GT(cross(right.walk, right.view_forward).z, 0.5);
}

TEST(MoveKeysTest, ViewForwardAtYawZeroFacesPlusX) {
    MoveKeys const keys = moveKeys(PlayerControls{}, freeHeading());
    EXPECT_NEAR(keys.view_forward.x, 1.0, 1e-9);
    EXPECT_NEAR(keys.view_forward.y, 0.0, 1e-9);
    EXPECT_EQ(keys.view_forward.z, 0.0);
}

TEST(MoveKeysTest, ViewForwardIsCosSinOfTheYaw) {
    PlayerControls c;
    c.view_yaw = k_yaw_py;
    MoveKeys const quarter = moveKeys(c, freeHeading());
    EXPECT_NEAR(quarter.view_forward.x, 0.0, 1e-6);
    EXPECT_NEAR(quarter.view_forward.y, 1.0, 1e-6);
    EXPECT_EQ(quarter.view_forward.z, 0.0);
    c.view_yaw = 5000;
    double const h = yawFromQuantum(c.view_yaw);
    MoveKeys const any = moveKeys(c, freeHeading());
    EXPECT_NEAR(any.view_forward.x, std::cos(h), 1e-9);
    EXPECT_NEAR(any.view_forward.y, std::sin(h), 1e-9);
}

TEST(WalkDirectionForTest, UnclampedDiagonalIsNotNormalized) {
    Vec3<double> const d = walkDirectionFor(freeHeading(), Vec3<double>{1.0, 0.0, 0.0}, 1.0, 1.0);
    EXPECT_NEAR(std::sqrt(dot(d, d)), std::sqrt(2.0), k_eps);
    EXPECT_EQ(d.z, 0.0);
}

// --- startSupport ---

// A shallow walkable ramp rising along +x, centred on the origin; its surface at x = 0 is at
// `surface_z_mm`. Its normal leans toward -x, so it differs from a flat ground's +z.
StructurePrimitive rampAt(double surface_z_mm) {
    StructurePrimitive s;
    s.kind = StructureKind::k_wedge;
    s.center_z_mm = surface_z_mm;
    s.half_x_mm = 2000.0;
    s.half_y_mm = 2000.0;
    s.half_z_mm = 50.0;
    return s;
}

double groundHeightMm(GameMap const& map) {
    StartSupport const probe =
        startSupport(bodyAt(0.0), map, std::span<StructurePrimitive const>{}, suitCapsule(k_suit));
    EXPECT_TRUE(probe.contact.ground.has_value());
    return probe.contact.ground->height_mm.numerical_value_in(mm);
}

void expectSameDirection(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_NEAR(a.x, b.x, 1e-9);
    EXPECT_NEAR(a.y, b.y, 1e-9);
    EXPECT_NEAR(a.z, b.z, 1e-9);
}

TEST(StartSupportTest, FeetWithinTheEpsilonOfTheGroundAreWalkGroundedOnItsNormal) {
    GameMap const map = flatFloor();
    double const h = groundHeightMm(map);
    for (double const dz : {0.0, k_ground_epsilon_mm}) {
        StartSupport const s = startSupport(
            bodyAt(h + dz), map, std::span<StructurePrimitive const>{}, suitCapsule(k_suit));
        ASSERT_TRUE(s.contact.ground.has_value());
        EXPECT_FALSE(s.face.supported);
        EXPECT_TRUE(s.walk_grounded) << "dz " << dz;
        expectSameDirection(s.normal, s.contact.ground->normal);
    }
}

TEST(StartSupportTest, FeetBelowTheGroundAreWalkGrounded) {
    GameMap const map = flatFloor();
    double const h = groundHeightMm(map);
    StartSupport const s = startSupport(bodyAt(h - 50.0), map,
                                        std::span<StructurePrimitive const>{}, suitCapsule(k_suit));
    EXPECT_TRUE(s.walk_grounded);
}

TEST(StartSupportTest, FeetPastTheEpsilonAreNotWalkGroundedButKeepTheGroundNormal) {
    GameMap const map = flatFloor();
    double const h = groundHeightMm(map);
    StartSupport const s = startSupport(bodyAt(h + k_ground_epsilon_mm + 1.0), map,
                                        std::span<StructurePrimitive const>{}, suitCapsule(k_suit));
    ASSERT_TRUE(s.contact.ground.has_value());
    EXPECT_FALSE(s.walk_grounded);
    expectSameDirection(s.normal, s.contact.ground->normal);
}

TEST(StartSupportTest, AStructureTopAboveTheGroundBearsTheBodyWithItsNormal) {
    GameMap const map = flatFloor();
    double const top = groundHeightMm(map) + 1000.0;
    std::vector<StructurePrimitive> const solids = {rampAt(top)};
    StartSupport const s = startSupport(bodyAt(top), map, solids, suitCapsule(k_suit));
    ASSERT_TRUE(s.face.supported);
    EXPECT_TRUE(s.walk_grounded);
    expectSameDirection(s.normal, s.face.normal);
    EXPECT_LT(s.normal.x, -1e-3);  // the ramp's, not the flat ground's
}

TEST(StartSupportTest, AFaceBelowTheWalkGroundingGroundDoesNotOverrideIt) {
    GameMap const map = flatFloor();
    double const h = groundHeightMm(map);
    std::vector<StructurePrimitive> const solids = {rampAt(h - 1.5)};
    StartSupport const s = startSupport(bodyAt(h), map, solids, suitCapsule(k_suit));
    ASSERT_TRUE(s.contact.ground.has_value());
    ASSERT_TRUE(s.face.supported);
    ASSERT_LT(s.face.height_mm, s.contact.ground->height_mm.numerical_value_in(mm));
    ASSERT_GT(std::abs(s.face.normal.x), 1e-3);
    EXPECT_TRUE(s.walk_grounded);
    expectSameDirection(s.normal, s.contact.ground->normal);
}

// --- jetEngaged ---

TEST(JetEngagedTest, FalseWithoutJetHeld) {
    PlayerState p = bodyAt(0.0);
    p.live.body.jetting = true;
    EXPECT_FALSE(jetEngaged(p, false));
    p.live.body.jetting = false;
    EXPECT_FALSE(jetEngaged(p, false));
}

TEST(JetEngagedTest, RunningBurnContinuesAtOneAndStopsAtZero) {
    PlayerState p = bodyAt(0.0);
    p.live.body.jetting = true;
    p.live.vitals.energy = 1;
    EXPECT_TRUE(jetEngaged(p, true));
    p.live.vitals.energy = 0;
    EXPECT_FALSE(jetEngaged(p, true));
}

TEST(JetEngagedTest, FreshPressNeedsTheInitiateAmount) {
    auto const initiate = static_cast<std::int32_t>(
        std::ceil(k_energy_drain_per_second * (k_jet_initiate_ms / 1000.0)));
    ASSERT_GT(initiate, 1);
    PlayerState p = bodyAt(0.0);
    p.live.body.jetting = false;
    p.live.vitals.energy = initiate;
    EXPECT_TRUE(jetEngaged(p, true));
    p.live.vitals.energy = initiate - 1;
    EXPECT_FALSE(jetEngaged(p, true));
}

// --- jetThrust ---

TEST(JetThrustTest, HoverCancelsGravityExactly) {
    GameMap const map = flatFloor();
    PlayerState const p = bodyAt(500.0);
    MoveKeys const keys = moveKeys(PlayerControls{}, freeHeading());
    JetThrust const jet = jetThrust(p, keys, map, suitCapsule(k_suit));
    EXPECT_TRUE(jet.hovers);
    EXPECT_EQ(jet.clearance_mm, -1.0);
    EXPECT_QUANTITY_EQ(Acceleration{0.0 * mm / (s * s)}, jet.accel.x);
    EXPECT_QUANTITY_EQ(Acceleration{0.0 * mm / (s * s)}, jet.accel.y);
    EXPECT_QUANTITY_EQ(Acceleration{k_gravity}, jet.accel.z);
}

TEST(JetThrustTest, AMovingHoverIsHoverJetAccelOfThePrevVelocityWithItsDrainShare) {
    GameMap const map = flatFloor();
    MoveKeys const keys = moveKeys(PlayerControls{}, freeHeading());
    for (suit::SuitType suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (std::array<std::int64_t, 3> v :
             {std::array<std::int64_t, 3>{0, 0, 0}, std::array<std::int64_t, 3>{100, 0, 0},
              std::array<std::int64_t, 3>{5000, -2000, 0}, std::array<std::int64_t, 3>{0, 0, -1000},
              std::array<std::int64_t, 3>{30'000, 0, -30'000}}) {
            // Near the floor: a hover takes no ground effect whatever the clearance.
            PlayerState p = bodyAt(300.0);
            p.spawn.suit_type = suit;
            p.live.body.velocity = Vec3<ExactSpeed>{v[0] * mm / s, v[1] * mm / s, v[2] * mm / s};
            JetThrust const jet = jetThrust(p, keys, map, suitCapsule(suit));
            Vec3<Acceleration> const want = hoverJetAccel(suit, Vec3<Speed>{p.live.body.velocity});
            EXPECT_TRUE(jet.hovers);
            EXPECT_EQ(jet.clearance_mm, -1.0);
            EXPECT_QUANTITY_EQ(want.x, jet.accel.x);
            EXPECT_QUANTITY_EQ(want.y, jet.accel.y);
            EXPECT_QUANTITY_EQ(want.z, jet.accel.z);
            EXPECT_EQ(jet.drain_share, hoverDrainShare(suit, want));
        }
    }
}

TEST(JetThrustTest, DirectedJetsPayTheFullDrain) {
    GameMap const map = flatFloor();
    PlayerControls up;
    up.thrust_z = 1;
    PlayerControls fwd;
    fwd.move_forward = true;
    PlayerControls down_right;
    down_right.thrust_z = -1;
    down_right.move_right = true;
    for (PlayerControls const& c : {up, fwd, down_right}) {
        for (double z_mm : {300.0, 20'000.0}) {
            PlayerState p = bodyAt(z_mm);
            p.live.body.velocity = Vec3<ExactSpeed>{4000 * mm / s, 0 * mm / s, -1000 * mm / s};
            JetThrust const jet =
                jetThrust(p, moveKeys(c, freeHeading()), map, suitCapsule(k_suit));
            EXPECT_FALSE(jet.hovers);
            EXPECT_EQ(jet.drain_share, 1.0);
        }
    }
}

// moveKeys resolves the move keys by the rule of steer.hpp: for every combination of the four
// move keys, two yaws and both constraint kinds.
TEST(MoveKeysTest, WalkAndEngagedFollowTheSteerRule) {
    Slice slice;
    slice.direction = Vec3d{0.6, 0.8, 0.0};
    MovementConstraint const constraints[] = {freeHeading(), MovementConstraint{slice}};
    for (MovementConstraint const& constraint : constraints) {
        for (std::uint16_t yaw : {std::uint16_t{0}, std::uint16_t{12345}}) {
            for (int bits = 0; bits < 16; ++bits) {
                PlayerControls c;
                c.view_yaw = yaw;
                c.move_left = (bits & 1) != 0;
                c.move_right = (bits & 2) != 0;
                c.move_forward = (bits & 4) != 0;
                c.move_back = (bits & 8) != 0;
                SteerAxes const axes = steerAxes(heldOf(c));
                Vec3<double> const walk =
                    steerWalkDirection(constraint, steerViewForward(yaw), axes.x, axes.f);
                MoveKeys const keys = moveKeys(c, constraint);
                EXPECT_EQ(keys.walk.x, walk.x) << bits << " " << yaw;
                EXPECT_EQ(keys.walk.y, walk.y) << bits << " " << yaw;
                EXPECT_EQ(keys.walk.z, walk.z) << bits << " " << yaw;
                EXPECT_EQ(keys.engaged, !jetHovers(walk, 0.0)) << bits << " " << yaw;
            }
        }
    }
}

TEST(JetThrustTest, DirectedJetFarFromSurfacesHasFullThrustAlongItsDirection) {
    GameMap const map = flatFloor();
    PlayerState const p = bodyAt(20'000.0);
    PlayerControls c;
    c.move_right = true;
    c.thrust_z = 1;
    MoveKeys const keys = moveKeys(c, MovementConstraint{});
    JetThrust const jet = jetThrust(p, keys, map, suitCapsule(k_suit));
    EXPECT_FALSE(jet.hovers);
    EXPECT_QUANTITY_NEAR(Acceleration{thrustAccel(k_suit)}, magnitude(jet.accel),
                         Acceleration{1e-6 * mm / (s * s)});
    // Along the unit vector of (walk, z): +x and +z in equal parts.
    EXPECT_QUANTITY_NEAR(jet.accel.x, jet.accel.z, Acceleration{1e-6 * mm / (s * s)});
    EXPECT_QUANTITY_NEAR(Acceleration{0.0 * mm / (s * s)}, jet.accel.y,
                         Acceleration{1e-6 * mm / (s * s)});
}

TEST(JetThrustTest, UpwardJetNearGroundIsStrongerThanFarAbove) {
    GameMap const map = flatFloor();
    ASSERT_LT(500.0, k_jet_ground_effect_range_mm);
    PlayerControls c;
    c.thrust_z = 1;
    MoveKeys const keys = moveKeys(c, freeHeading());
    JetThrust const near = jetThrust(bodyAt(500.0), keys, map, suitCapsule(k_suit));
    JetThrust const far = jetThrust(bodyAt(20'000.0), keys, map, suitCapsule(k_suit));
    EXPECT_GT(magnitude(near.accel), magnitude(far.accel));
    EXPECT_GE(near.clearance_mm, 0.0);
    EXPECT_EQ(far.clearance_mm, -1.0);
    EXPECT_GT(near.accel.z, 0.0 * mm / (s * s));
}

// --- gravityBearing / bearingGravity ---

TEST(GravityBearingTest, JettingBearsNothing) {
    SkiStart ski;
    ski.engaged = true;
    ski.surface.distance = Length{k_ski_layer};
    EXPECT_EQ(gravityBearing(true, ski, true), 0.0);
}

TEST(GravityBearingTest, EngagedSkiBearsTheLayerShareAtAndBeyondTheRamp) {
    SkiStart ski;
    ski.engaged = true;
    ski.surface.found = true;
    ski.surface.distance = Length{k_ski_layer};
    EXPECT_EQ(gravityBearing(false, ski, false), skiBearingShare(ski.surface.distance));
    EXPECT_EQ(gravityBearing(false, ski, false), 1.0);
    ski.surface.distance = Length{k_ski_layer} + Length{k_ski_layer_ramp} * 2.0;
    EXPECT_EQ(gravityBearing(false, ski, true), skiBearingShare(ski.surface.distance));
    EXPECT_EQ(gravityBearing(false, ski, true), 0.0);
}

TEST(GravityBearingTest, WalkGroundedBearsAllAirborneNone) {
    SkiStart const ski;
    EXPECT_EQ(gravityBearing(false, ski, true), 1.0);
    EXPECT_EQ(gravityBearing(false, ski, false), 0.0);
}

TEST(BearingGravityTest, FullBearingOnTheNormalCancelsGravityNoneLeavesIt) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<Acceleration> const free = bearingGravity(up, 0.0);
    EXPECT_QUANTITY_EQ(Acceleration{-k_gravity}, free.z);
    Vec3<Acceleration> const borne = bearingGravity(up, 1.0);
    EXPECT_QUANTITY_NEAR(Acceleration{0.0 * mm / (s * s)}, borne.z,
                         Acceleration{1e-9 * mm / (s * s)});
}

// --- takeDashes ---

std::array<std::int8_t, 3> const k_right{1, 0, 0};

TEST(TakeDashesTest, DecidingPressedAndGatedGivesOneDashAtNow) {
    PlayerState const p = bodyAt(0.0);
    PlayerInputState in;
    in.intents.dash_pressed = true;
    AuthoredActions authored(nullptr, k_now, 3);
    std::int32_t spent = 0;
    std::vector<AgentAction> const dashes =
        takeDashes(p, in, k_now, false, k_right, authored, &spent);
    ASSERT_EQ(dashes.size(), 1U);
    EXPECT_EQ(dashes[0].kind, ActionKind::k_dash);
    EXPECT_EQ(dashes[0].tick, k_now);
    EXPECT_EQ(dashes[0].thrust, k_right);
}

TEST(TakeDashesTest, DecidingPressedButGateClosedGivesNone) {
    PlayerState p = bodyAt(0.0);
    PlayerInputState in;
    in.intents.dash_pressed = true;
    AuthoredActions authored(nullptr, k_now, 3);
    std::int32_t spent = 0;
    EXPECT_TRUE(takeDashes(p, in, k_now, false, {0, 0, 0}, authored, &spent).empty());
    p.live.vitals.energy = dashCost() - 1;
    EXPECT_TRUE(takeDashes(p, in, k_now, false, k_right, authored, &spent).empty());
}

TEST(TakeDashesTest, DecidingNotPressedGivesNone) {
    AuthoredActions authored(nullptr, k_now, 3);
    std::int32_t spent = 0;
    EXPECT_TRUE(takeDashes(bodyAt(0.0), PlayerInputState{}, k_now, false, k_right, authored, &spent)
                    .empty());
}

TEST(TakeDashesTest, AnEmptyAuthoredListDecidesNoDashEvenPressed) {
    std::vector<AgentAction> const empty;
    PlayerInputState in;
    in.intents.dash_pressed = true;
    AuthoredActions authored(&empty, k_now, 3);
    std::int32_t spent = 0;
    EXPECT_TRUE(takeDashes(bodyAt(0.0), in, k_now, false, k_right, authored, &spent).empty());
    EXPECT_EQ(spent, 0);
}

TEST(TakeDashesTest, HeldRefusesLateAndInTime) {
    std::vector<AgentAction> const list = {
        actionAt(ActionKind::k_dash, k_now - 2 * k_tick_ns * ns, 1, k_right),
        actionAt(ActionKind::k_dash, k_now, 2, k_right)};
    AuthoredActions authored(&list, k_now, 3);
    std::int32_t spent = 0;
    EXPECT_TRUE(takeDashes(bodyAt(0.0), PlayerInputState{}, k_now, true, k_right, authored, &spent)
                    .empty());
    EXPECT_TRUE(authored.performed().empty());
    std::vector<RejectedAction> const refused = authored.refuseRest();
    EXPECT_EQ(refused.size(), 2U);
    EXPECT_EQ(spent, 0);
}

TEST(TakeDashesTest, ALateDashSpendsEnergySoTheNextLateDashIsRefused) {
    PlayerState p = bodyAt(0.0);
    p.live.vitals.energy = dashCost() + dashCost() / 2;
    std::vector<AgentAction> const list = {
        actionAt(ActionKind::k_dash, k_now - 3 * k_tick_ns * ns, 1, k_right),
        actionAt(ActionKind::k_dash, k_now - 2 * k_tick_ns * ns, 2, k_right)};
    AuthoredActions authored(&list, k_now, 3);
    std::int32_t spent = 0;
    std::vector<AgentAction> const dashes =
        takeDashes(p, PlayerInputState{}, k_now, false, k_right, authored, &spent);
    ASSERT_EQ(dashes.size(), 1U);
    EXPECT_EQ(dashes[0].seq, 1U);
    EXPECT_EQ(spent, dashCost());
    std::vector<RejectedAction> const refused = authored.refuseRest();
    ASSERT_EQ(refused.size(), 1U);
    EXPECT_EQ(refused[0].seq, 2U);
}

// --- takeJumps ---

TEST(TakeJumpsTest, DecidingPressedGroundedReadyJumpsAndStartsTheCooldown) {
    PlayerInputState in;
    in.intents.jump_pressed = true;
    AuthoredActions authored(nullptr, k_now, 3);
    JumpTake const take = takeJumps(bodyAt(0.0), in, k_now, false, true, k_right, authored);
    ASSERT_EQ(take.jumps.size(), 1U);
    EXPECT_EQ(take.jumps[0].kind, ActionKind::k_jump);
    EXPECT_EQ(take.jumps[0].tick, k_now);
    EXPECT_EQ(take.jumps[0].thrust, k_right);
    EXPECT_TRUE(take.rising_edge);
    EXPECT_EQ(take.cooldown, k_jump_min_interval);
}

TEST(TakeJumpsTest, DecidingPressedDuringCooldownOrAirborneIsRefusedAndTheCooldownDecays) {
    PlayerInputState in;
    in.intents.jump_pressed = true;
    PlayerState p = bodyAt(0.0);
    p.live.body.jump_cooldown_remaining = k_jump_min_interval;
    AuthoredActions authored(nullptr, k_now, 3);
    JumpTake const cooling = takeJumps(p, in, k_now, false, true, k_right, authored);
    EXPECT_TRUE(cooling.jumps.empty());
    EXPECT_FALSE(cooling.rising_edge);
    EXPECT_LT(cooling.cooldown, k_jump_min_interval);
    EXPECT_GT(cooling.cooldown, 0 * ns);

    JumpTake const airborne = takeJumps(bodyAt(0.0), in, k_now, false, false, k_right, authored);
    EXPECT_TRUE(airborne.jumps.empty());
    EXPECT_FALSE(airborne.rising_edge);
}

TEST(TakeJumpsTest, DecidingNotPressedGivesNone) {
    AuthoredActions authored(nullptr, k_now, 3);
    JumpTake const take =
        takeJumps(bodyAt(0.0), PlayerInputState{}, k_now, false, true, k_right, authored);
    EXPECT_TRUE(take.jumps.empty());
    EXPECT_FALSE(take.rising_edge);
    EXPECT_EQ(take.cooldown, 0 * ns);
}

TEST(TakeJumpsTest, AnEmptyAuthoredListDecidesNoJumpEvenPressed) {
    std::vector<AgentAction> const empty;
    PlayerInputState in;
    in.intents.jump_pressed = true;
    AuthoredActions authored(&empty, k_now, 3);
    JumpTake const take = takeJumps(bodyAt(0.0), in, k_now, false, true, k_right, authored);
    EXPECT_TRUE(take.jumps.empty());
    EXPECT_FALSE(take.rising_edge);
    EXPECT_EQ(take.cooldown, k_jump_min_interval);
}

TEST(TakeJumpsTest, AnEmptyAuthoredListWithTheGateClosedKeepsTheDecayedCooldown) {
    std::vector<AgentAction> const empty;
    PlayerInputState in;
    in.intents.jump_pressed = true;
    PlayerState p = bodyAt(0.0);
    p.live.body.jump_cooldown_remaining = k_jump_min_interval;
    AuthoredActions deciding(nullptr, k_now, 3);
    JumpTake const decided = takeJumps(p, in, k_now, false, true, k_right, deciding);
    ASSERT_TRUE(decided.jumps.empty());
    AuthoredActions authored(&empty, k_now, 3);
    JumpTake const take = takeJumps(p, in, k_now, false, true, k_right, authored);
    EXPECT_TRUE(take.jumps.empty());
    EXPECT_FALSE(take.rising_edge);
    EXPECT_LT(take.cooldown, k_jump_min_interval);
    EXPECT_EQ(take.cooldown, decided.cooldown);
}

TEST(TakeJumpsTest, HeldRefusesLateAndInTime) {
    std::vector<AgentAction> const list = {
        actionAt(ActionKind::k_jump, k_now - 2 * k_tick_ns * ns, 1, k_right),
        actionAt(ActionKind::k_jump, k_now, 2, k_right)};
    AuthoredActions authored(&list, k_now, 3);
    JumpTake const take =
        takeJumps(bodyAt(0.0), PlayerInputState{}, k_now, true, true, k_right, authored);
    EXPECT_TRUE(take.jumps.empty());
    EXPECT_FALSE(take.rising_edge);
    EXPECT_TRUE(authored.performed().empty());
    EXPECT_EQ(authored.refuseRest().size(), 2U);
}

TEST(TakeJumpsTest, ALateJumpSetsTheCooldownToTheIntervalLessItsLag) {
    TickPoint const tick = k_now - 3 * k_tick_ns * ns;
    std::vector<AgentAction> const list = {actionAt(ActionKind::k_jump, tick, 1, k_right)};
    AuthoredActions authored(&list, k_now, 3);
    JumpTake const take =
        takeJumps(bodyAt(0.0), PlayerInputState{}, k_now, false, true, k_right, authored);
    ASSERT_EQ(take.jumps.size(), 1U);
    EXPECT_TRUE(take.rising_edge);
    EXPECT_EQ(take.cooldown, k_jump_min_interval - (k_now - tick));
}

// --- applyJumps / applyDashes ---

TEST(ApplyJumpsTest, WithoutALockTheImpulseIsJumpImpulses) {
    std::vector<AgentAction> const jumps = {actionAt(ActionKind::k_jump, k_now, 1, k_right)};
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const view{1.0, 0.0, 0.0};
    Vec3<Speed> const v0{1.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    MovementConstraint const clamped{};
    Vec3<Speed> const out = applyJumps(jumps, SkiStart{}, up, clamped, view, k_suit, v0);
    Vec3<Speed> const expected =
        v0 + jumpImpulse(k_suit, v0, up, walkDirectionFor(clamped, view, 1.0, 0.0));
    EXPECT_QUANTITY_NEAR(expected.x, out.x, Speed{1e-9 * m / s});
    EXPECT_QUANTITY_NEAR(expected.y, out.y, Speed{1e-9 * m / s});
    EXPECT_QUANTITY_NEAR(expected.z, out.z, Speed{1e-9 * m / s});
}

TEST(ApplyJumpsTest, WithALockADirectionIntoTheFaceLosesThatPart) {
    // A face whose outward normal is -x: +x runs into it. Free heading, view along +y, so the
    // right key walks along +x.
    SkiStart locked;
    locked.engaged = true;
    locked.lock = true;
    locked.surface.found = true;
    locked.surface.normal = Vec3<double>{-1.0, 0.0, 0.0};
    Vec3<double> const view{0.0, 1.0, 0.0};
    std::vector<AgentAction> const jumps = {actionAt(ActionKind::k_jump, k_now, 1, k_right)};
    Vec3<Speed> const v0{0.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    ASSERT_GT(walkDirectionFor(freeHeading(), view, 1.0, 0.0).x, 0.5);
    Vec3<Speed> const with_lock =
        applyJumps(jumps, locked, locked.surface.normal, freeHeading(), view, k_suit, v0);
    Vec3<Speed> const without =
        applyJumps(jumps, SkiStart{}, locked.surface.normal, freeHeading(), view, k_suit, v0);
    EXPECT_LE(with_lock.x, 0.0 * m / s);
    EXPECT_LT(with_lock.x, without.x);
}

TEST(ApplyDashesTest, AirborneKeepsTheWorldDirection) {
    std::vector<AgentAction> const dashes = {actionAt(ActionKind::k_dash, k_now, 1, k_right)};
    Vec3<double> const slope_normal{-0.6, 0.0, 0.8};
    Vec3<Speed> const v0{0.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    Vec3<Speed> const out = applyDashes(dashes, false, slope_normal, MovementConstraint{},
                                        Vec3<double>{1.0, 0.0, 0.0}, k_suit, v0);
    EXPECT_QUANTITY_NEAR(Speed{dashImpulse(k_suit, 0.0)}, out.x, Speed{1e-9 * m / s});
    EXPECT_QUANTITY_NEAR(Speed{0.0 * m / s}, out.y, Speed{1e-9 * m / s});
    EXPECT_QUANTITY_NEAR(Speed{0.0 * m / s}, out.z, Speed{1e-9 * m / s});
}

TEST(ApplyDashesTest, GroundedProjectsOntoTheGroundPlane) {
    std::vector<AgentAction> const dashes = {actionAt(ActionKind::k_dash, k_now, 1, k_right)};
    // Ground rising along +x.
    Vec3<double> const slope_normal{-0.6, 0.0, 0.8};
    Vec3<Speed> const v0{0.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    Vec3<Speed> const out = applyDashes(dashes, true, slope_normal, MovementConstraint{},
                                        Vec3<double>{1.0, 0.0, 0.0}, k_suit, v0);
    EXPECT_QUANTITY_NEAR(Speed{0.0 * m / s}, dot(out, slope_normal), Speed{1e-9 * m / s});
    EXPECT_GT(out.x, 0.0 * m / s);
    EXPECT_GT(out.z, 0.0 * m / s);
    double const up = (out.z / magnitude(out)).numerical_value_in(mp_units::one);
    EXPECT_QUANTITY_NEAR(Speed{dashImpulse(k_suit, up)}, magnitude(out), Speed{1e-9 * m / s});
}

// --- flagCarryLoad ---

TEST(FlagCarryLoadTest, UnchangedWithoutTheFlag) {
    PlayerState p = bodyAt(0.0);
    p.live.arm.item = ArmItem::k_grenade;
    Vec3<Speed> const v0{0.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    Vec3<Speed> const v1{3.0 * m / s, 0.0 * m / s, 1.0 * m / s};
    Vec3<Speed> const out = flagCarryLoad(p, v0, v1, 0.0);
    EXPECT_QUANTITY_EQ(v1.x, out.x);
    EXPECT_QUANTITY_EQ(v1.y, out.y);
    EXPECT_QUANTITY_EQ(v1.z, out.z);
}

TEST(FlagCarryLoadTest, WithTheFlagANonGravityChangeIsResisted) {
    PlayerState p = bodyAt(0.0);
    p.live.arm.item = ArmItem::k_flag;
    Vec3<Speed> const v0{0.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    Vec3<Speed> const v1{3.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    Vec3<Speed> const out = flagCarryLoad(p, v0, v1, 0.0);
    EXPECT_LT(out.x, v1.x);
    EXPECT_GT(out.x, 0.0 * m / s);
}

TEST(FlagCarryLoadTest, WithTheFlagCarriedGravityAloneFromRestIsNotResisted) {
    PlayerState p = bodyAt(0.0);
    p.live.arm.item = ArmItem::k_flag;
    Vec3<Speed> const v0{0.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    Speed const fall = k_gravity * k_physics_tick;
    Vec3<Speed> const v1{0.0 * m / s, 0.0 * m / s, -fall};
    Vec3<Speed> const out = flagCarryLoad(p, v0, v1, 1.0);
    EXPECT_QUANTITY_NEAR(v1.z, out.z, Speed{1e-9 * m / s});
    EXPECT_QUANTITY_NEAR(Speed{0.0 * m / s}, out.x, Speed{1e-9 * m / s});
}

}  // namespace
}  // namespace unbound
