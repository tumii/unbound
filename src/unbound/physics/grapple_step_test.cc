#include "src/unbound/physics/grapple_step.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/grapple_state.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "src/unbound/world/structure_primitive.hpp"

// PLAN-grapple-physics: physics/grapple_step.hpp's kernel (grappleMaxLength, tetherImpulse), the
// per-tick pass applyGrappleTethers, and the end-to-end stepWorld scenarios named in the plan's
// own Test contract. Never pins the k_grapple_* tuning constants' own magnitudes (the plan's
// "Never test" list) -- every assertion below is a relation (direction, momentum conservation,
// monotonicity, a documented boundary) rather than a retunable number; where a constant is named
// symbolically (e.g. `k_grapple_full_stretch_force`) it is because the property under test is the
// FORMULA that uses it, not the number itself.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr SecondF64 k_dt = k_physics_tick;

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(y_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(z_mm))};
}

PlayerState agentAt(std::uint64_t id, double x_mm, double y_mm, double z_mm,
                    SuitType suit = SuitType::k_light) {
    PlayerState p;
    p.agent_id = id;
    p.suit_type = suit;
    p.position = pointAt(x_mm, y_mm, z_mm);
    p.prev_position = p.position;
    return p;
}

PlayerState makeGrapplerAt(std::uint64_t id, double x_mm, double y_mm, double z_mm,
                           SuitType suit = SuitType::k_light) {
    PlayerState p = agentAt(id, x_mm, y_mm, z_mm, suit);
    p.arm_item = ArmItem::k_grapple;
    return p;
}

Vec3<Length> capsuleCenter(PlayerState const& p) {
    Vec3<Length> const feet{p.position.x, p.position.y, p.position.z};
    return feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suitHeightMm(p.suit_type) / 2.0};
}

PlayerInputState aimAt(double x_mm, double y_mm, double z_mm) {
    PlayerInputState in;
    in.aim_target = pointAt(x_mm, y_mm, z_mm);
    return in;
}

// A big (100 m x 100 m) flat plane, well clear of every horizontal excursion the smoke tests
// below produce -- mirrors physics_world_test.cc's own makeFlatTestMap (a local, file-scoped
// fixture; every test file that needs a flat plane builds its own tiny one rather than sharing a
// single map builder across files).
GameMap bigFlatMap() {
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

GameMap bigFlatMapWithBox(double center_x_mm, double half_extent_mm, double center_z_mm) {
    GameMap map = bigFlatMap();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = center_x_mm;
    box.center_y_mm = 0.0;
    box.center_z_mm = center_z_mm;
    box.half_x_mm = half_extent_mm;
    box.half_y_mm = half_extent_mm;
    box.half_z_mm = half_extent_mm;
    map.structures.push_back(box);
    return map;
}

// Holds throw_held for one tick then releases it -- the same hold/release shape a real F-tap cast
// takes through stepWorld (physics_world_test.cc's own StepWorldGrappleTest).
WorldState worldAfterCastAttempt(GameMap const& map, PlayerState const& agent,
                                 PlayerInputState const& aim) {
    WorldState world;
    world.agents = {agent};
    PlayerInputState held = aim;
    held.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held};
    world = stepWorld(world, held_msg, map);

    PlayerInputState released = aim;
    released.throw_held = false;
    WorldInput released_msg;
    released_msg.agent_inputs = {released};
    return stepWorld(world, released_msg, map);
}

TetherEnd worldAnchorEnd(Vec3<Length> const& center) {
    return TetherEnd{center, Vec3<Speed>{}, std::nullopt};
}

TetherEnd bodyEnd(Vec3<Length> const& center, Vec3<Speed> const& velocity, KilogramF64 mass) {
    return TetherEnd{center, velocity, mass};
}

}  // namespace

// --- grappleMaxLength ---

TEST(GrappleMaxLengthTest, ZeroRestUsesTheMinimumStretch) {
    EXPECT_QUANTITY_NEAR(k_grapple_min_stretch_mm, grappleMaxLength(0.0 * m), 1e-6 * mm);
}

// 3 m rest: 20% = 0.6 m, under the 1 m floor -- max = 3 + 1 = 4 m.
TEST(GrappleMaxLengthTest, SmallRestUsesTheAbsoluteFloorNotThePercentage) {
    EXPECT_QUANTITY_NEAR(4.0 * m, grappleMaxLength(3.0 * m), 1e-6 * m);
}

// 20 m rest: 20% = 4 m, over the 1 m floor -- max = 24 m.
TEST(GrappleMaxLengthTest, LargeRestUsesThePercentageNotTheFloor) {
    EXPECT_QUANTITY_NEAR(24.0 * m, grappleMaxLength(20.0 * m), 1e-6 * m);
}

// 5 m rest: 20% == 1 m == the floor exactly -- max = 6 m, the boundary the plan's own test
// contract names.
TEST(GrappleMaxLengthTest, FiveMetreRestIsTheExactBoundaryWhereBothTermsAgree) {
    EXPECT_QUANTITY_NEAR(6.0 * m, grappleMaxLength(5.0 * m), 1e-6 * m);
}

TEST(GrappleMaxLengthTest, AlwaysStrictlyGreaterThanRest) {
    for (double const rest_m : {0.0, 0.001, 3.0, 5.0, 20.0, 500.0}) {
        Length const rest = rest_m * m;
        EXPECT_GT(grappleMaxLength(rest), rest) << "rest = " << rest_m << " m";
    }
}

// --- tetherImpulse ---

TEST(TetherImpulseTest, CoincidentEndsYieldZero) {
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m},
                                Vec3<Speed>{5 * m / s, -2 * m / s, 1 * m / s}, 100.0 * kg);
    TetherEnd const b = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m}, Vec3<Speed>{}, 100.0 * kg);

    TetherImpulse const out = tetherImpulse(a, b, 1.0 * m, 2.0 * m, k_dt);

    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_a.x);
    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_a.y);
    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_a.z);
    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_b.x);
    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_b.y);
    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_b.z);
}

TEST(TetherImpulseTest, TwoImmovableEndsYieldZeroRegardlessOfLength) {
    TetherEnd const a = worldAnchorEnd(Vec3<Length>{0 * m, 0 * m, 0 * m});
    TetherEnd const b = worldAnchorEnd(Vec3<Length>{1.5 * m, 0 * m, 0 * m});

    TetherImpulse const out = tetherImpulse(a, b, 1.0 * m, 2.0 * m, k_dt);

    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_a.x);
    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_b.x);
}

TEST(TetherImpulseTest, SlackBelowRestYieldsZeroRegardlessOfVelocity) {
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m},
                                Vec3<Speed>{9 * m / s, 0 * m / s, 0 * m / s}, 100.0 * kg);
    TetherEnd const b = worldAnchorEnd(Vec3<Length>{0.5 * m, 0 * m, 0 * m});  // L = 0.5 m < rest

    TetherImpulse const out = tetherImpulse(a, b, 1.0 * m, 2.0 * m, k_dt);

    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_a.x);
    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_b.x);
}

TEST(TetherImpulseTest, ExactlyAtRestYieldsZero) {
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m},
                                Vec3<Speed>{9 * m / s, 0 * m / s, 0 * m / s}, 100.0 * kg);
    TetherEnd const b = worldAnchorEnd(Vec3<Length>{1.0 * m, 0 * m, 0 * m});  // L == rest exactly

    TetherImpulse const out = tetherImpulse(a, b, 1.0 * m, 2.0 * m, k_dt);

    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_a.x);
}

// Spring, world anchor: at the exact midpoint of the stretch band, the force is exactly half of
// k_grapple_full_stretch_force (the linear-in-L shape of F(L) named by the plan's acceptance
// criteria) and the immovable anchor receives nothing.
TEST(TetherImpulseTest, SpringWorldAnchorAtHalfStretchPullsTheOwnerByHalfTheFullForce) {
    KilogramF64 const mass = LightSuit::mass();
    Length const rest = 1.0 * m;
    Length const max = 2.0 * m;
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m}, Vec3<Speed>{}, mass);
    TetherEnd const b = worldAnchorEnd(Vec3<Length>{(rest + max) / 2.0, 0 * m, 0 * m});

    TetherImpulse const out = tetherImpulse(a, b, rest, max, k_dt);

    Speed const expected = 0.5 * k_grapple_full_stretch_force / mass * k_dt;
    EXPECT_QUANTITY_NEAR(expected, out.delta_a.x, expected * 1e-9);
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_a.y, 1e-9 * m / s);
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_a.z, 1e-9 * m / s);
    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_b.x);
}

// At exactly L == max with zero relative velocity, v_sep + bias is exactly 0 (bias is 0 at L ==
// max, and the spring alone makes the pair approach, not separate) -- the hard stop never
// triggers, so the full force applies with no additional correction.
TEST(TetherImpulseTest, SpringWorldAnchorAtExactlyMaxWithNoVelocityAppliesOnlyTheFullForce) {
    KilogramF64 const mass = LightSuit::mass();
    Length const rest = 1.0 * m;
    Length const max = 2.0 * m;
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m}, Vec3<Speed>{}, mass);
    TetherEnd const b = worldAnchorEnd(Vec3<Length>{max, 0 * m, 0 * m});

    TetherImpulse const out = tetherImpulse(a, b, rest, max, k_dt);

    Speed const expected = k_grapple_full_stretch_force / mass * k_dt;
    EXPECT_QUANTITY_NEAR(expected, out.delta_a.x, expected * 1e-9);
}

TEST(TetherImpulseTest, SpringBetweenTwoBodiesConservesMomentumAndSplitsByInverseMass) {
    KilogramF64 const m_a = LightSuit::mass();
    KilogramF64 const m_b = HeavySuit::mass();
    Length const rest = 1.0 * m;
    Length const max = 2.0 * m;
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m}, Vec3<Speed>{}, m_a);
    TetherEnd const b = bodyEnd(Vec3<Length>{1.5 * m, 0 * m, 0 * m}, Vec3<Speed>{}, m_b);

    TetherImpulse const out = tetherImpulse(a, b, rest, max, k_dt);

    ASSERT_GT(out.delta_a.x.numerical_value_in(m / s), 0.0) << "test setup: must actually pull";
    auto const momentum_x = m_a * out.delta_a.x + m_b * out.delta_b.x;
    EXPECT_QUANTITY_NEAR(
        0.0 * kg * m / s, momentum_x,
        std::abs((m_a * out.delta_a.x).numerical_value_in(kg * m / s)) * 1e-9 * (kg * m / s));
    double const ratio = std::abs(out.delta_a.x.numerical_value_in(m / s)) /
                         std::abs(out.delta_b.x.numerical_value_in(m / s));
    EXPECT_NEAR(ratio, m_b.numerical_value_in(kg) / m_a.numerical_value_in(kg), 1e-6);
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_a.y, 1e-9 * m / s);
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_b.y, 1e-9 * m / s);
}

// Hard stop, world anchor: a body moving straight away at exactly L == max has its radial
// (separating) velocity exactly cancelled, while a purely tangential component alongside it
// passes through untouched -- the "flying past a fixed anchor keeps its tangential speed"
// property the design brief itself asks for.
TEST(TetherImpulseTest, HardStopWorldAnchorZeroesTheRadialVelocityLeavingTangentialUntouched) {
    KilogramF64 const mass = LightSuit::mass();
    Length const rest = 1.0 * m;
    Length const max = 2.0 * m;
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m},
                                Vec3<Speed>{-5.0 * m / s, 3.0 * m / s, 0 * m / s}, mass);
    TetherEnd const b = worldAnchorEnd(Vec3<Length>{max, 0 * m, 0 * m});

    TetherImpulse const out = tetherImpulse(a, b, rest, max, k_dt);

    Speed const new_radial = a.velocity.x + out.delta_a.x;  // n = +x here
    EXPECT_QUANTITY_NEAR(0.0 * m / s, new_radial, 1e-6 * m / s);
    EXPECT_QUANTITY_NEAR(3.0 * m / s, a.velocity.y + out.delta_a.y, 1e-9 * m / s)
        << "tangential velocity must pass through untouched";
    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_b.x);
}

// Past max with zero velocity: the correction pulls inward by at least the pure Baumgarte bias
// term (the plan's own "do not pin the sum with the spring exactly; assert >= and direction").
TEST(TetherImpulseTest, PastMaxWithNoVelocityPullsInwardAtLeastThePureBias) {
    KilogramF64 const mass = LightSuit::mass();
    Length const rest = 1.0 * m;
    Length const max = 2.0 * m;
    Length const overshoot = 0.1 * m;
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m}, Vec3<Speed>{}, mass);
    TetherEnd const b = worldAnchorEnd(Vec3<Length>{max + overshoot, 0 * m, 0 * m});

    TetherImpulse const out = tetherImpulse(a, b, rest, max, k_dt);

    Speed const pure_bias = k_grapple_constraint_bias * overshoot / k_dt;
    EXPECT_GT(out.delta_a.x.numerical_value_in(m / s), 0.0)
        << "must pull inward (toward the anchor, +x here)";
    EXPECT_GE(out.delta_a.x.numerical_value_in(m / s),
              pure_bias.numerical_value_in(m / s) * (1.0 - 1e-9));
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_a.y, 1e-9 * m / s);
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_a.z, 1e-9 * m / s);
}

TEST(TetherImpulseTest, HardStopTwoBodiesSeparatingZeroesRelativeRadialSpeedAndConservesMomentum) {
    KilogramF64 const m_a = LightSuit::mass();
    KilogramF64 const m_b = HeavySuit::mass();
    Length const rest = 1.0 * m;
    Length const max = 2.0 * m;
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m},
                                Vec3<Speed>{-5.0 * m / s, 0 * m / s, 0 * m / s}, m_a);
    TetherEnd const b = bodyEnd(Vec3<Length>{max, 0 * m, 0 * m},
                                Vec3<Speed>{5.0 * m / s, 0 * m / s, 0 * m / s}, m_b);

    TetherImpulse const out = tetherImpulse(a, b, rest, max, k_dt);

    Speed const new_a_x = a.velocity.x + out.delta_a.x;
    Speed const new_b_x = b.velocity.x + out.delta_b.x;
    EXPECT_QUANTITY_NEAR(0.0 * m / s, new_b_x - new_a_x, 1e-6 * m / s)
        << "no separating radial speed must remain";

    auto const momentum_x = m_a * out.delta_a.x + m_b * out.delta_b.x;
    EXPECT_NEAR(momentum_x.numerical_value_in(kg * m / s), 0.0, 1e-6);
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_a.y, 1e-9 * m / s);
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_b.y, 1e-9 * m / s);
}

// An approaching pair at exactly L == max (bias == 0, v_sep already negative) never triggers the
// hard-stop branch at all -- the result equals the same pure-spring computation at zero relative
// velocity (which is itself already approaching, per the spring's own pull).
TEST(TetherImpulseTest, ApproachingPairAtExactlyMaxReceivesOnlyTheSpringTerm) {
    KilogramF64 const m_a = LightSuit::mass();
    KilogramF64 const m_b = HeavySuit::mass();
    Length const rest = 1.0 * m;
    Length const max = 2.0 * m;
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m},
                                Vec3<Speed>{5.0 * m / s, 0 * m / s, 0 * m / s}, m_a);
    TetherEnd const b = bodyEnd(Vec3<Length>{max, 0 * m, 0 * m},
                                Vec3<Speed>{-5.0 * m / s, 0 * m / s, 0 * m / s}, m_b);
    TetherEnd const a_zero = bodyEnd(a.center, Vec3<Speed>{}, m_a);
    TetherEnd const b_zero = bodyEnd(b.center, Vec3<Speed>{}, m_b);

    TetherImpulse const actual = tetherImpulse(a, b, rest, max, k_dt);
    TetherImpulse const spring_only = tetherImpulse(a_zero, b_zero, rest, max, k_dt);

    EXPECT_QUANTITY_NEAR(spring_only.delta_a.x, actual.delta_a.x, 1e-9 * m / s);
    EXPECT_QUANTITY_NEAR(spring_only.delta_b.x, actual.delta_b.x, 1e-9 * m / s);
}

// --- applyGrappleTethers ---

TEST(ApplyGrappleTethersTest, NoTetheredAgentLeavesTheWorldUnchanged) {
    WorldState world;
    PlayerState agent = agentAt(1, 1000.0, 2000.0, 0.0);
    agent.velocity = Vec3<ExactSpeed>{500 * mm / s, -300 * mm / s, 0 * mm / s};
    agent.grapple_target = GrappleTargetKind::k_none;
    world.agents = {agent};
    FlagState flag;
    flag.phase = FlagPhase::k_dropped;
    world.flags = {flag};

    WorldState const before = world;
    applyGrappleTethers(&world, k_dt);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(toMillimeters(world.agents[0].position.x),
              toMillimeters(before.agents[0].position.x));
    EXPECT_QUANTITY_EQ(before.agents[0].velocity.x, world.agents[0].velocity.x);
    EXPECT_QUANTITY_EQ(before.agents[0].velocity.y, world.agents[0].velocity.y);
    EXPECT_QUANTITY_EQ(before.agents[0].velocity.z, world.agents[0].velocity.z);
    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_EQ(world.flags[0].phase, before.flags[0].phase);
}

TEST(ApplyGrappleTethersTest,
     WorldAnchorStretchedPullsTheOwnerTowardItAndLeavesPositionAndAnchorUnchanged) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);  // light capsule centre at (0,0,900)
    owner.grapple_target = GrappleTargetKind::k_world;
    owner.grapple_rest_length_mm = 5000;                                // max = 6000mm
    Vec3Point<ExactLength> const anchor = pointAt(6000.0, 0.0, 900.0);  // at the stop, level
    owner.grapple_anchor = anchor;
    world.agents = {owner};

    applyGrappleTethers(&world, k_dt);

    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& after = world.agents[0];
    EXPECT_GT(after.velocity.x, 0 * mm / s) << "must be pulled toward the anchor (+x)";
    EXPECT_EQ(toMillimeters(after.position.x), toMillimeters(owner.position.x))
        << "applyGrappleTethers only ever changes velocity";
    EXPECT_EQ(toMillimeters(after.grapple_anchor.x), toMillimeters(anchor.x));
    EXPECT_EQ(toMillimeters(after.grapple_anchor.z), toMillimeters(anchor.z));
}

TEST(ApplyGrappleTethersTest,
     HookedAgentPresentMovesBothVelocitiesConservingMomentumAndTracksTheAnchor) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0, SuitType::k_light);
    owner.grapple_target = GrappleTargetKind::k_agent;
    owner.grapple_target_id = 2;
    owner.grapple_rest_length_mm = 5000;
    PlayerState target = agentAt(2, 6000.0, 0.0, 0.0, SuitType::k_heavy);
    world.agents = {owner, target};

    applyGrappleTethers(&world, k_dt);

    ASSERT_EQ(world.agents.size(), 2u);
    PlayerState const& owner_after = world.agents[0];
    PlayerState const& target_after = world.agents[1];
    EXPECT_GT(owner_after.velocity.x, 0 * mm / s);
    EXPECT_LT(target_after.velocity.x, 0 * mm / s);

    double const m_owner = LightSuit::mass().numerical_value_in(kg);
    double const m_target = HeavySuit::mass().numerical_value_in(kg);
    double const p_x = m_owner * owner_after.velocity.x.numerical_value_in(mm / s) +
                       m_target * target_after.velocity.x.numerical_value_in(mm / s);
    // Each end's velocity is independently rounded to the nearest whole mm/s (applyGrappleTethers'
    // own \detail: "rounded through toExactSpeedVec"), so momentum conservation only holds up to
    // 0.5 mm/s of quantization on each end -- (m_owner + m_target) * 0.5 is that budget.
    EXPECT_NEAR(p_x, 0.0, (m_owner + m_target) * 0.5);

    Vec3<Length> const target_center = capsuleCenter(target);
    EXPECT_NEAR(static_cast<double>(toMillimeters(owner_after.grapple_anchor.x)),
                target_center.x.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(owner_after.grapple_anchor.z)),
                target_center.z.numerical_value_in(mm), 1.0);
}

TEST(ApplyGrappleTethersTest, HookedAgentGoneDetachesTheOwner) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.grapple_target = GrappleTargetKind::k_agent;
    owner.grapple_target_id = 99;  // no such agent
    owner.grapple_rest_length_mm = 5000;
    owner.grapple_anchor = pointAt(6000.0, 0.0, 0.0);
    world.agents = {owner};

    applyGrappleTethers(&world, k_dt);

    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& after = world.agents[0];
    EXPECT_EQ(after.grapple_target, GrappleTargetKind::k_none);
    EXPECT_EQ(after.grapple_target_id, 0u);
    EXPECT_EQ(after.grapple_rest_length_mm, 0);
    EXPECT_EQ(after.grapple_remaining_ns, 0 * ns);
}

TEST(ApplyGrappleTethersTest, HookedAgentSpawnHeldDetachesTheOwnerAndLeavesTheTargetUntouched) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.grapple_target = GrappleTargetKind::k_agent;
    owner.grapple_target_id = 2;
    owner.grapple_rest_length_mm = 5000;
    PlayerState target = agentAt(2, 6000.0, 0.0, 0.0);
    target.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    Vec3<ExactSpeed> const target_velocity_before = target.velocity;
    world.agents = {owner, target};

    applyGrappleTethers(&world, k_dt);

    ASSERT_EQ(world.agents.size(), 2u);
    EXPECT_EQ(world.agents[0].grapple_target, GrappleTargetKind::k_none);
    EXPECT_EQ(world.agents[0].grapple_target_id, 0u);
    EXPECT_EQ(world.agents[0].grapple_rest_length_mm, 0);
    EXPECT_QUANTITY_EQ(target_velocity_before.x, world.agents[1].velocity.x);
    EXPECT_QUANTITY_EQ(target_velocity_before.y, world.agents[1].velocity.y);
    EXPECT_QUANTITY_EQ(target_velocity_before.z, world.agents[1].velocity.z);
}

TEST(ApplyGrappleTethersTest, HookedAgentDeadDetachesTheOwnerAndLeavesTheTargetUntouched) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.grapple_target = GrappleTargetKind::k_agent;
    owner.grapple_target_id = 2;
    owner.grapple_rest_length_mm = 5000;
    PlayerState target = agentAt(2, 6000.0, 0.0, 0.0);
    target.armor = 0;
    Vec3<ExactSpeed> const target_velocity_before = target.velocity;
    world.agents = {owner, target};

    applyGrappleTethers(&world, k_dt);

    ASSERT_EQ(world.agents.size(), 2u);
    EXPECT_EQ(world.agents[0].grapple_target, GrappleTargetKind::k_none);
    EXPECT_QUANTITY_EQ(target_velocity_before.x, world.agents[1].velocity.x);
}

TEST(ApplyGrappleTethersTest,
     HookedFlagDroppedAndStretchedGoesFlyingAndTheAnchorTracksItsPoleMidpoint) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.grapple_target = GrappleTargetKind::k_flag;
    owner.grapple_target_id = 0;
    owner.grapple_rest_length_mm = 5000;
    FlagState flag;
    flag.phase = FlagPhase::k_dropped;
    flag.position = pointAt(6000.0, 0.0, 0.0);  // pole base; midpoint z = 1500
    world.agents = {owner};
    world.flags = {flag};

    applyGrappleTethers(&world, k_dt);

    ASSERT_EQ(world.flags.size(), 1u);
    FlagState const& flag_after = world.flags[0];
    EXPECT_EQ(flag_after.phase, FlagPhase::k_flying);
    EXPECT_NE(flag_after.velocity.x.numerical_value_in(mm / s), 0);

    ASSERT_EQ(world.agents.size(), 1u);
    double const expected_mid_z = k_flag_pole_height_mm.numerical_value_in(mm) / 2.0;
    EXPECT_NEAR(static_cast<double>(toMillimeters(world.agents[0].grapple_anchor.z)),
                expected_mid_z, 1.0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(world.agents[0].grapple_anchor.x)), 6000.0, 1.0);
}

TEST(ApplyGrappleTethersTest, HookedFlagSlackStaysDropped) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.grapple_target = GrappleTargetKind::k_flag;
    owner.grapple_target_id = 0;
    owner.grapple_rest_length_mm = 5000;
    FlagState flag;
    flag.phase = FlagPhase::k_dropped;
    flag.position = pointAt(1000.0, 0.0, 0.0);  // well under the 5m rest length
    world.agents = {owner};
    world.flags = {flag};

    applyGrappleTethers(&world, k_dt);

    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_EQ(world.flags[0].phase, FlagPhase::k_dropped);
}

TEST(ApplyGrappleTethersTest, HookedFlagIndexOutOfRangeDetachesTheOwner) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.grapple_target = GrappleTargetKind::k_flag;
    owner.grapple_target_id = 5;  // no such flag
    owner.grapple_rest_length_mm = 5000;
    world.agents = {owner};

    applyGrappleTethers(&world, k_dt);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents[0].grapple_target, GrappleTargetKind::k_none);
    EXPECT_EQ(world.agents[0].grapple_target_id, 0u);
    EXPECT_EQ(world.agents[0].grapple_rest_length_mm, 0);
}

TEST(ApplyGrappleTethersTest, HookedFlagHomeOrCarriedDetachesTheOwner) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_carried}) {
        WorldState world;
        PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
        owner.grapple_target = GrappleTargetKind::k_flag;
        owner.grapple_target_id = 0;
        owner.grapple_rest_length_mm = 5000;
        FlagState flag;
        flag.phase = phase;
        flag.position = pointAt(6000.0, 0.0, 0.0);
        world.agents = {owner};
        world.flags = {flag};

        applyGrappleTethers(&world, k_dt);

        EXPECT_EQ(world.agents[0].grapple_target, GrappleTargetKind::k_none)
            << "phase " << static_cast<int>(phase);
    }
}

TEST(ApplyGrappleTethersTest, TwoAgentsHookingEachOtherBothTrackTheOthersAnchorAndMoveTogether) {
    WorldState world;
    PlayerState first = agentAt(1, 0.0, 0.0, 0.0);
    first.grapple_target = GrappleTargetKind::k_agent;
    first.grapple_target_id = 2;
    first.grapple_rest_length_mm = 5000;
    PlayerState second = agentAt(2, 6000.0, 0.0, 0.0);
    second.grapple_target = GrappleTargetKind::k_agent;
    second.grapple_target_id = 1;
    second.grapple_rest_length_mm = 5000;
    world.agents = {first, second};

    applyGrappleTethers(&world, k_dt);

    ASSERT_EQ(world.agents.size(), 2u);
    Vec3<Length> const first_center = capsuleCenter(first);
    Vec3<Length> const second_center = capsuleCenter(second);
    EXPECT_NEAR(static_cast<double>(toMillimeters(world.agents[0].grapple_anchor.x)),
                second_center.x.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(world.agents[1].grapple_anchor.x)),
                first_center.x.numerical_value_in(mm), 1.0);
    EXPECT_GT(world.agents[0].velocity.x, 0 * mm / s) << "pulled toward the other, +x";
    EXPECT_LT(world.agents[1].velocity.x, 0 * mm / s) << "pulled toward the other, -x";
}

// --- stepWorld smoke (the plan's own "Test contract" scenarios (1)-(4)) ---

TEST(StepWorldGrappleSmokeTest, ReleaseOnABoxAttachesAKWorldTargetAtRoughlyTwentyMeters) {
    GameMap const map = bigFlatMapWithBox(21000.0, 1000.0, 900.0);  // near face at 20 m
    PlayerState const agent = makeGrapplerAt(5, 0.0, 0.0, 0.0);

    WorldState world;
    world.agents = {agent};
    PlayerInputState held = aimAt(21000.0, 0.0, 900.0);
    held.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held};
    world = stepWorld(world, held_msg, map);
    ASSERT_EQ(world.agents.front().grapple_target, GrappleTargetKind::k_none)
        << "test setup: still held, must not have cast yet";

    PlayerInputState released = held;
    released.throw_held = false;
    WorldInput released_msg;
    released_msg.agent_inputs = {released};
    world = stepWorld(world, released_msg, map);

    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& after = world.agents.front();
    EXPECT_EQ(after.grapple_target, GrappleTargetKind::k_world);
    EXPECT_NEAR(static_cast<double>(after.grapple_rest_length_mm), 20000.0, 500.0);
    EXPECT_EQ(after.grapple_remaining_ns, 0 * ns);
}

// A light suit given a tangential push around a k_world anchor stays inside the hard stop's
// radius (horizontal distance -- the plan's own way of sidestepping gravity's vertical sag, see
// the Test contract) and never reverses its sense of rotation around the anchor.
TEST(StepWorldGrappleSmokeTest,
     TangentialSpeedPastAWorldAnchorStaysWithinMaxLengthAndNeverReversesRotation) {
    GameMap const map = bigFlatMapWithBox(6000.0, 1000.0, 900.0);  // near face at 5 m
    PlayerState const agent = makeGrapplerAt(5, 0.0, 0.0, 0.0);
    WorldState world = worldAfterCastAttempt(map, agent, aimAt(6000.0, 0.0, 900.0));
    ASSERT_EQ(world.agents.front().grapple_target, GrappleTargetKind::k_world)
        << "test setup: the cast must have hit the box";

    PlayerState hooked = world.agents.front();
    // Lift well clear of the ground before swinging -- the tether's own max length allows a
    // vertical excursion large enough to reach the flat floor at z = 0 otherwise, which would
    // introduce ground contact into what is meant to be a pure tether-kernel exercise. The
    // k_world anchor is an immovable fixed point (grapple_step.hpp's own \detail), never
    // re-derived from the map, so lifting it by the same amount keeps the cord's own 3D length --
    // and so tetherImpulse's hard stop, a 3D radius -- exactly what it was pre-lift, instead of
    // opening up an enormous vertical overstretch (the anchor stayed at the box's own height,
    // roughly ground level) that would swamp the tangential push this test exercises.
    ExactLength const original_z = hooked.position.z;
    hooked.position.z = 50'000 * mm;
    hooked.prev_position = hooked.position;
    hooked.grapple_anchor.z = hooked.grapple_anchor.z + (hooked.position.z - original_z);

    double const anchor_x = static_cast<double>(toMillimeters(hooked.grapple_anchor.x));
    double const anchor_y = static_cast<double>(toMillimeters(hooked.grapple_anchor.y));
    double const cord_x = static_cast<double>(toMillimeters(hooked.position.x)) - anchor_x;
    double const cord_y = static_cast<double>(toMillimeters(hooked.position.y)) - anchor_y;
    double const cord_len = std::sqrt(cord_x * cord_x + cord_y * cord_y);
    ASSERT_GT(cord_len, 1.0) << "test setup: the agent must not sit on top of the anchor";
    double const tangential_speed_mm_s = 40'000.0;
    hooked.velocity = Vec3<ExactSpeed>{
        static_cast<std::int64_t>(-cord_y / cord_len * tangential_speed_mm_s) * mm / s,
        static_cast<std::int64_t>(cord_x / cord_len * tangential_speed_mm_s) * mm / s, 0 * mm / s};
    world.agents = {hooked};
    // WorldState::constraint defaults to CLAMPED (the 2D origin/+x slice, world_state.hpp's own
    // \detail): every tick would otherwise project position and horizontal velocity back onto
    // y = 0, killing this scenario's whole y-tangent push (the box, and so the anchor, sits at
    // y = 0 too, so the tangential direction here is almost entirely along y) and turning it into
    // a degenerate 2D drop under gravity instead of the free orbit "never reverses rotation" means
    // to exercise.
    world.constraint = freeHeading();

    Length const rest = static_cast<double>(hooked.grapple_rest_length_mm) * mm;
    double const max_len_mm = grappleMaxLength(rest).numerical_value_in(mm);

    WorldInput const idle;  // no jets, no move keys
    double prev_cross = 0.0;
    bool have_prev = false;
    for (int t = 0; t < 200; ++t) {
        world = stepWorld(world, idle, map);
        ASSERT_EQ(world.agents.size(), 1u) << "tick " << t;
        PlayerState const& a = world.agents.front();
        double const dx = static_cast<double>(toMillimeters(a.position.x)) - anchor_x;
        double const dy = static_cast<double>(toMillimeters(a.position.y)) - anchor_y;
        EXPECT_LE(std::sqrt(dx * dx + dy * dy), max_len_mm + 200.0) << "tick " << t;

        double const vx = a.velocity.x.numerical_value_in(mm / s);
        double const vy = a.velocity.y.numerical_value_in(mm / s);
        double const cross = dx * vy - dy * vx;
        if (have_prev) EXPECT_GE(prev_cross * cross, 0.0) << "rotation flipped at tick " << t;
        prev_cross = cross;
        have_prev = true;
    }
}

TEST(StepWorldGrappleSmokeTest,
     LightHookingAHeavyPullsTheHeavyAndReversesTheLightsOutwardVelocity) {
    GameMap const map = bigFlatMap();
    PlayerState const light = makeGrapplerAt(1, 0.0, 0.0, 0.0, SuitType::k_light);
    PlayerState const heavy = agentAt(2, 10'000.0, 0.0, 0.0, SuitType::k_heavy);
    double const heavy_center_z_mm = suitHeightMm(SuitType::k_heavy).numerical_value_in(mm) / 2.0;

    WorldState world;
    world.agents = {light, heavy};
    PlayerInputState held = aimAt(10'000.0, 0.0, heavy_center_z_mm);
    held.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held, PlayerInputState{}};
    world = stepWorld(world, held_msg, map);

    PlayerInputState released = held;
    released.throw_held = false;
    WorldInput released_msg;
    released_msg.agent_inputs = {released, PlayerInputState{}};
    world = stepWorld(world, released_msg, map);

    ASSERT_EQ(world.agents.size(), 2u);
    ASSERT_EQ(world.agents[0].grapple_target, GrappleTargetKind::k_agent)
        << "test setup: the cast must have hooked the heavy agent";
    EXPECT_EQ(world.agents[0].grapple_target_id, heavy.agent_id);

    std::int64_t const heavy_x_before = toMillimeters(world.agents[1].position.x);
    world.agents[0].velocity = Vec3<ExactSpeed>{-20'000 * mm / s, 0 * mm / s, 0 * mm / s};

    WorldInput idle_two;
    idle_two.agent_inputs = {PlayerInputState{}, PlayerInputState{}};
    for (int t = 0; t < 100; ++t) world = stepWorld(world, idle_two, map);

    ASSERT_EQ(world.agents.size(), 2u);
    EXPECT_LT(toMillimeters(world.agents[1].position.x), heavy_x_before)
        << "the heavy must be pulled toward the light";
    EXPECT_GT(world.agents[0].velocity.x, 0 * mm / s)
        << "the light's outward velocity must have reversed toward the heavy";
}

TEST(StepWorldGrappleSmokeTest, MissIntoOpenAirLeavesTheTargetNoneAndHorizontalVelocityUntouched) {
    GameMap const map = bigFlatMap();
    WorldState world;
    PlayerState const agent = makeGrapplerAt(9, 0.0, 0.0, 0.0);
    world.agents = {agent};

    PlayerInputState held = aimAt(0.0, 0.0, 40'000.0);  // straight up: nothing in the way
    held.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held};
    world = stepWorld(world, held_msg, map);
    Vec3<ExactSpeed> const velocity_before_release = world.agents.front().velocity;

    PlayerInputState released = held;
    released.throw_held = false;
    WorldInput released_msg;
    released_msg.agent_inputs = {released};
    world = stepWorld(world, released_msg, map);

    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& after = world.agents.front();
    EXPECT_EQ(after.grapple_target, GrappleTargetKind::k_none);
    EXPECT_EQ(after.grapple_remaining_ns, k_grapple_line_ns);
    EXPECT_QUANTITY_EQ(velocity_before_release.x, after.velocity.x);
    EXPECT_QUANTITY_EQ(velocity_before_release.y, after.velocity.y);
}

// Regression for the art-critic's screenshot finding (scene tether_up): an agent tethered to a
// k_world anchor at its own height, 4 m away -- the cord's rest length equal to that cast
// distance, so at attach it sits exactly on the slack/spring boundary (tetherImpulse's own
// \detail: "Slack, L <= rest: zeros"). Holding jet straight up must make it rise -- the spring
// force is tiny near L == rest, so jet thrust dominates -- until the band's hard stop
// (grappleMaxLength(rest)) catches it; it must never freeze in place well short of that.
TEST(StepWorldGrappleSmokeTest, JetStraightUpTightensASlackCordInsteadOfFreezingAtTheGround) {
    GameMap const map = bigFlatMap();
    WorldState world;
    PlayerState agent = makeGrapplerAt(1, 0.0, 0.0, 0.0);
    agent.energy = 1'000'000;  // isolate the tether's own behaviour from jet-fuel exhaustion
    double const capsule_center_z_mm = suitHeightMm(SuitType::k_light).numerical_value_in(mm) / 2.0;
    agent.grapple_target = GrappleTargetKind::k_world;
    agent.grapple_anchor = pointAt(4000.0, 0.0, capsule_center_z_mm);  // 4 m away, agent's height
    agent.grapple_rest_length_mm = 4000;                               // exactly the cast distance
    world.agents = {agent};

    Length const rest = 4.0 * m;
    double const max_mm = grappleMaxLength(rest).numerical_value_in(mm);

    PlayerInputState jet;
    jet.jet_held = true;
    jet.thrust_z = 1;
    WorldInput input;
    input.agent_inputs = {jet};

    auto const distance_to_anchor_mm = [&](PlayerState const& a) {
        Vec3<Length> const center = capsuleCenter(a);
        double const dx = center.x.numerical_value_in(mm) - 4000.0;
        double const dy = center.y.numerical_value_in(mm) - 0.0;
        double const dz = center.z.numerical_value_in(mm) - capsule_center_z_mm;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };

    // Scans for the reported symptom directly: many consecutive ticks with near-zero speed while
    // the agent is still comfortably short of the hard stop (as opposed to legitimately hovering
    // once it actually reaches the stop, or a single tick's speed passing through zero at the top
    // of a bounce). Continuous unopposed thrust plus an undamped spring/hard-stop pair can
    // legitimately overshoot and swing back once the agent nears the anchor's own height (the
    // system has no built-in energy loss beyond the bias term), so this test does not assume any
    // particular trajectory PAST the stop -- only that nothing freezes it well short of one.
    double dist_at_600ms = -1.0;
    int longest_freeze_run = 0;
    int current_freeze_run = 0;
    int current_freeze_start_tick = -1;
    int reported_freeze_tick = -1;
    for (int t = 1; t <= 250; ++t) {
        world = stepWorld(world, input, map);
        ASSERT_EQ(world.agents.size(), 1u) << "tick " << t;
        PlayerState const& a = world.agents.front();
        double const dist = distance_to_anchor_mm(a);
        EXPECT_LE(dist, max_mm + 300.0) << "tick " << t << ": past the hard stop";
        if (t == 60) dist_at_600ms = dist;

        double const vx = a.velocity.x.numerical_value_in(mm / s);
        double const vy = a.velocity.y.numerical_value_in(mm / s);
        double const vz = a.velocity.z.numerical_value_in(mm / s);
        double const speed_mm_s = std::sqrt(vx * vx + vy * vy + vz * vz);
        bool const frozen_well_short_of_the_stop = speed_mm_s < 20.0 && dist < max_mm - 500.0;
        if (frozen_well_short_of_the_stop) {
            if (current_freeze_run == 0) current_freeze_start_tick = t;
            ++current_freeze_run;
        } else {
            current_freeze_run = 0;
        }
        if (current_freeze_run > longest_freeze_run) {
            longest_freeze_run = current_freeze_run;
            reported_freeze_tick = current_freeze_start_tick;
        }
    }

    ASSERT_GE(dist_at_600ms, 0.0);
    EXPECT_GT(dist_at_600ms, 4000.0 + 300.0)
        << "600 ms of unopposed jet thrust must have visibly tightened the cord past its rest "
           "length (tetherImpulse's own spring-vs-slack boundary) -- got only "
        << dist_at_600ms << " mm from a 4000 mm rest";
    EXPECT_LT(longest_freeze_run, 15)
        << "velocity stayed near zero for " << longest_freeze_run
        << " consecutive ticks starting at tick " << reported_freeze_tick << " while still over "
        << "500 mm short of the " << max_mm
        << " mm hard stop -- the cord must only arrest the "
           "rise AT the stop, never freeze it partway up a slack-to-taut band";
}

}  // namespace unbound
