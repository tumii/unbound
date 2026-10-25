#include "src/unbound/physics/grapple_step.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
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

// physics/grapple_step.hpp's grappleMaxLength, the per-tick pass applyGrappleTethers, and the
// end-to-end stepWorld scenarios. Never pins the
// k_grapple_* tuning constants' own magnitudes -- every assertion below is a relation (direction,
// momentum conservation, monotonicity, a documented boundary) rather than a retunable number; where
// a constant is named symbolically (e.g.
// `extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->min_stretch`) it is because the
// property under test is the FORMULA that uses it, not the number itself.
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

// Steps `world` with `input` while the first agent's hook is still flying, at most the hook's
// flight time.
WorldState flyHook(WorldState world, WorldInput const& input, GameMap const& map) {
    std::int64_t const flight_ticks =
        toNanos(weapon::describe(weapon::WeaponType::k_grapple).lifetime) / k_physics_tick_ns + 2;
    for (std::int64_t t = 0;
         t < flight_ticks && world.agents.front().live.grapple.phase == GrapplePhase::k_flying;
         ++t) {
        world = stepWorld(world, input, map);
    }
    return world;
}

// Holds throw_held until the charge reaches the grapple's spin-up, then releases it -- the
// release tick is the cast tick (physics_world_test.cc's own StepWorldGrappleTest) -- and lets
// the hook fly until it holds or turns back.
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
    return flyHook(stepWorld(world, released_msg, map), released_msg, map);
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

// --- applyGrappleTethers ---

TEST(ApplyGrappleTethersTest, NoTetheredAgentLeavesTheWorldUnchanged) {
    WorldState world;
    PlayerState agent = agentAt(1, 1000.0, 2000.0, 0.0);
    agent.live.body.velocity = Vec3<ExactSpeed>{500 * mm / s, -300 * mm / s, 0 * mm / s};
    world.agents = {agent};
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    world.flags = {flag};

    WorldState const before = world;
    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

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
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_world;
    owner.live.grapple.attach_length_mm = 5000;                         // max = 6000mm
    Vec3Point<ExactLength> const anchor = pointAt(6000.0, 0.0, 900.0);  // at the stop, level
    owner.live.grapple.anchor = anchor;
    world.agents = {owner};

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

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
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_agent;
    owner.live.grapple.target_id = 2;
    owner.live.grapple.attach_length_mm = 5000;
    PlayerState target = agentAt(2, 6000.0, 0.0, 0.0, suit::SuitType::k_heavy);
    world.agents = {owner, target};

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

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
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_agent;
    owner.live.grapple.target_id = 99;  // no such agent
    owner.live.grapple.attach_length_mm = 5000;
    owner.live.grapple.anchor = pointAt(6000.0, 0.0, 0.0);
    world.agents = {owner};

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& after = world.agents[0];
    EXPECT_EQ(after.live.grapple.phase, GrapplePhase::k_idle);
    EXPECT_EQ(after.live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(after.live.grapple.target_id, 0u);
    EXPECT_EQ(after.live.grapple.attach_length_mm, 0);
    EXPECT_EQ(after.live.grapple.remaining_ns, 0 * ns);
}

TEST(ApplyGrappleTethersTest, HookedAgentSpawnHeldDetachesTheOwnerAndLeavesTheTargetUntouched) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_agent;
    owner.live.grapple.target_id = 2;
    owner.live.grapple.attach_length_mm = 5000;
    PlayerState target = agentAt(2, 6000.0, 0.0, 0.0);
    target.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    Vec3<ExactSpeed> const target_velocity_before = target.live.body.velocity;
    world.agents = {owner, target};

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

    ASSERT_EQ(world.agents.size(), 2u);
    EXPECT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(world.agents[0].live.grapple.target_id, 0u);
    EXPECT_EQ(world.agents[0].live.grapple.attach_length_mm, 0);
    EXPECT_QUANTITY_EQ(target_velocity_before.x, world.agents[1].live.body.velocity.x);
    EXPECT_QUANTITY_EQ(target_velocity_before.y, world.agents[1].live.body.velocity.y);
    EXPECT_QUANTITY_EQ(target_velocity_before.z, world.agents[1].live.body.velocity.z);
}

TEST(ApplyGrappleTethersTest, HookedAgentDeadDetachesTheOwnerAndLeavesTheTargetUntouched) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_agent;
    owner.live.grapple.target_id = 2;
    owner.live.grapple.attach_length_mm = 5000;
    PlayerState target = agentAt(2, 6000.0, 0.0, 0.0);
    target.live.vitals.armor = 0;
    Vec3<ExactSpeed> const target_velocity_before = target.live.body.velocity;
    world.agents = {owner, target};

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

    ASSERT_EQ(world.agents.size(), 2u);
    EXPECT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_QUANTITY_EQ(target_velocity_before.x, world.agents[1].live.body.velocity.x);
}

TEST(ApplyGrappleTethersTest,
     HookedFlagDroppedAndStretchedGoesFlyingAndTheAnchorTracksItsPoleMidpoint) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_flag;
    owner.live.grapple.target_id = 0;
    owner.live.grapple.attach_length_mm = 5000;
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(6000.0, 0.0, 0.0);  // pole base; midpoint z = 1500
    world.agents = {owner};
    world.flags = {flag};

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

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
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_flag;
    owner.live.grapple.target_id = 0;
    owner.live.grapple.attach_length_mm = 5000;
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(1000.0, 0.0, 0.0);  // well under the band's rest length
    world.agents = {owner};
    world.flags = {flag};

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

    ASSERT_EQ(world.flags.size(), 1u);
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
}

// A pull on a flag goes through its flag projectile.

WorldState stretchedFlagWorld(FlagPhase phase) {
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_flag;
    owner.live.grapple.target_id = 0;
    owner.live.grapple.attach_length_mm = 5000;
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

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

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

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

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

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

    ProjectileState const* round = flagRoundOf(world, 0);
    ASSERT_NE(round, nullptr);
    EXPECT_EQ(round->live.motion, ProjectileMotion::k_stuck) << "the pull does not un-land it";

    advanceFlags(&world, GameMap{}, 10'000'000 * ns, nullptr);
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped) << "advanceFlags plants it";
}

TEST(ApplyGrappleTethersTest, HookedFlagIndexOutOfRangeDetachesTheOwner) {
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_flag;
    owner.live.grapple.target_id = 5;  // no such flag
    owner.live.grapple.attach_length_mm = 5000;
    world.agents = {owner};

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(world.agents[0].live.grapple.target_id, 0u);
    EXPECT_EQ(world.agents[0].live.grapple.attach_length_mm, 0);
}

TEST(ApplyGrappleTethersTest, HookedFlagHomeOrCarriedDetachesTheOwner) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_carried}) {
        WorldState world;
        PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
        owner.live.grapple.phase = GrapplePhase::k_attached;
        owner.live.grapple.target = GrappleTargetKind::k_flag;
        owner.live.grapple.target_id = 0;
        owner.live.grapple.attach_length_mm = 5000;
        FlagState flag;
        flag.live.phase = phase;
        flag.live.position = pointAt(6000.0, 0.0, 0.0);
        world.agents = {owner};
        world.flags = {flag};

        applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

        EXPECT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_none)
            << "phase " << static_cast<int>(phase);
    }
}

TEST(ApplyGrappleTethersTest, TwoAgentsHookingEachOtherBothTrackTheOthersAnchorAndMoveTogether) {
    WorldState world;
    PlayerState first = agentAt(1, 0.0, 0.0, 0.0);
    first.live.grapple.phase = GrapplePhase::k_attached;
    first.live.grapple.target = GrappleTargetKind::k_agent;
    first.live.grapple.target_id = 2;
    first.live.grapple.attach_length_mm = 5000;
    PlayerState second = agentAt(2, 6000.0, 0.0, 0.0);
    second.live.grapple.phase = GrapplePhase::k_attached;
    second.live.grapple.target = GrappleTargetKind::k_agent;
    second.live.grapple.target_id = 1;
    second.live.grapple.attach_length_mm = 5000;
    world.agents = {first, second};

    applyGrappleTethers(&world, GameMap{}, std::span<StructurePrimitive const>{}, k_dt);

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

// --- stepWorld smoke ---

TEST(StepWorldGrappleSmokeTest, ReleaseOnABoxFliesThenAttachesAKWorldTargetAtRoughlyTwentyMeters) {
    GameMap const map = bigFlatMapWithBox(21000.0, 1000.0, 900.0);  // near face at 20 m
    PlayerState const agent = makeGrapplerAt(5, 0.0, 0.0, 0.0);

    WorldState world;
    world.agents = {agent};
    PlayerInputState held = aimAt(21000.0, 0.0, 900.0);
    held.intents.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held};
    for (std::int64_t t = 0; t < grappleSpinupTicks(); ++t) world = stepWorld(world, held_msg, map);
    ASSERT_EQ(world.agents.front().live.grapple.phase, GrapplePhase::k_idle)
        << "test setup: still held, must not have cast yet";

    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_msg;
    released_msg.agent_inputs = {released};
    world = stepWorld(world, released_msg, map);
    ASSERT_EQ(world.agents.front().live.grapple.phase, GrapplePhase::k_flying)
        << "the hook flies before it holds";
    world = flyHook(world, released_msg, map);

    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& after = world.agents.front();
    EXPECT_EQ(after.live.grapple.phase, GrapplePhase::k_attached);
    EXPECT_EQ(after.live.grapple.target, GrappleTargetKind::k_world);
    EXPECT_NEAR(static_cast<double>(after.live.grapple.attach_length_mm), 20000.0, 1000.0);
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
    // and so ropeImpulse's hard stop, a 3D radius -- exactly what it was pre-lift, instead of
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

    Length const attach = static_cast<double>(hooked.live.grapple.attach_length_mm) * mm;
    double const max_len_mm = grappleMaxLength(attach).numerical_value_in(mm);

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
    world = flyHook(stepWorld(world, released_msg, map), released_msg, map);

    ASSERT_EQ(world.agents.size(), 2u);
    ASSERT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_agent)
        << "test setup: the cast must have hooked the heavy agent";
    EXPECT_EQ(world.agents[0].live.grapple.target_id, heavy.spawn.agent_id);

    std::int64_t const heavy_x_before = toMillimeters(world.agents[1].live.body.position.x);
    world.agents[0].live.body.velocity = Vec3<ExactSpeed>{-40'000 * mm / s, 0 * mm / s, 0 * mm / s};

    WorldInput idle_two;
    idle_two.agent_inputs = {PlayerInputState{}, PlayerInputState{}};
    for (int t = 0; t < 100; ++t) world = stepWorld(world, idle_two, map);

    ASSERT_EQ(world.agents.size(), 2u);
    EXPECT_LT(toMillimeters(world.agents[1].live.body.position.x), heavy_x_before)
        << "the heavy must be pulled toward the light";
    EXPECT_GT(world.agents[0].live.body.velocity.x, 0 * mm / s)
        << "the light's outward velocity must have reversed toward the heavy";
}

TEST(StepWorldGrappleSmokeTest, ReleaseIntoOpenAirFliesWithoutTouchingHorizontalVelocity) {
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
    EXPECT_EQ(after.live.grapple.phase, GrapplePhase::k_flying);
    EXPECT_EQ(after.live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(after.live.grapple.remaining_ns,
              weapon::describe(weapon::WeaponType::k_grapple).lifetime);
    EXPECT_QUANTITY_EQ(velocity_before_release.x, after.live.body.velocity.x);
    EXPECT_QUANTITY_EQ(velocity_before_release.y, after.live.body.velocity.y);
}

}  // namespace unbound
