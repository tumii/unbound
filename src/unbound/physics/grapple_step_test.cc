#include "src/unbound/physics/grapple_step.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// physics/grapple_step.hpp's kernel (grappleMaxLength, tetherImpulse), the
// per-tick pass applyGrappleTethers, and the end-to-end stepWorld scenarios. Never pins the
// k_grapple_* tuning constants' own magnitudes -- every assertion below is a relation (direction,
// momentum conservation, monotonicity, a documented boundary) rather than a retunable number; where
// a constant is named symbolically (e.g.
// `extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->full_stretch_force`) it is because
// the property under test is the FORMULA that uses it, not the number itself.
namespace unbound {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = suit::describe(state.spawn.suit_type).grenades;
    return state;
}

using namespace mp_units::si::unit_symbols;

constexpr SecondF64 k_dt = k_physics_tick;

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(y_mm)),
                                  exactLengthFromMm(static_cast<std::int64_t>(z_mm))};
}

PlayerState agentAt(std::uint64_t id, double x_mm, double y_mm, double z_mm,
                    suit::SuitType suit = suit::SuitType::k_light) {
    PlayerState p = freshAgent();
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.body.position = pointAt(x_mm, y_mm, z_mm);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

PlayerState makeGrapplerAt(std::uint64_t id, double x_mm, double y_mm, double z_mm,
                           suit::SuitType suit = suit::SuitType::k_light) {
    PlayerState p = agentAt(id, x_mm, y_mm, z_mm, suit);
    p.live.arm.item = ArmItem::k_grapple;
    return p;
}

Vec3<Length> capsuleCenter(PlayerState const& p) {
    Vec3<Length> const feet{p.live.body.position.x, p.live.body.position.y, p.live.body.position.z};
    return feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(p.spawn.suit_type).height / 2.0};
}

PlayerInputState aimAt(double x_mm, double y_mm, double z_mm) {
    PlayerInputState in;
    in.controls.aim_target = pointAt(x_mm, y_mm, z_mm);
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

// Ticks a held throw key needs for the grapple's charge to reach its spin-up
// (armSpinupNs(k_grapple)), one physics tick per stepWorld.
std::int64_t grappleSpinupTicks() {
    return toNanos(armSpinupNs(ArmItem::k_grapple)) / k_physics_tick_ns;
}

// Holds throw_held until the charge reaches the grapple's spin-up, then releases it -- the
// release tick is the cast tick (physics_world_test.cc's own StepWorldGrappleTest).
WorldState worldAfterCastAttempt(GameMap const& map, PlayerState const& agent,
                                 PlayerInputState const& aim) {
    WorldState world;
    world.agents = {agent};
    PlayerInputState held = aim;
    held.intents.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held};
    for (std::int64_t t = 0; t < grappleSpinupTicks(); ++t) world = stepWorld(world, held_msg, map);

    PlayerInputState released = aim;
    released.intents.throw_held = false;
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

// A box structure centered on y=0, matching grapple_test.cc's own makeBox -- used below to build
// straight-line wrap/unwrap geometry for updateGrappleBends.
StructurePrimitive boxAt(double center_x_mm, double half_x_mm, double half_y_mm, double half_z_mm,
                         double center_z_mm) {
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = center_x_mm;
    box.center_y_mm = 0.0;
    box.center_z_mm = center_z_mm;
    box.half_x_mm = half_x_mm;
    box.half_y_mm = half_y_mm;
    box.half_z_mm = half_z_mm;
    return box;
}

// The shared height every updateGrappleBends fixture below sweeps at, so a box's face-on contact
// lands exactly on the swept line (no z component to account for).
constexpr double k_k_wrap_z_mm = 1000.0;

Vec3<Length> wrapPoint(double x_mm, double y_mm) {
    return Vec3<Length>{x_mm * mm, y_mm * mm, k_k_wrap_z_mm * mm};
}

// updateGrappleBends's own \pre: owner->grapple.target != k_none.
PlayerState wrapOwner() {
    PlayerState owner = freshAgent();
    owner.live.grapple.target = GrappleTargetKind::k_world;
    return owner;
}

void expectPointsNear(Vec3Point<ExactLength> const& actual, Vec3Point<ExactLength> const& expected,
                      double tol_mm = 1.0) {
    EXPECT_NEAR(static_cast<double>(toMillimeters(actual.x)),
                static_cast<double>(toMillimeters(expected.x)), tol_mm);
    EXPECT_NEAR(static_cast<double>(toMillimeters(actual.y)),
                static_cast<double>(toMillimeters(expected.y)), tol_mm);
    EXPECT_NEAR(static_cast<double>(toMillimeters(actual.z)),
                static_cast<double>(toMillimeters(expected.z)), tol_mm);
}

}  // namespace

// --- grappleMaxLength ---

TEST(GrappleMaxLengthTest, ZeroRestUsesTheMinimumStretch) {
    EXPECT_QUANTITY_NEAR(extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->min_stretch,
                         grappleMaxLength(0.0 * m), 1e-6 * mm);
}

// 3 m rest: 20% = 0.6 m, under the 1 m floor -- max = 3 + 1 = 4 m.
TEST(GrappleMaxLengthTest, SmallRestUsesTheAbsoluteFloorNotThePercentage) {
    EXPECT_QUANTITY_NEAR(4.0 * m, grappleMaxLength(3.0 * m), 1e-6 * m);
}

// 20 m rest: 20% = 4 m, over the 1 m floor -- max = 24 m.
TEST(GrappleMaxLengthTest, LargeRestUsesThePercentageNotTheFloor) {
    EXPECT_QUANTITY_NEAR(24.0 * m, grappleMaxLength(20.0 * m), 1e-6 * m);
}

// 5 m rest: 20% == 1 m == the floor exactly -- max = 6 m, the boundary.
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
// extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->full_stretch_force (the linear-in-L
// shape of F(L)) and the immovable anchor receives nothing.
TEST(TetherImpulseTest, SpringWorldAnchorAtHalfStretchPullsTheOwnerByHalfTheFullForce) {
    KilogramF64 const mass = suit::describe(suit::SuitType::k_light).mass;
    Length const rest = 1.0 * m;
    Length const max = 2.0 * m;
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m}, Vec3<Speed>{}, mass);
    TetherEnd const b = worldAnchorEnd(Vec3<Length>{(rest + max) / 2.0, 0 * m, 0 * m});

    TetherImpulse const out = tetherImpulse(a, b, rest, max, k_dt);

    Speed const expected =
        0.5 * extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->full_stretch_force / mass *
        k_dt;
    EXPECT_QUANTITY_NEAR(expected, out.delta_a.x, expected * 1e-9);
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_a.y, 1e-9 * m / s);
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_a.z, 1e-9 * m / s);
    EXPECT_QUANTITY_EQ(0.0 * m / s, out.delta_b.x);
}

// At exactly L == max with zero relative velocity, v_sep + bias is exactly 0 (bias is 0 at L ==
// max, and the spring alone makes the pair approach, not separate) -- the hard stop never
// triggers, so the full force applies with no additional correction.
TEST(TetherImpulseTest, SpringWorldAnchorAtExactlyMaxWithNoVelocityAppliesOnlyTheFullForce) {
    KilogramF64 const mass = suit::describe(suit::SuitType::k_light).mass;
    Length const rest = 1.0 * m;
    Length const max = 2.0 * m;
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m}, Vec3<Speed>{}, mass);
    TetherEnd const b = worldAnchorEnd(Vec3<Length>{max, 0 * m, 0 * m});

    TetherImpulse const out = tetherImpulse(a, b, rest, max, k_dt);

    Speed const expected =
        extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->full_stretch_force / mass * k_dt;
    EXPECT_QUANTITY_NEAR(expected, out.delta_a.x, expected * 1e-9);
}

TEST(TetherImpulseTest, SpringBetweenTwoBodiesConservesMomentumAndSplitsByInverseMass) {
    KilogramF64 const m_a = suit::describe(suit::SuitType::k_light).mass;
    KilogramF64 const m_b = suit::describe(suit::SuitType::k_heavy).mass;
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
    KilogramF64 const mass = suit::describe(suit::SuitType::k_light).mass;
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
// term (the sum is not pinned with the spring exactly; assert >= and direction).
TEST(TetherImpulseTest, PastMaxWithNoVelocityPullsInwardAtLeastThePureBias) {
    KilogramF64 const mass = suit::describe(suit::SuitType::k_light).mass;
    Length const rest = 1.0 * m;
    Length const max = 2.0 * m;
    Length const overshoot = 0.1 * m;
    TetherEnd const a = bodyEnd(Vec3<Length>{0 * m, 0 * m, 0 * m}, Vec3<Speed>{}, mass);
    TetherEnd const b = worldAnchorEnd(Vec3<Length>{max + overshoot, 0 * m, 0 * m});

    TetherImpulse const out = tetherImpulse(a, b, rest, max, k_dt);

    Speed const pure_bias =
        extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->constraint_bias * overshoot /
        k_dt;
    EXPECT_GT(out.delta_a.x.numerical_value_in(m / s), 0.0)
        << "must pull inward (toward the anchor, +x here)";
    EXPECT_GE(out.delta_a.x.numerical_value_in(m / s),
              pure_bias.numerical_value_in(m / s) * (1.0 - 1e-9));
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_a.y, 1e-9 * m / s);
    EXPECT_QUANTITY_NEAR(0.0 * m / s, out.delta_a.z, 1e-9 * m / s);
}

TEST(TetherImpulseTest, HardStopTwoBodiesSeparatingZeroesRelativeRadialSpeedAndConservesMomentum) {
    KilogramF64 const m_a = suit::describe(suit::SuitType::k_light).mass;
    KilogramF64 const m_b = suit::describe(suit::SuitType::k_heavy).mass;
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
    KilogramF64 const m_a = suit::describe(suit::SuitType::k_light).mass;
    KilogramF64 const m_b = suit::describe(suit::SuitType::k_heavy).mass;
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

// --- updateGrappleBends ---
//
// Every fixture sweeps a straight line at a shared
// z (kWrapZMm) along +x, so a box centered on that line produces a face-on contact whose bend
// point is exact to within a millimetre (the box's own face plus one hook radius), not just a
// resolution-bounded estimate.

// (a) Nothing between owner and far end: no bend forms, returns false.
TEST(UpdateGrappleBendsTest, ClearLineMakesNoChangeAndReturnsFalse) {
    PlayerState owner = wrapOwner();
    Vec3<Length> const owner_end = wrapPoint(0.0, 0.0);
    Vec3<Length> const far_end = wrapPoint(20000.0, 0.0);

    bool const cut =
        updateGrappleBends(&owner, owner_end, far_end, std::span<StructurePrimitive const>{});

    EXPECT_FALSE(cut);
    EXPECT_EQ(owner.live.grapple.bend_count, 0);
}

// (b) A single box centered on the owner<->far_end line: one bend forms at the box's own +x face
// (the side the far_end-sourced sweep meets first) plus one hook radius, within 1mm.
TEST(UpdateGrappleBendsTest, ABoxBetweenFormsOneBendAtContactPlusHookRadius) {
    PlayerState owner = wrapOwner();
    Vec3<Length> const owner_end = wrapPoint(0.0, 0.0);
    Vec3<Length> const far_end = wrapPoint(30000.0, 0.0);
    std::vector<StructurePrimitive> const solids = {
        boxAt(10000.0, 500.0, 1000.0, 1000.0, k_k_wrap_z_mm)};

    bool const cut = updateGrappleBends(&owner, owner_end, far_end, solids);

    EXPECT_FALSE(cut);
    ASSERT_EQ(owner.live.grapple.bend_count, 1);
    double const expected_x_mm =
        10000.0 + 500.0 +
        weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
    expectPointsNear(owner.live.grapple.bends[0], pointAt(expected_x_mm, 0.0, k_k_wrap_z_mm));
}

// (c) Calling again with the same unchanged geometry adds no second bend: the unwrap sweep (the
// direct far_end->owner_end line) still finds the same box, so the bend is kept; the wrap sweep
// (bends[0]->owner_end) excludes that same box (already resting on it) and finds nothing else.
TEST(UpdateGrappleBendsTest, RepeatingTheSameCallAddsNoSecondBend) {
    PlayerState owner = wrapOwner();
    Vec3<Length> const owner_end = wrapPoint(0.0, 0.0);
    Vec3<Length> const far_end = wrapPoint(30000.0, 0.0);
    std::vector<StructurePrimitive> const solids = {
        boxAt(10000.0, 500.0, 1000.0, 1000.0, k_k_wrap_z_mm)};

    ASSERT_FALSE(updateGrappleBends(&owner, owner_end, far_end, solids));
    ASSERT_EQ(owner.live.grapple.bend_count, 1);
    Vec3Point<ExactLength> const first_bend = owner.live.grapple.bends[0];

    bool const cut = updateGrappleBends(&owner, owner_end, far_end, solids);

    EXPECT_FALSE(cut);
    EXPECT_EQ(owner.live.grapple.bend_count, 1);
    expectPointsNear(owner.live.grapple.bends[0], first_bend, 0.0);
}

// (d) A second, nearer-to-owner box: once it is in the way too, the next call adds its own bend at
// the FRONT of grapple.bends (nearest the owner), pushing the pre-existing farther bend to index 1.
TEST(UpdateGrappleBendsTest, ASecondNearerBoxAddsABendAtTheFrontNearestTheOwner) {
    PlayerState owner = wrapOwner();
    Vec3<Length> const owner_end = wrapPoint(0.0, 0.0);
    Vec3<Length> const far_end = wrapPoint(30000.0, 0.0);
    StructurePrimitive const far_box = boxAt(20000.0, 500.0, 1000.0, 1000.0, k_k_wrap_z_mm);
    StructurePrimitive const near_box = boxAt(10000.0, 500.0, 1000.0, 1000.0, k_k_wrap_z_mm);
    std::vector<StructurePrimitive> const one_box = {far_box};
    std::vector<StructurePrimitive> const two_boxes = {far_box, near_box};

    ASSERT_FALSE(updateGrappleBends(&owner, owner_end, far_end, one_box));
    ASSERT_EQ(owner.live.grapple.bend_count, 1);
    Vec3Point<ExactLength> const far_bend = owner.live.grapple.bends[0];

    bool const cut = updateGrappleBends(&owner, owner_end, far_end, two_boxes);

    EXPECT_FALSE(cut);
    ASSERT_EQ(owner.live.grapple.bend_count, 2);
    EXPECT_LT(toMillimeters(owner.live.grapple.bends[0].x),
              toMillimeters(owner.live.grapple.bends[1].x))
        << "bends[0] must be the nearer-to-owner bend";
    // The pre-existing far bend must still be there, now at index 1.
    expectPointsNear(owner.live.grapple.bends[1], far_bend, 0.0);
}

// (e) A third box between the owner and the nearest existing bend: the wrap would need a third
// bend, so this returns true (the caller cuts) and leaves grapple.bends/grapple.bend_count
// untouched.
TEST(UpdateGrappleBendsTest, AThirdBoxReturnsTrueAndLeavesBendsUntouched) {
    PlayerState owner = wrapOwner();
    Vec3<Length> const owner_end = wrapPoint(0.0, 0.0);
    Vec3<Length> const far_end = wrapPoint(30000.0, 0.0);
    StructurePrimitive const far_box = boxAt(20000.0, 500.0, 1000.0, 1000.0, k_k_wrap_z_mm);
    StructurePrimitive const near_box = boxAt(10000.0, 500.0, 1000.0, 1000.0, k_k_wrap_z_mm);
    StructurePrimitive const third_box = boxAt(5000.0, 500.0, 1000.0, 1000.0, k_k_wrap_z_mm);
    std::vector<StructurePrimitive> const one_box = {far_box};
    std::vector<StructurePrimitive> const two_boxes = {far_box, near_box};
    std::vector<StructurePrimitive> const three_boxes = {far_box, near_box, third_box};

    ASSERT_FALSE(updateGrappleBends(&owner, owner_end, far_end, one_box));
    ASSERT_FALSE(updateGrappleBends(&owner, owner_end, far_end, two_boxes));
    ASSERT_EQ(owner.live.grapple.bend_count, 2);
    ASSERT_NE(toMillimeters(owner.live.grapple.bends[0].x),
              toMillimeters(owner.live.grapple.bends[1].x))
        << "test setup: must be two DISTINCT bends (one per box), not the same box wrapped twice";
    std::array<Vec3Point<ExactLength>, 2> const bends_before = owner.live.grapple.bends;

    bool const cut = updateGrappleBends(&owner, owner_end, far_end, three_boxes);

    EXPECT_TRUE(cut);
    ASSERT_EQ(owner.live.grapple.bend_count, 2);
    expectPointsNear(owner.live.grapple.bends[0], bends_before[0], 0.0);
    expectPointsNear(owner.live.grapple.bends[1], bends_before[1], 0.0);
}

// (f) The owner moved (sideways, off the box's own y-extent) to a line that is clear again: the
// unwrap step drops bends[0], one per call.
TEST(UpdateGrappleBendsTest, OwnerMovedToAClearLineDropsTheBend) {
    PlayerState owner = wrapOwner();
    Vec3<Length> const owner_end = wrapPoint(0.0, 0.0);
    Vec3<Length> const far_end = wrapPoint(30000.0, 0.0);
    std::vector<StructurePrimitive> const solids = {
        boxAt(10000.0, 500.0, 1000.0, 1000.0, k_k_wrap_z_mm)};

    ASSERT_FALSE(updateGrappleBends(&owner, owner_end, far_end, solids));
    ASSERT_EQ(owner.live.grapple.bend_count, 1);

    // At the box's own x (half_y = 1000mm), the far_end->moved_owner_end line now sits at y ~=
    // 4000mm -- well clear.
    Vec3<Length> const moved_owner_end = wrapPoint(0.0, 6000.0);

    bool const cut = updateGrappleBends(&owner, moved_owner_end, far_end, solids);

    EXPECT_FALSE(cut);
    EXPECT_EQ(owner.live.grapple.bend_count, 0);
}

// --- applyGrappleTethers ---

TEST(ApplyGrappleTethersTest, NoTetheredAgentLeavesTheWorldUnchanged) {
    WorldState world;
    PlayerState agent = agentAt(1, 1000.0, 2000.0, 0.0);
    agent.live.body.velocity = Vec3<ExactSpeed>{500 * mm / s, -300 * mm / s, 0 * mm / s};
    agent.live.grapple.target = GrappleTargetKind::k_none;
    world.agents = {agent};
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    world.flags = {flag};

    WorldState const before = world;
    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(toMillimeters(world.agents[0].live.body.position.x),
              toMillimeters(before.agents[0].live.body.position.x));
    EXPECT_QUANTITY_EQ(before.agents[0].live.body.velocity.x, world.agents[0].live.body.velocity.x);
    EXPECT_QUANTITY_EQ(before.agents[0].live.body.velocity.y, world.agents[0].live.body.velocity.y);
    EXPECT_QUANTITY_EQ(before.agents[0].live.body.velocity.z, world.agents[0].live.body.velocity.z);
    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_EQ(world.flags[0].live.phase, before.flags[0].live.phase);
}

TEST(ApplyGrappleTethersTest,
     WorldAnchorStretchedPullsTheOwnerTowardItAndLeavesPositionAndAnchorUnchanged) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);  // light capsule centre at (0,0,900)
    owner.live.grapple.target = GrappleTargetKind::k_world;
    owner.live.grapple.rest_length_mm = 5000;                           // max = 6000mm
    Vec3Point<ExactLength> const anchor = pointAt(6000.0, 0.0, 900.0);  // at the stop, level
    owner.live.grapple.anchor = anchor;
    world.agents = {owner};

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& after = world.agents[0];
    EXPECT_GT(after.live.body.velocity.x, 0 * mm / s) << "must be pulled toward the anchor (+x)";
    EXPECT_EQ(toMillimeters(after.live.body.position.x), toMillimeters(owner.live.body.position.x))
        << "applyGrappleTethers only ever changes velocity";
    EXPECT_EQ(toMillimeters(after.live.grapple.anchor.x), toMillimeters(anchor.x));
    EXPECT_EQ(toMillimeters(after.live.grapple.anchor.z), toMillimeters(anchor.z));
}

TEST(ApplyGrappleTethersTest,
     HookedAgentPresentMovesBothVelocitiesConservingMomentumAndTracksTheAnchor) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0, suit::SuitType::k_light);
    owner.live.grapple.target = GrappleTargetKind::k_agent;
    owner.live.grapple.target_id = 2;
    owner.live.grapple.rest_length_mm = 5000;
    PlayerState target = agentAt(2, 6000.0, 0.0, 0.0, suit::SuitType::k_heavy);
    world.agents = {owner, target};

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ASSERT_EQ(world.agents.size(), 2u);
    PlayerState const& owner_after = world.agents[0];
    PlayerState const& target_after = world.agents[1];
    EXPECT_GT(owner_after.live.body.velocity.x, 0 * mm / s);
    EXPECT_LT(target_after.live.body.velocity.x, 0 * mm / s);

    double const m_owner = suit::describe(suit::SuitType::k_light).mass.numerical_value_in(kg);
    double const m_target = suit::describe(suit::SuitType::k_heavy).mass.numerical_value_in(kg);
    double const p_x = m_owner * owner_after.live.body.velocity.x.numerical_value_in(mm / s) +
                       m_target * target_after.live.body.velocity.x.numerical_value_in(mm / s);
    // Each end's velocity is independently rounded to the nearest whole mm/s (applyGrappleTethers'
    // own \detail: "rounded through toExactSpeedVec"), so momentum conservation only holds up to
    // 0.5 mm/s of quantization on each end -- (m_owner + m_target) * 0.5 is that budget.
    EXPECT_NEAR(p_x, 0.0, (m_owner + m_target) * 0.5);

    Vec3<Length> const target_center = capsuleCenter(target);
    EXPECT_NEAR(static_cast<double>(toMillimeters(owner_after.live.grapple.anchor.x)),
                target_center.x.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(owner_after.live.grapple.anchor.z)),
                target_center.z.numerical_value_in(mm), 1.0);
}

TEST(ApplyGrappleTethersTest, HookedAgentGoneDetachesTheOwner) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.target = GrappleTargetKind::k_agent;
    owner.live.grapple.target_id = 99;  // no such agent
    owner.live.grapple.rest_length_mm = 5000;
    owner.live.grapple.anchor = pointAt(6000.0, 0.0, 0.0);
    world.agents = {owner};

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& after = world.agents[0];
    EXPECT_EQ(after.live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(after.live.grapple.target_id, 0u);
    EXPECT_EQ(after.live.grapple.rest_length_mm, 0);
    EXPECT_EQ(after.live.grapple.remaining_ns, 0 * ns);
}

TEST(ApplyGrappleTethersTest, HookedAgentSpawnHeldDetachesTheOwnerAndLeavesTheTargetUntouched) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.target = GrappleTargetKind::k_agent;
    owner.live.grapple.target_id = 2;
    owner.live.grapple.rest_length_mm = 5000;
    PlayerState target = agentAt(2, 6000.0, 0.0, 0.0);
    target.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    Vec3<ExactSpeed> const target_velocity_before = target.live.body.velocity;
    world.agents = {owner, target};

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ASSERT_EQ(world.agents.size(), 2u);
    EXPECT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(world.agents[0].live.grapple.target_id, 0u);
    EXPECT_EQ(world.agents[0].live.grapple.rest_length_mm, 0);
    EXPECT_QUANTITY_EQ(target_velocity_before.x, world.agents[1].live.body.velocity.x);
    EXPECT_QUANTITY_EQ(target_velocity_before.y, world.agents[1].live.body.velocity.y);
    EXPECT_QUANTITY_EQ(target_velocity_before.z, world.agents[1].live.body.velocity.z);
}

TEST(ApplyGrappleTethersTest, HookedAgentDeadDetachesTheOwnerAndLeavesTheTargetUntouched) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.target = GrappleTargetKind::k_agent;
    owner.live.grapple.target_id = 2;
    owner.live.grapple.rest_length_mm = 5000;
    PlayerState target = agentAt(2, 6000.0, 0.0, 0.0);
    target.live.vitals.armor = 0;
    Vec3<ExactSpeed> const target_velocity_before = target.live.body.velocity;
    world.agents = {owner, target};

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ASSERT_EQ(world.agents.size(), 2u);
    EXPECT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_QUANTITY_EQ(target_velocity_before.x, world.agents[1].live.body.velocity.x);
}

TEST(ApplyGrappleTethersTest,
     HookedFlagDroppedAndStretchedGoesFlyingAndTheAnchorTracksItsPoleMidpoint) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.target = GrappleTargetKind::k_flag;
    owner.live.grapple.target_id = 0;
    owner.live.grapple.rest_length_mm = 5000;
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(6000.0, 0.0, 0.0);  // pole base; midpoint z = 1500
    world.agents = {owner};
    world.flags = {flag};

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ASSERT_EQ(world.flags.size(), 1u);
    FlagState const& flag_after = world.flags[0];
    EXPECT_EQ(flag_after.live.phase, FlagPhase::k_flying);
    EXPECT_NE(flag_after.live.velocity.x.numerical_value_in(mm / s), 0);

    ASSERT_EQ(world.agents.size(), 1u);
    double const expected_mid_z = k_flag_pole_height_mm.numerical_value_in(mm) / 2.0;
    EXPECT_NEAR(static_cast<double>(toMillimeters(world.agents[0].live.grapple.anchor.z)),
                expected_mid_z, 1.0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(world.agents[0].live.grapple.anchor.x)), 6000.0,
                1.0);
}

TEST(ApplyGrappleTethersTest, HookedFlagSlackStaysDropped) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.target = GrappleTargetKind::k_flag;
    owner.live.grapple.target_id = 0;
    owner.live.grapple.rest_length_mm = 5000;
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(1000.0, 0.0, 0.0);  // well under the 5m rest length
    world.agents = {owner};
    world.flags = {flag};

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
}

// A pull on a flag goes through its flag projectile.

WorldState stretchedFlagWorld(FlagPhase phase) {
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.target = GrappleTargetKind::k_flag;
    owner.live.grapple.target_id = 0;
    owner.live.grapple.rest_length_mm = 5000;
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(6000.0, 0.0, 0.0);
    flag.live.launches = 4;
    flag.live.return_remaining_ns = 7'000'000'000 * ns;
    world.agents = {owner};
    world.flags = {flag};
    if (phase == FlagPhase::k_flying) {
        launchFlagProjectile(&world, 0, flag.live.position,
                             Vec3<ExactSpeed>{2000 * (mm / s), 0 * (mm / s), 0 * (mm / s)}, 9,
                             true);
    }
    return world;
}

ProjectileState const* flagRoundOf(WorldState const& world, std::size_t index) {
    for (ProjectileState const& p : world.projectiles) {
        if (p.spawn.id == flagProjectileId(index, world.flags[index].live.launches)) return &p;
    }
    return nullptr;
}

TEST(ApplyGrappleTethersTest, PullingAPlantedFlagLaunchesItsFlagProjectileKeepingTheTimer) {
    WorldState world = stretchedFlagWorld(FlagPhase::k_dropped);
    NanosecondI64 const running = world.flags[0].live.return_remaining_ns;

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    FlagState const& flag = world.flags[0];
    ASSERT_EQ(flag.live.phase, FlagPhase::k_flying);
    EXPECT_EQ(flag.live.launches, 5u);
    EXPECT_EQ(flag.live.return_remaining_ns, running);
    ProjectileState const* round = flagRoundOf(world, 0);
    ASSERT_NE(round, nullptr);
    EXPECT_EQ(round->spawn.owner, 1u) << "owner is the grappler";
    EXPECT_EQ(round->spawn.weapon, weapon::WeaponType::k_flag_throw);
    EXPECT_LT(round->live.velocity.x, 0 * mm / s) << "pulled toward the grappler";
    EXPECT_QUANTITY_EQ(flag.live.velocity.x, round->live.velocity.x);
}

TEST(ApplyGrappleTethersTest, PullingAFlyingFlagReAimsItsFlagProjectile) {
    WorldState world = stretchedFlagWorld(FlagPhase::k_flying);
    ASSERT_NE(flagRoundOf(world, 0), nullptr);
    Vec3<ExactSpeed> const before = flagRoundOf(world, 0)->live.velocity;

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_flying);
    EXPECT_EQ(world.projectiles.size(), 1u) << "no second flag round";
    ProjectileState const* round = flagRoundOf(world, 0);
    ASSERT_NE(round, nullptr);
    EXPECT_LT(round->live.velocity.x, before.x)
        << "the pull slows its flight away from the grappler";
    EXPECT_QUANTITY_EQ(world.flags[0].live.velocity.x, round->live.velocity.x);
    EXPECT_QUANTITY_EQ(world.flags[0].live.velocity.z, round->live.velocity.z);
}

TEST(ApplyGrappleTethersTest, AFlagRoundThatCameToRestThisTickStaysAtRestAndIsPlanted) {
    WorldState world = stretchedFlagWorld(FlagPhase::k_flying);
    ASSERT_EQ(world.projectiles.size(), 1u);
    world.projectiles[0].live.motion = ProjectileMotion::k_stuck;  // landed this tick
    world.projectiles[0].live.velocity = Vec3<ExactSpeed>{};
    world.flags[0].live.velocity = Vec3<ExactSpeed>{};

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ProjectileState const* round = flagRoundOf(world, 0);
    ASSERT_NE(round, nullptr);
    EXPECT_EQ(round->live.motion, ProjectileMotion::k_stuck) << "the pull does not un-land it";

    advanceFlags(&world, GameMap{}, 10'000'000 * ns, nullptr);
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped) << "advanceFlags plants it";
}

TEST(ApplyGrappleTethersTest, HookedFlagIndexOutOfRangeDetachesTheOwner) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.target = GrappleTargetKind::k_flag;
    owner.live.grapple.target_id = 5;  // no such flag
    owner.live.grapple.rest_length_mm = 5000;
    world.agents = {owner};

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(world.agents[0].live.grapple.target_id, 0u);
    EXPECT_EQ(world.agents[0].live.grapple.rest_length_mm, 0);
}

TEST(ApplyGrappleTethersTest, HookedFlagHomeOrCarriedDetachesTheOwner) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_carried}) {
        WorldState world;
        PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
        owner.live.grapple.target = GrappleTargetKind::k_flag;
        owner.live.grapple.target_id = 0;
        owner.live.grapple.rest_length_mm = 5000;
        FlagState flag;
        flag.live.phase = phase;
        flag.live.position = pointAt(6000.0, 0.0, 0.0);
        world.agents = {owner};
        world.flags = {flag};

        applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

        EXPECT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_none)
            << "phase " << static_cast<int>(phase);
    }
}

TEST(ApplyGrappleTethersTest, TwoAgentsHookingEachOtherBothTrackTheOthersAnchorAndMoveTogether) {
    WorldState world;
    PlayerState first = agentAt(1, 0.0, 0.0, 0.0);
    first.live.grapple.target = GrappleTargetKind::k_agent;
    first.live.grapple.target_id = 2;
    first.live.grapple.rest_length_mm = 5000;
    PlayerState second = agentAt(2, 6000.0, 0.0, 0.0);
    second.live.grapple.target = GrappleTargetKind::k_agent;
    second.live.grapple.target_id = 1;
    second.live.grapple.rest_length_mm = 5000;
    world.agents = {first, second};

    applyGrappleTethers(&world, k_dt, std::span<StructurePrimitive const>{});

    ASSERT_EQ(world.agents.size(), 2u);
    Vec3<Length> const first_center = capsuleCenter(first);
    Vec3<Length> const second_center = capsuleCenter(second);
    EXPECT_NEAR(static_cast<double>(toMillimeters(world.agents[0].live.grapple.anchor.x)),
                second_center.x.numerical_value_in(mm), 1.0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(world.agents[1].live.grapple.anchor.x)),
                first_center.x.numerical_value_in(mm), 1.0);
    EXPECT_GT(world.agents[0].live.body.velocity.x, 0 * mm / s) << "pulled toward the other, +x";
    EXPECT_LT(world.agents[1].live.body.velocity.x, 0 * mm / s) << "pulled toward the other, -x";
}

// With one bend present, the pull is owner-centre to
// bends[0] (an immovable end), and the far end (a hooked agent, here) receives no impulse this
// tick while bent.
TEST(ApplyGrappleTethersTest, BentRopePullsTowardTheBendAndLeavesTheFarEndAgentUntouched) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0, suit::SuitType::k_light);
    PlayerState target = agentAt(2, 20000.0, 0.0, 0.0, suit::SuitType::k_light);
    owner.live.grapple.target = GrappleTargetKind::k_agent;
    owner.live.grapple.target_id = 2;
    owner.live.grapple.rest_length_mm =
        25000;  // long enough that this stays a pure-spring pull below
    owner.live.grapple.bend_count = 1;
    Vec3<Length> const owner_center = capsuleCenter(owner);
    double const owner_x_mm = owner_center.x.numerical_value_in(mm);
    double const owner_y_mm = owner_center.y.numerical_value_in(mm);
    double const owner_z_mm = owner_center.z.numerical_value_in(mm);
    // Off to the side (+y), NOT on the owner->target line (which runs along y=0) -- so "toward
    // bends[0]" and "toward the target" are two genuinely different, distinguishable directions.
    owner.live.grapple.bends[0] = pointAt(owner_x_mm, owner_y_mm + 5000.0, owner_z_mm);
    world.agents = {owner, target};

    // A box straddling the owner<->target line keeps updateGrappleBends' own unwrap check from
    // dropping the preset bend this tick (its unwrap sweep is the DIRECT far_end->owner_end line,
    // bypassing the bend, to decide whether it is still needed) -- while sitting well clear of the
    // bend->owner_end sub-segment the wrap step itself checks (x=owner_x_mm throughout).
    std::vector<StructurePrimitive> const solids = {
        boxAt(10000.0, 500.0, 1000.0, 1000.0, owner_z_mm)};

    applyGrappleTethers(&world, k_dt, solids);

    ASSERT_EQ(world.agents.size(), 2u);
    PlayerState const& owner_after = world.agents[0];
    PlayerState const& target_after = world.agents[1];
    EXPECT_GT(owner_after.live.body.velocity.y, 0 * mm / s)
        << "must be pulled toward the bend (+y), not the target (+x)";
    EXPECT_NEAR(owner_after.live.body.velocity.x.numerical_value_in(mm / s), 0.0, 1e-6);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, target_after.live.body.velocity.x);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, target_after.live.body.velocity.y);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, target_after.live.body.velocity.z);
}

// With an 8m rest and a 5m tail (the bend-to-far-end
// distance), the owner segment's own rest is 3m -- asserted via the slack/spring boundary (2.9m
// separation: no impulse; 3.5m: an impulse) rather than pinning the 3m figure as a raw number.
PlayerState restSplitOwner(double owner_distance_from_bend_mm) {
    // bend at (5000,0,Z); the k_world far end (grapple.anchor) at (0,0,Z) -- a 5m tail -- owner
    // further out along +x from the bend by `owner_distance_from_bend_mm`.
    PlayerState owner =
        agentAt(1, 5000.0 + owner_distance_from_bend_mm, 0.0, 0.0, suit::SuitType::k_light);
    double const z_mm = capsuleCenter(owner).z.numerical_value_in(mm);
    owner.live.grapple.target = GrappleTargetKind::k_world;
    owner.live.grapple.anchor = pointAt(0.0, 0.0, z_mm);
    owner.live.grapple.rest_length_mm = 8000;
    owner.live.grapple.bend_count = 1;
    owner.live.grapple.bends[0] = pointAt(5000.0, 0.0, z_mm);
    return owner;
}

// Blocks the direct far_end(anchor, x=0)->owner_end line so updateGrappleBends' own unwrap check
// keeps the preset bend; sits strictly between the anchor and the bend (x=[2000,3000]), clear of
// the bend->owner sub-segment (x >= 5000) the wrap step itself checks.
std::vector<StructurePrimitive> restSplitBlockingSolids(double z_mm) {
    return {boxAt(2500.0, 500.0, 1000.0, 1000.0, z_mm)};
}

TEST(ApplyGrappleTethersTest, RestSplitAtSlackSeparationYieldsNoImpulse) {
    WorldState world;
    PlayerState owner = restSplitOwner(2900.0);  // < the 3m split rest -- slack
    double const z_mm = capsuleCenter(owner).z.numerical_value_in(mm);
    world.agents = {owner};

    applyGrappleTethers(&world, k_dt, restSplitBlockingSolids(z_mm));

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, world.agents[0].live.body.velocity.x);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, world.agents[0].live.body.velocity.y);
    EXPECT_QUANTITY_EQ(0.0 * mm / s, world.agents[0].live.body.velocity.z);
}

TEST(ApplyGrappleTethersTest, RestSplitAtSpringSeparationYieldsAnImpulseTowardTheBend) {
    WorldState world;
    PlayerState owner = restSplitOwner(3500.0);  // > the 3m split rest -- spring engaged
    double const z_mm = capsuleCenter(owner).z.numerical_value_in(mm);
    world.agents = {owner};

    applyGrappleTethers(&world, k_dt, restSplitBlockingSolids(z_mm));

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_LT(world.agents[0].live.body.velocity.x, 0 * mm / s)
        << "must be pulled toward the bend (-x)";
}

// --- stepWorld smoke ---

TEST(StepWorldGrappleSmokeTest, ReleaseOnABoxAttachesAKWorldTargetAtRoughlyTwentyMeters) {
    GameMap const map = bigFlatMapWithBox(21000.0, 1000.0, 900.0);  // near face at 20 m
    PlayerState const agent = makeGrapplerAt(5, 0.0, 0.0, 0.0);

    WorldState world;
    world.agents = {agent};
    PlayerInputState held = aimAt(21000.0, 0.0, 900.0);
    held.intents.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held};
    for (std::int64_t t = 0; t < grappleSpinupTicks(); ++t) world = stepWorld(world, held_msg, map);
    ASSERT_EQ(world.agents.front().live.grapple.target, GrappleTargetKind::k_none)
        << "test setup: still held, must not have cast yet";

    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_msg;
    released_msg.agent_inputs = {released};
    world = stepWorld(world, released_msg, map);

    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& after = world.agents.front();
    EXPECT_EQ(after.live.grapple.target, GrappleTargetKind::k_world);
    EXPECT_NEAR(static_cast<double>(after.live.grapple.rest_length_mm), 20000.0, 500.0);
    EXPECT_EQ(after.live.grapple.remaining_ns, 0 * ns);
}

// A light suit given a tangential push around a k_world anchor stays inside the hard stop's
// radius (horizontal distance -- sidesteps gravity's vertical sag) and never reverses its sense of
// rotation around the anchor.
TEST(StepWorldGrappleSmokeTest,
     TangentialSpeedPastAWorldAnchorStaysWithinMaxLengthAndNeverReversesRotation) {
    GameMap const map = bigFlatMapWithBox(6000.0, 1000.0, 900.0);  // near face at 5 m
    PlayerState const agent = makeGrapplerAt(5, 0.0, 0.0, 0.0);
    WorldState world = worldAfterCastAttempt(map, agent, aimAt(6000.0, 0.0, 900.0));
    ASSERT_EQ(world.agents.front().live.grapple.target, GrappleTargetKind::k_world)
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
    ExactLength const original_z = hooked.live.body.position.z;
    hooked.live.body.position.z = 50'000 * mm;
    hooked.live.body.prev_position = hooked.live.body.position;
    hooked.live.grapple.anchor.z =
        hooked.live.grapple.anchor.z + (hooked.live.body.position.z - original_z);

    double const anchor_x = static_cast<double>(toMillimeters(hooked.live.grapple.anchor.x));
    double const anchor_y = static_cast<double>(toMillimeters(hooked.live.grapple.anchor.y));
    double const cord_x =
        static_cast<double>(toMillimeters(hooked.live.body.position.x)) - anchor_x;
    double const cord_y =
        static_cast<double>(toMillimeters(hooked.live.body.position.y)) - anchor_y;
    double const cord_len = std::sqrt(cord_x * cord_x + cord_y * cord_y);
    ASSERT_GT(cord_len, 1.0) << "test setup: the agent must not sit on top of the anchor";
    double const tangential_speed_mm_s = 40'000.0;
    hooked.live.body.velocity = Vec3<ExactSpeed>{
        static_cast<std::int64_t>(-cord_y / cord_len * tangential_speed_mm_s) * mm / s,
        static_cast<std::int64_t>(cord_x / cord_len * tangential_speed_mm_s) * mm / s, 0 * mm / s};
    world.agents = {hooked};
    // SessionRules::constraint defaults to CLAMPED (the 2D origin/+x slice, world_state.hpp's own
    // \detail): every tick would otherwise project position and horizontal velocity back onto
    // y = 0, killing this scenario's whole y-tangent push (the box, and so the anchor, sits at
    // y = 0 too, so the tangential direction here is almost entirely along y) and turning it into
    // a degenerate 2D drop under gravity instead of the free orbit "never reverses rotation" means
    // to exercise.
    world.rules.constraint = freeHeading();

    Length const rest = static_cast<double>(hooked.live.grapple.rest_length_mm) * mm;
    double const max_len_mm = grappleMaxLength(rest).numerical_value_in(mm);

    WorldInput const idle;  // no jets, no move keys
    double prev_cross = 0.0;
    bool have_prev = false;
    for (int t = 0; t < 200; ++t) {
        world = stepWorld(world, idle, map);
        ASSERT_EQ(world.agents.size(), 1u) << "tick " << t;
        PlayerState const& a = world.agents.front();
        double const dx = static_cast<double>(toMillimeters(a.live.body.position.x)) - anchor_x;
        double const dy = static_cast<double>(toMillimeters(a.live.body.position.y)) - anchor_y;
        EXPECT_LE(std::sqrt(dx * dx + dy * dy), max_len_mm + 200.0) << "tick " << t;

        double const vx = a.live.body.velocity.x.numerical_value_in(mm / s);
        double const vy = a.live.body.velocity.y.numerical_value_in(mm / s);
        double const cross = dx * vy - dy * vx;
        if (have_prev) EXPECT_GE(prev_cross * cross, 0.0) << "rotation flipped at tick " << t;
        prev_cross = cross;
        have_prev = true;
    }
}

TEST(StepWorldGrappleSmokeTest,
     LightHookingAHeavyPullsTheHeavyAndReversesTheLightsOutwardVelocity) {
    GameMap const map = bigFlatMap();
    PlayerState const light = makeGrapplerAt(1, 0.0, 0.0, 0.0, suit::SuitType::k_light);
    PlayerState const heavy = agentAt(2, 10'000.0, 0.0, 0.0, suit::SuitType::k_heavy);
    double const heavy_center_z_mm =
        suit::describe(suit::SuitType::k_heavy).height.numerical_value_in(mm) / 2.0;

    WorldState world;
    world.agents = {light, heavy};
    PlayerInputState held = aimAt(10'000.0, 0.0, heavy_center_z_mm);
    held.intents.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held, PlayerInputState{}};
    for (std::int64_t t = 0; t < grappleSpinupTicks(); ++t) world = stepWorld(world, held_msg, map);

    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_msg;
    released_msg.agent_inputs = {released, PlayerInputState{}};
    world = stepWorld(world, released_msg, map);

    ASSERT_EQ(world.agents.size(), 2u);
    ASSERT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_agent)
        << "test setup: the cast must have hooked the heavy agent";
    EXPECT_EQ(world.agents[0].live.grapple.target_id, heavy.spawn.agent_id);

    std::int64_t const heavy_x_before = toMillimeters(world.agents[1].live.body.position.x);
    world.agents[0].live.body.velocity = Vec3<ExactSpeed>{-20'000 * mm / s, 0 * mm / s, 0 * mm / s};

    WorldInput idle_two;
    idle_two.agent_inputs = {PlayerInputState{}, PlayerInputState{}};
    for (int t = 0; t < 100; ++t) world = stepWorld(world, idle_two, map);

    ASSERT_EQ(world.agents.size(), 2u);
    EXPECT_LT(toMillimeters(world.agents[1].live.body.position.x), heavy_x_before)
        << "the heavy must be pulled toward the light";
    EXPECT_GT(world.agents[0].live.body.velocity.x, 0 * mm / s)
        << "the light's outward velocity must have reversed toward the heavy";
}

TEST(StepWorldGrappleSmokeTest, MissIntoOpenAirLeavesTheTargetNoneAndHorizontalVelocityUntouched) {
    GameMap const map = bigFlatMap();
    WorldState world;
    PlayerState const agent = makeGrapplerAt(9, 0.0, 0.0, 0.0);
    world.agents = {agent};

    PlayerInputState held = aimAt(0.0, 0.0, 40'000.0);  // straight up: nothing in the way
    held.intents.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held};
    for (std::int64_t t = 0; t < grappleSpinupTicks(); ++t) world = stepWorld(world, held_msg, map);
    Vec3<ExactSpeed> const velocity_before_release = world.agents.front().live.body.velocity;

    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_msg;
    released_msg.agent_inputs = {released};
    world = stepWorld(world, released_msg, map);

    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& after = world.agents.front();
    EXPECT_EQ(after.live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(after.live.grapple.remaining_ns,
              weapon::describe(weapon::WeaponType::k_grapple).lifetime);
    EXPECT_QUANTITY_EQ(velocity_before_release.x, after.live.body.velocity.x);
    EXPECT_QUANTITY_EQ(velocity_before_release.y, after.live.body.velocity.y);
}

// Regression (scene tether_up): an agent tethered to a
// k_world anchor at its own height, 4 m away -- the cord's rest length equal to that cast
// distance, so at attach it sits exactly on the slack/spring boundary (tetherImpulse's own
// \detail: "Slack, L <= rest: zeros"). Holding jet straight up must make it rise -- the spring
// force is tiny near L == rest, so jet thrust dominates -- until the band's hard stop
// (grappleMaxLength(rest)) catches it; it must never freeze in place well short of that.
TEST(StepWorldGrappleSmokeTest, JetStraightUpTightensASlackCordInsteadOfFreezingAtTheGround) {
    GameMap const map = bigFlatMap();
    WorldState world;
    PlayerState agent = makeGrapplerAt(1, 0.0, 0.0, 0.0);
    agent.live.vitals.energy =
        1'000'000;  // isolate the tether's own behaviour from jet-fuel exhaustion
    double const capsule_center_z_mm =
        suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm) / 2.0;
    agent.live.grapple.target = GrappleTargetKind::k_world;
    agent.live.grapple.anchor =
        pointAt(4000.0, 0.0, capsule_center_z_mm);  // 4 m away, agent's height
    agent.live.grapple.rest_length_mm = 4000;       // exactly the cast distance
    world.agents = {agent};

    Length const rest = 4.0 * m;
    double const max_mm = grappleMaxLength(rest).numerical_value_in(mm);

    PlayerInputState jet;
    jet.controls.jet_held = true;
    jet.controls.thrust_z = 1;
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

        double const vx = a.live.body.velocity.x.numerical_value_in(mm / s);
        double const vy = a.live.body.velocity.y.numerical_value_in(mm / s);
        double const vz = a.live.body.velocity.z.numerical_value_in(mm / s);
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
