/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/grapple_step.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/grapple.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/agent_fixtures.hpp"
#include "src/unbound/testing/structure_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/rope.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rope.hpp"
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

namespace {

// The rest length where the percentage stretch equals the floor: min_stretch / stretch_ratio.
Length grappleCrossoverRest() {
    weapon::Grapple const* const g = extension<weapon::Grapple>(weapon::WeaponType::k_grapple);
    return Length{g->min_stretch / g->stretch_ratio};
}

}  // namespace

// Below the crossover the percentage is under the floor: max = rest + min_stretch.
TEST(GrappleMaxLengthTest, SmallRestUsesTheAbsoluteFloorNotThePercentage) {
    Length const min_stretch =
        extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->min_stretch;
    Length const rest = 0.5 * grappleCrossoverRest();
    EXPECT_QUANTITY_NEAR(rest + min_stretch, grappleMaxLength(rest), 1e-6 * m);
}

// Above the crossover the percentage is over the floor: max = rest * (1 + stretch_ratio).
TEST(GrappleMaxLengthTest, LargeRestUsesThePercentageNotTheFloor) {
    double const ratio = extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->stretch_ratio;
    Length const rest = 2.0 * grappleCrossoverRest();
    EXPECT_QUANTITY_NEAR(rest * (1.0 + ratio), grappleMaxLength(rest), 1e-6 * m);
}

// At the crossover both terms agree: max = rest + min_stretch = rest * (1 + stretch_ratio).
TEST(GrappleMaxLengthTest, TheCrossoverRestIsTheExactBoundaryWhereBothTermsAgree) {
    weapon::Grapple const* const g = extension<weapon::Grapple>(weapon::WeaponType::k_grapple);
    Length const rest = grappleCrossoverRest();
    Length const min_stretch = g->min_stretch;
    EXPECT_QUANTITY_NEAR(rest + min_stretch, grappleMaxLength(rest), 1e-6 * m);
    EXPECT_QUANTITY_NEAR(rest * (1.0 + g->stretch_ratio), grappleMaxLength(rest), 1e-6 * m);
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
    PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_world;
    owner.live.grapple.attach_length_mm = 5000;
    Vec3Point<ExactLength> const anchor = pointAt(6000.0, 0.0, 900.0);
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
    owner.live.grapple.target_id = 99;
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
    flag.live.position = pointAt(6000.0, 0.0, 0.0);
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
    flag.live.position = pointAt(1000.0, 0.0, 0.0);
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
    world.projectiles[0].live.motion = ProjectileMotion::k_stuck;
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
    owner.live.grapple.target_id = 5;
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
    GameMap const map = bigFlatMapWithBox(21000.0, 1000.0, 900.0);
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
    GameMap const map = bigFlatMapWithBox(6000.0, 1000.0, 900.0);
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

    WorldInput const idle;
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

    PlayerInputState held = aimAt(0.0, 0.0, 40'000.0);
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

namespace {

weapon::Grapple const& grappleRow() {
    return *extension<weapon::Grapple>(weapon::WeaponType::k_grapple);
}

// The closing speed the band adds per tick at (or beyond) the attach length.
Speed fullStep() { return grappleRow().full_stretch_accel * k_dt; }

RopeEnd freeEnd(KilogramF64 mass, Vec3<double> toward,
                Vec3<Speed> velocity = Vec3<Speed>{0.0 * mm / s, 0.0 * mm / s, 0.0 * mm / s}) {
    return RopeEnd{.velocity = velocity, .mass = mass, .toward = toward};
}

RopeEnd immovableEnd(Vec3<double> toward) {
    return RopeEnd{.velocity = Vec3<Speed>{0.0 * mm / s, 0.0 * mm / s, 0.0 * mm / s},
                   .mass = std::nullopt,
                   .toward = toward};
}

KilogramF64 suitMass(suit::SuitType suit) { return suit::describe(suit).mass; }

Speed const k_speed_eps = 1e-6 * mm / s;
Speed const k_zero_speed = 0.0 * mm / s;

Vec3<Length> mmVec(double x, double y, double z) { return Vec3<Length>{x * mm, y * mm, z * mm}; }

Vec3<double> mmDoubles(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

StructurePrimitive boxAt(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive b;
    b.kind = StructureKind::k_box;
    b.center_x_mm = cx;
    b.center_y_mm = cy;
    b.center_z_mm = cz;
    b.half_x_mm = hx;
    b.half_y_mm = hy;
    b.half_z_mm = hz;
    return b;
}

// A thin wall standing on the floor across x = cx, from far below y = 0 up to y = 500 mm, 2 m
// tall: a rope from the origin side to beyond it near y = 500 bends over its +y vertical edge.
StructurePrimitive thinWallAt(double cx) {
    return boxAt(cx, -2000.0, 1000.0, 10.0, 2500.0, 1000.0);
}

StructurePrimitive poleAt(double cx, double cy, double half_height, double radius) {
    StructurePrimitive p;
    p.kind = StructureKind::k_frustum;
    p.center_x_mm = cx;
    p.center_y_mm = cy;
    p.center_z_mm = half_height;
    p.half_z_mm = half_height;
    p.radius_mm = radius;
    p.top_radius_mm = radius;
    return p;
}

// A closed pipe ring about a horizontal axis along y through (cx, 0, cz).
StructurePrimitive ringAt(double cx, double cz) {
    StructurePrimitive r;
    r.kind = StructureKind::k_arc;
    r.center_x_mm = cx;
    r.center_z_mm = cz;
    r.radius_mm = 1000.0;
    r.thickness_mm = 300.0;
    r.sweep_rad = 2.0 * std::numbers::pi;
    r.length_mm = 4000.0;
    r.arc_concave = true;
    return r;
}

// A closed pipe ring revolved a half turn about the vertical axis through (cx, cy): its
// cross-section at revolution angle pi/2 is centred on (cx, cy + 3000, cz).
StructurePrimitive bendAt(double cx, double cy, double cz) {
    StructurePrimitive b = ringAt(cx, cz);
    b.kind = StructureKind::k_bend;
    b.center_y_mm = cy;
    b.length_mm = 0.0;
    b.bend_radius_mm = 3000.0;
    b.bend_rad = std::numbers::pi;
    return b;
}

// A cylinder of `radius` spanning z = [bottom, top].
StructurePrimitive floatingPoleAt(double cx, double cy, double bottom, double top, double radius) {
    StructurePrimitive p = poleAt(cx, cy, (top - bottom) / 2.0, radius);
    p.center_z_mm = (top + bottom) / 2.0;
    return p;
}

// A rope whose far end is immovable and on no map structure (k_world with an out-of-range id).
AgentGrapple fixedRope() {
    AgentGrapple g;
    g.phase = GrapplePhase::k_attached;
    g.target = GrappleTargetKind::k_world;
    g.target_id = 999;
    return g;
}

AgentGrapple flyingRope() {
    AgentGrapple g;
    g.phase = GrapplePhase::k_flying;
    return g;
}

GameMap flatMapWith(std::vector<StructurePrimitive> structures) {
    GameMap map = bigFlatMap();
    map.structures = std::move(structures);
    return map;
}

RopeUpdate update(AgentGrapple* g, Vec3<Length> const& owner, Vec3<Length> const& far,
                  GameMap const& map) {
    return updateRopePivots(g, owner, far, map, map.structures);
}

// A 40 m square floor at z = 0 with a 3 m ridge along the grid column at x = 4 m.
GameMap ridgeMap() {
    constexpr std::uint32_t k_n = 41;
    GameMap map;
    map.width_m = 40.0;
    map.depth_m = 40.0;
    map.cell_size_m = 1.0;
    MapLayer layer;
    layer.grid_width = k_n;
    layer.grid_height = k_n;
    layer.heights_m.assign(static_cast<std::size_t>(k_n) * k_n, 0.0f);
    layer.normals_xyz_m.assign(static_cast<std::size_t>(k_n) * k_n * 3, 0.0f);
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            std::size_t const i = static_cast<std::size_t>(iy) * k_n + ix;
            if (ix == 24) layer.heights_m[i] = 3.0f;
            layer.normals_xyz_m[i * 3 + 2] = 1.0f;
        }
    }
    map.layers.push_back(layer);
    buildRegionIndex(&map);
    return map;
}

WorldState flyingHookWorld(Vec3Point<ExactLength> const& hook, Vec3<ExactSpeed> const& velocity) {
    WorldState world;
    PlayerState owner = makeGrapplerAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.phase = GrapplePhase::k_flying;
    owner.live.grapple.anchor = hook;
    owner.live.grapple.hook_velocity = velocity;
    owner.live.grapple.remaining_ns = weapon::describe(weapon::WeaponType::k_grapple).lifetime;
    world.agents = {owner};
    return world;
}

Vec3<ExactSpeed> mmPerS(std::int64_t x, std::int64_t y, std::int64_t z) {
    return {x * mm / s, y * mm / s, z * mm / s};
}

void expectRopeCleared(PlayerState const& p) {
    EXPECT_EQ(p.live.grapple.phase, GrapplePhase::k_idle);
    EXPECT_EQ(p.live.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(p.live.grapple.pivot_count, 0);
    EXPECT_EQ(p.live.grapple.attach_length_mm, 0);
    EXPECT_GE(p.live.arm.cooldown_remaining,
              weapon::describe(weapon::WeaponType::k_grapple).cooldown);
    EXPECT_EQ(p.live.arm.charge_ns, 0 * ns);
}

}  // namespace

// --- ropeImpulse ---

TEST(RopeImpulseTest, ImmovableAnchorGivesEverySuitTheFullStretchAccelerationAtTheAttachLength) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        RopeImpulse const imp =
            ropeImpulse(freeEnd(suitMass(suit), {1.0, 0.0, 0.0}), immovableEnd({-1.0, 0.0, 0.0}),
                        10'000.0 * mm, 10'000.0 * mm, k_dt);
        EXPECT_QUANTITY_NEAR(fullStep(), imp.delta_owner.x, k_speed_eps);
        EXPECT_QUANTITY_NEAR(k_zero_speed, imp.delta_owner.y, k_speed_eps);
        EXPECT_QUANTITY_NEAR(k_zero_speed, imp.delta_owner.z, k_speed_eps);
        EXPECT_QUANTITY_NEAR(k_zero_speed, imp.delta_far.x, k_speed_eps);
    }
}

TEST(RopeImpulseTest, NoPullAtOrBelowTheRestLength) {
    Length const attach = 10'000.0 * mm;
    Length const rest = attach * grappleRow().rest_ratio;
    for (Length const length : std::array<Length, 3>{rest, rest * 0.5, 0.0 * mm}) {
        RopeImpulse const imp =
            ropeImpulse(freeEnd(suitMass(suit::SuitType::k_light), {1.0, 0.0, 0.0}),
                        immovableEnd({-1.0, 0.0, 0.0}), length, attach, k_dt);
        EXPECT_QUANTITY_NEAR(k_zero_speed, imp.delta_owner.x, k_speed_eps);
    }
}

TEST(RopeImpulseTest, PullGrowsLinearlyBetweenRestAndAttachLength) {
    Length const attach = 10'000.0 * mm;
    Length const rest = attach * grappleRow().rest_ratio;
    for (double const f : {0.25, 0.5, 0.75}) {
        RopeImpulse const imp =
            ropeImpulse(freeEnd(suitMass(suit::SuitType::k_light), {1.0, 0.0, 0.0}),
                        immovableEnd({-1.0, 0.0, 0.0}), rest + (attach - rest) * f, attach, k_dt);
        EXPECT_QUANTITY_NEAR(fullStep() * f, imp.delta_owner.x, k_speed_eps) << "f = " << f;
    }
}

TEST(RopeImpulseTest, TwoFreeEndsCloseAtTheFullStepSharedByInverseMass) {
    KilogramF64 const m_o = suitMass(suit::SuitType::k_light);
    KilogramF64 const m_f = suitMass(suit::SuitType::k_heavy);
    RopeImpulse const imp =
        ropeImpulse(freeEnd(m_o, {1.0, 0.0, 0.0}), freeEnd(m_f, {-1.0, 0.0, 0.0}), 10'000.0 * mm,
                    10'000.0 * mm, k_dt);
    EXPECT_QUANTITY_NEAR(fullStep(), imp.delta_owner.x - imp.delta_far.x, k_speed_eps);
    EXPECT_NEAR((imp.delta_owner.x / -imp.delta_far.x).numerical_value_in(mp_units::one),
                (m_f / m_o).numerical_value_in(mp_units::one), 1e-9);
}

TEST(RopeImpulseTest, WithoutPivotsMomentumIsConservedIncludingTheHardStop) {
    KilogramF64 const m_o = suitMass(suit::SuitType::k_light);
    KilogramF64 const m_f = suitMass(suit::SuitType::k_heavy);
    Length const attach = 5000.0 * mm;
    for (Length const length :
         std::array<Length, 2>{attach, grappleMaxLength(attach) + 100.0 * mm}) {
        RopeImpulse const imp =
            ropeImpulse(freeEnd(m_o, {1.0, 0.0, 0.0},
                                Vec3<Speed>{-2000.0 * mm / s, 300.0 * mm / s, 0.0 * mm / s}),
                        freeEnd(m_f, {-1.0, 0.0, 0.0},
                                Vec3<Speed>{1500.0 * mm / s, 0.0 * mm / s, 0.0 * mm / s}),
                        length, attach, k_dt);
        auto const p = m_o * imp.delta_owner.x + m_f * imp.delta_far.x;
        EXPECT_QUANTITY_NEAR(m_o * k_zero_speed, p, m_o * k_speed_eps);
    }
}

TEST(RopeImpulseTest, HardStopRemovesTheSeparatingSpeedAndLeavesTheTangentialAlone) {
    Length const attach = 5000.0 * mm;
    Vec3<Speed> const v{-3000.0 * mm / s, 700.0 * mm / s, 200.0 * mm / s};
    RopeImpulse const imp = ropeImpulse(
        freeEnd(suitMass(suit::SuitType::k_light), {1.0, 0.0, 0.0}, v),
        immovableEnd({-1.0, 0.0, 0.0}), grappleMaxLength(attach) + 100.0 * mm, attach, k_dt);
    EXPECT_GT(v.x + imp.delta_owner.x, k_zero_speed) << "past the stop it must close, not separate";
    EXPECT_QUANTITY_EQ(k_zero_speed, imp.delta_owner.y);
    EXPECT_QUANTITY_EQ(k_zero_speed, imp.delta_owner.z);
}

TEST(RopeImpulseTest, ApproachingPairPastTheStopGetsOnlyTheSpring) {
    Length const attach = 5000.0 * mm;
    RopeImpulse const imp = ropeImpulse(
        freeEnd(suitMass(suit::SuitType::k_light), {1.0, 0.0, 0.0},
                Vec3<Speed>{20'000.0 * mm / s, 0.0 * mm / s, 0.0 * mm / s}),
        immovableEnd({-1.0, 0.0, 0.0}), grappleMaxLength(attach) + 10.0 * mm, attach, k_dt);
    EXPECT_QUANTITY_NEAR(fullStep(), imp.delta_owner.x, k_speed_eps);
}

TEST(RopeImpulseTest, BiasPullsInPastTheStopWithZeroVelocity) {
    Length const attach = 5000.0 * mm;
    RopeImpulse const imp = ropeImpulse(freeEnd(suitMass(suit::SuitType::k_light), {1.0, 0.0, 0.0}),
                                        immovableEnd({-1.0, 0.0, 0.0}),
                                        grappleMaxLength(attach) + 100.0 * mm, attach, k_dt);
    EXPECT_GT(imp.delta_owner.x, fullStep());
}

TEST(RopeImpulseTest, BothEndsImmovableGiveZeros) {
    RopeImpulse const imp =
        ropeImpulse(immovableEnd({1.0, 0.0, 0.0}), immovableEnd({-1.0, 0.0, 0.0}), 20'000.0 * mm,
                    5000.0 * mm, k_dt);
    for (Speed const c : {imp.delta_owner.x, imp.delta_owner.y, imp.delta_owner.z, imp.delta_far.x,
                          imp.delta_far.y, imp.delta_far.z}) {
        EXPECT_QUANTITY_EQ(k_zero_speed, c);
    }
}

TEST(RopeImpulseTest, ThroughAPivotEachEndChangesOnlyAlongItsOwnToward) {
    Length const attach = 5000.0 * mm;
    RopeImpulse const imp =
        ropeImpulse(freeEnd(suitMass(suit::SuitType::k_light), {1.0, 0.0, 0.0},
                            Vec3<Speed>{-1000.0 * mm / s, 300.0 * mm / s, 0.0 * mm / s}),
                    freeEnd(suitMass(suit::SuitType::k_medium), {0.0, 1.0, 0.0},
                            Vec3<Speed>{200.0 * mm / s, -1000.0 * mm / s, 0.0 * mm / s}),
                    grappleMaxLength(attach) + 100.0 * mm, attach, k_dt);
    EXPECT_GT(imp.delta_owner.x, k_zero_speed);
    EXPECT_QUANTITY_EQ(k_zero_speed, imp.delta_owner.y);
    EXPECT_QUANTITY_EQ(k_zero_speed, imp.delta_owner.z);
    EXPECT_GT(imp.delta_far.y, k_zero_speed);
    EXPECT_QUANTITY_EQ(k_zero_speed, imp.delta_far.x);
    EXPECT_QUANTITY_EQ(k_zero_speed, imp.delta_far.z);
}

// --- updateRopePivots ---

TEST(UpdateRopePivotsTest, ClearLineIsIntactWithoutPivots) {
    GameMap const map = bigFlatMap();
    AgentGrapple g = fixedRope();
    EXPECT_EQ(update(&g, mmVec(0, 0, 1000), mmVec(8000, 0, 1000), map), RopeUpdate::k_intact);
    EXPECT_EQ(g.pivot_count, 0);
}

TEST(UpdateRopePivotsTest, AWallBetweenTheEndsWrapsOneHoldingEdgeThatPersists) {
    GameMap const map = flatMapWith({thinWallAt(3000.0)});
    AgentGrapple g = fixedRope();
    Vec3<Length> const owner = mmVec(0, 0, 1000);
    Vec3<Length> const far = mmVec(6000, 900, 1000);
    ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_edge);
    EXPECT_EQ(g.pivots[0].structure, 0);
    EXPECT_TRUE(g.pivots[0].winding == 1 || g.pivots[0].winding == -1);
    EXPECT_GT(g.pivots[0].wrapped_urad, 0);
    EXPECT_LT(g.pivots[0].wrapped_urad, static_cast<std::int32_t>(std::numbers::pi * 1e6));

    EXPECT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
    EXPECT_EQ(g.pivot_count, 1) << "an unchanged rope keeps its wrap";
}

TEST(UpdateRopePivotsTest, ASecondEdgeSnapsAndLeavesThePivotsAsTheyWere) {
    GameMap const map = flatMapWith({thinWallAt(3000.0), thinWallAt(1500.0)});
    AgentGrapple g = fixedRope();
    Vec3<Length> const owner = mmVec(0, 0, 1000);
    Vec3<Length> const far = mmVec(6000, 900, 1000);
    ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    AgentGrapple const before = g;

    EXPECT_EQ(update(&g, owner, far, map), RopeUpdate::k_snapped);
    EXPECT_EQ(g.pivot_count, before.pivot_count);
    EXPECT_EQ(g.pivots, before.pivots);
}

TEST(UpdateRopePivotsTest, OwnerCirclingAPoleWindsOneRoundPivotAboutTwoPiPerLap) {
    GameMap const map = flatMapWith({poleAt(0.0, 0.0, 3000.0, 300.0)});
    AgentGrapple g = fixedRope();
    Vec3<Length> const far = mmVec(0, 8000, 1500);
    double const orbit = 2500.0;
    int const ticks_per_lap = 360;
    int created_at = -1;
    std::int32_t wrapped_at_creation = 0;
    std::int32_t prev = 0;
    for (int t = 0; t <= 2 * ticks_per_lap + 100; ++t) {
        double const theta = 2.0 * std::numbers::pi * t / ticks_per_lap;
        Vec3<Length> const owner = mmVec(orbit * std::cos(theta), orbit * std::sin(theta), 1500.0);
        ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact) << "tick " << t;
        if (created_at < 0) {
            if (g.pivot_count == 0) continue;
            created_at = t;
            wrapped_at_creation = g.pivots[0].wrapped_urad;
        }
        ASSERT_EQ(g.pivot_count, 1) << "tick " << t;
        EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_round);
        EXPECT_GE(g.pivots[0].wrapped_urad, prev) << "tick " << t;
        prev = g.pivots[0].wrapped_urad;
        if (t == created_at + ticks_per_lap) {
            EXPECT_NEAR((g.pivots[0].wrapped_urad - wrapped_at_creation) * 1e-6,
                        2.0 * std::numbers::pi, 0.01);
        }
    }
    EXPECT_GE(created_at, 0) << "the rope never wrapped the pole";
    EXPECT_LT(created_at, ticks_per_lap);
}

TEST(UpdateRopePivotsTest, ASphereBetweenTheEndsWrapsARoundPivot) {
    StructurePrimitive ball;
    ball.kind = StructureKind::k_sphere;
    ball.center_x_mm = 5000.0;
    ball.center_z_mm = 2000.0;
    ball.radius_mm = 1000.0;
    GameMap const map = flatMapWith({ball});
    AgentGrapple g = fixedRope();
    ASSERT_EQ(update(&g, mmVec(0, 300, 2000), mmVec(10'000, 0, 2000), map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_round);
    EXPECT_EQ(g.pivots[0].structure, 0);
}

TEST(UpdateRopePivotsTest, APipeBetweenTheEndsTakesTheRopeRoundItsShell) {
    GameMap const map = flatMapWith({ringAt(5000.0, 3000.0)});
    AgentGrapple g = fixedRope();
    ASSERT_EQ(update(&g, mmVec(0, 0, 3000), mmVec(10'000, 0, 3000), map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    RopePivot const& pv = g.pivots[0];
    EXPECT_EQ(pv.kind, RopePivotKind::k_round);
    EXPECT_EQ(pv.structure, 0);
    EXPECT_EQ(pv.feature, 0);
    EXPECT_NE(pv.winding, 0);
    EXPECT_GT(pv.wrapped_urad, 0);
}

TEST(UpdateRopePivotsTest, APipeBendBetweenTheEndsBendsTheRopeAndHoldsIt) {
    GameMap const map = flatMapWith({bendAt(5000.0, -3000.0, 3000.0)});
    AgentGrapple g = fixedRope();
    for (int tick = 0; tick < 3; ++tick) {
        SCOPED_TRACE(tick);
        ASSERT_EQ(update(&g, mmVec(5000, -2500, 3000), mmVec(5000, 4000, 3000), map),
                  RopeUpdate::k_intact);
        ASSERT_GE(g.pivot_count, 1);
        EXPECT_EQ(g.pivots[0].structure, 0);
    }
}

TEST(UpdateRopePivotsTest, ARopeOverAFrustumsTopRimBendsAtAPoint) {
    GameMap const map = flatMapWith({floatingPoleAt(5000.0, 0.0, 4000.0, 6000.0, 300.0)});
    AgentGrapple g = fixedRope();
    ASSERT_EQ(update(&g, mmVec(0, 0, 5995), mmVec(10'000, 0, 5995), map), RopeUpdate::k_intact);
    ASSERT_GE(g.pivot_count, 1);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_point);
    EXPECT_EQ(g.pivots[0].structure, 0);
}

TEST(UpdateRopePivotsTest, ARopeUnderAFrustumsBottomRimBendsAtAPoint) {
    GameMap const map = flatMapWith({floatingPoleAt(5000.0, 0.0, 4000.0, 6000.0, 300.0)});
    AgentGrapple g = fixedRope();
    ASSERT_EQ(update(&g, mmVec(0, 0, 4005), mmVec(10'000, 0, 4005), map), RopeUpdate::k_intact);
    ASSERT_GE(g.pivot_count, 1);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_point);
    EXPECT_EQ(g.pivots[0].structure, 0);
}

TEST(UpdateRopePivotsTest, EachLapRoundAPoleWindsTwoPiTimesPoleAndRopeRadiusMoreRope) {
    double const pole_radius = 300.0;
    GameMap const map = flatMapWith({poleAt(0.0, 0.0, 3000.0, pole_radius)});
    AgentGrapple g = fixedRope();
    Vec3<Length> const far = mmVec(0, 8000, 1500);
    double const orbit = 2500.0;
    int const ticks_per_lap = 360;
    auto const owner_at = [&](int t) {
        double const theta = 2.0 * std::numbers::pi * t / ticks_per_lap;
        return mmVec(orbit * std::cos(theta), orbit * std::sin(theta), 1500.0);
    };
    auto const path_length = [&](int t) {
        return ropePath(g, mmDoubles(owner_at(t)), mmDoubles(far), map.structures).length_mm;
    };
    int t = 0;
    for (; g.pivot_count == 0 && t < ticks_per_lap; ++t) {
        ASSERT_EQ(update(&g, owner_at(t), far, map), RopeUpdate::k_intact) << "tick " << t;
    }
    ASSERT_EQ(g.pivot_count, 1) << "the rope never wrapped the pole";
    int const first = t - 1;
    double const length_at_first = path_length(first);
    for (; t <= first + ticks_per_lap; ++t) {
        ASSERT_EQ(update(&g, owner_at(t), far, map), RopeUpdate::k_intact) << "tick " << t;
    }
    double const rope_radius = grappleRow().rope_radius.numerical_value_in(mm);
    EXPECT_NEAR(path_length(first + ticks_per_lap) - length_at_first,
                2.0 * std::numbers::pi * (pole_radius + rope_radius), 10.0);
}

TEST(UpdateRopePivotsTest, AStraightenedRopeDropsItsPivot) {
    GameMap const map = flatMapWith({poleAt(0.0, 0.0, 3000.0, 300.0)});
    AgentGrapple g = fixedRope();
    g.pivot_count = 1;
    g.pivots[0] = RopePivot{.kind = RopePivotKind::k_round,
                            .structure = 0,
                            .feature = 0,
                            .winding = -1,
                            .wrapped_urad = 100'000,
                            .far_point = pointAt(-100, 310, 1500),
                            .owner_point = pointAt(100, 310, 1500)};
    // Both ends lie on y = 500, clear of the pole on the side the stored winding would wrap.
    EXPECT_EQ(update(&g, mmVec(3000, 500, 1500), mmVec(-3000, 500, 1500), map),
              RopeUpdate::k_intact);
    EXPECT_EQ(g.pivot_count, 0);
}

TEST(UpdateRopePivotsTest, ADeployableOnALegSnaps) {
    GameMap const map = bigFlatMap();
    // worldSolids order: the map's structures (none here), then the deployables' solids.
    std::vector<StructurePrimitive> const solids = {
        boxAt(4000.0, 0.0, 1000.0, 300.0, 300.0, 300.0)};
    AgentGrapple g = fixedRope();
    EXPECT_EQ(updateRopePivots(&g, mmVec(0, 0, 1000), mmVec(8000, 0, 1000), map, solids),
              RopeUpdate::k_snapped);
}

TEST(UpdateRopePivotsTest, AStoredStructureIndexOutOfRangeSnapsAndKeepsThePivots) {
    GameMap const map = bigFlatMap();
    AgentGrapple g = fixedRope();
    g.pivot_count = 1;
    g.pivots[0] = RopePivot{.kind = RopePivotKind::k_edge,
                            .structure = 7,
                            .feature = 0,
                            .winding = 1,
                            .wrapped_urad = 200'000,
                            .far_point = pointAt(4000, 0, 1000),
                            .owner_point = pointAt(4010, 0, 1000)};
    AgentGrapple const before = g;
    EXPECT_EQ(update(&g, mmVec(0, 0, 1000), mmVec(8000, 0, 1000), map), RopeUpdate::k_snapped);
    EXPECT_EQ(g.pivot_count, before.pivot_count);
    EXPECT_EQ(g.pivots, before.pivots);
}

TEST(UpdateRopePivotsTest, ATerrainRidgeBetweenTheEndsSnaps) {
    GameMap const map = ridgeMap();
    AgentGrapple g = fixedRope();
    EXPECT_EQ(update(&g, mmVec(0, 0, 1500), mmVec(8000, 0, 1500), map), RopeUpdate::k_snapped);
}

TEST(UpdateRopePivotsTest, TerrainWithinTheEndSkipOfAnEndDoesNotSnapButDeeperDoes) {
    GameMap const map = bigFlatMap();
    double const skip = grappleRow().end_skip.numerical_value_in(mm);
    double const owner_z = 900.0;
    double const run = 5000.0;
    // The far end sits `depth` below the floor; the rope's buried part is its share of the length.
    auto const buried = [&](double depth) {
        return std::hypot(run, owner_z + depth) * depth / (owner_z + depth);
    };
    double const shallow = 0.5 * skip * owner_z / (run - 0.5 * skip);
    double const deep = 4.0 * skip * owner_z / (run - 4.0 * skip);
    ASSERT_LT(buried(shallow), skip);
    ASSERT_GT(buried(deep), 2.0 * skip);

    AgentGrapple g = fixedRope();
    EXPECT_EQ(update(&g, mmVec(0, 0, owner_z), mmVec(run, 0, -shallow), map), RopeUpdate::k_intact);
    AgentGrapple h = fixedRope();
    EXPECT_EQ(update(&h, mmVec(0, 0, owner_z), mmVec(run, 0, -deep), map), RopeUpdate::k_snapped);
}

TEST(UpdateRopePivotsTest, AnAnchorOnABoxTopWithTheOwnerBelowTheFaceAppendsAnEdgeOfThatBox) {
    GameMap const map = flatMapWith({boxAt(5000.0, 0.0, 1000.0, 1000.0, 1000.0, 1000.0)});
    double const hook_r =
        weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
    AgentGrapple g = fixedRope();
    g.target_id = 0;
    ASSERT_EQ(update(&g, mmVec(0, 0, 1000), mmVec(5000, 0, 2000 + hook_r), map),
              RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_edge);
    EXPECT_EQ(g.pivots[0].structure, 0);
}

TEST(UpdateRopePivotsTest, AnAnchorOnACapsuleSideWithTheOwnerBehindTheFaceAppendsARoundPivot) {
    StructurePrimitive capsule;
    capsule.kind = StructureKind::k_capsule;
    capsule.center_x_mm = 5000.0;
    capsule.center_z_mm = 2000.0;
    capsule.radius_mm = 1000.0;
    capsule.half_z_mm = 1500.0;
    GameMap const map = flatMapWith({capsule});
    double const hook_r =
        weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
    AgentGrapple g = fixedRope();
    g.target_id = 0;
    // Anchor on the upright capsule's -x side at mid-height; the owner stands beyond its +x side,
    // so the owner leg (rule 3) skips the anchor's own capsule and only rule 5 can wrap it.
    ASSERT_EQ(update(&g, mmVec(7000, 3000, 2000), mmVec(4000 - hook_r, 0, 2000), map),
              RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_round);
    EXPECT_EQ(g.pivots[0].structure, 0);
    EXPECT_EQ(g.pivots[0].feature, 0);
}

TEST(UpdateRopePivotsTest, AnAnchorOnAPipeWithTheOwnerBeyondItLiesRoundItsShell) {
    GameMap const map = flatMapWith({ringAt(5000.0, 3000.0)});
    double const hook_r =
        weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
    AgentGrapple g = fixedRope();
    g.target_id = 0;
    // Anchor on top of the ring's outer shell, owner straight below it, under the ring.
    ASSERT_EQ(update(&g, mmVec(5000, 0, 500), mmVec(5000, 0, 4300 + hook_r), map),
              RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_round);
    EXPECT_EQ(g.pivots[0].structure, 0);
}

TEST(UpdateRopePivotsTest, AFlyingHookPassingAPoleAppendsAFarLegPivotAtTheBack) {
    GameMap const map = flatMapWith({thinWallAt(3000.0), poleAt(7000.0, 1000.0, 1500.0, 300.0)});
    AgentGrapple g = flyingRope();
    Vec3<Length> const owner = mmVec(0, 0, 1000);
    ASSERT_EQ(update(&g, owner, mmVec(5000, 750, 1000), map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    ASSERT_EQ(g.pivots[0].kind, RopePivotKind::k_edge);

    ASSERT_EQ(update(&g, owner, mmVec(9000, 1100, 1000), map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 2);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_edge);
    EXPECT_EQ(g.pivots[0].structure, 0);
    EXPECT_EQ(g.pivots[1].kind, RopePivotKind::k_round);
    EXPECT_EQ(g.pivots[1].structure, 1);
}

// --- grappleOwnerEnd ---

TEST(GrappleOwnerEndTest, UnderThePlaneASteepAimBehindTheViewDiffersFromTheUnclampedMuzzle) {
    PlayerState owner = makeGrapplerAt(1, 0.0, 0.0, 0.0);
    Vec3<double> const eye = mmDoubles(eyePoint(owner));
    owner.live.look.aim_target = pointAt(eye.x - 100.0, eye.y, eye.z + 3000.0);
    Slice const plane{};
    Vec3<double> const clamped = mmDoubles(grappleOwnerEnd(owner, plane));
    Vec3<double> const muzzle =
        mmDoubles(grappleMuzzlePoint(owner, weaponAimOf(owner, plane).frame));
    EXPECT_DOUBLE_EQ(clamped.x, muzzle.x);
    EXPECT_DOUBLE_EQ(clamped.y, muzzle.y);
    EXPECT_DOUBLE_EQ(clamped.z, muzzle.z);
    Vec3<double> const unclamped = mmDoubles(grappleOwnerEnd(owner, std::nullopt));
    EXPECT_GT(magnitude(clamped - unclamped), 10.0)
        << "the plane keeps the steep heading behind the view, the free heading turns to the view";
}

TEST(GrappleOwnerEndTest, ASteepAimAlongTheViewIsTheSameWithAndWithoutThePlane) {
    PlayerState owner = makeGrapplerAt(1, 0.0, 0.0, 0.0);
    Vec3<double> const eye = mmDoubles(eyePoint(owner));
    owner.live.look.aim_target = pointAt(eye.x + 100.0, eye.y, eye.z + 3000.0);
    Vec3<double> const clamped = mmDoubles(grappleOwnerEnd(owner, Slice{}));
    Vec3<double> const unclamped = mmDoubles(grappleOwnerEnd(owner, std::nullopt));
    EXPECT_NEAR(clamped.x, unclamped.x, 1e-6);
    EXPECT_NEAR(clamped.y, unclamped.y, 1e-6);
    EXPECT_NEAR(clamped.z, unclamped.z, 1e-6);
}

// --- advanceGrappleHook ---

TEST(AdvanceGrappleHookTest, OpenAirKeepsFlyingAndAdvancesTheHook) {
    GameMap const map = bigFlatMap();
    WorldState world = flyingHookWorld(pointAt(3000, 0, 5000), mmPerS(20'000, 0, 0));
    EXPECT_EQ(advanceGrappleHook(&world, 0, map, map.structures), GrappleFlightOutcome::k_flying);
    EXPECT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_flying);
    EXPECT_GT(toMillimeters(world.agents[0].live.grapple.anchor.x), 3000);
}

TEST(AdvanceGrappleHookTest, HittingABoxAttachesWithTheRopePathLengthAsAttachLength) {
    GameMap const map = bigFlatMapWithBox(6000.0, 500.0, 1000.0);
    WorldState world = flyingHookWorld(pointAt(5000, 0, 1000), mmPerS(100'000, 0, 0));
    ASSERT_EQ(advanceGrappleHook(&world, 0, map, map.structures), GrappleFlightOutcome::k_attached);
    PlayerState const& p = world.agents[0];
    EXPECT_EQ(p.live.grapple.phase, GrapplePhase::k_attached);
    EXPECT_EQ(p.live.grapple.target, GrappleTargetKind::k_world);
    EXPECT_EQ(p.live.grapple.target_id, 0u);
    EXPECT_QUANTITY_EQ(0 * mm / s, p.live.grapple.hook_velocity.x);
    EXPECT_EQ(p.live.grapple.remaining_ns, 0 * ns);
    Vec3<double> const anchor{static_cast<double>(toMillimeters(p.live.grapple.anchor.x)),
                              static_cast<double>(toMillimeters(p.live.grapple.anchor.y)),
                              static_cast<double>(toMillimeters(p.live.grapple.anchor.z))};
    RopePath const path =
        ropePath(p.live.grapple, mmDoubles(capsuleCenter(p)), anchor, map.structures);
    RopePath const muzzle_path =
        ropePath(p.live.grapple, mmDoubles(grappleMuzzlePoint(p, weaponAimOf(p).frame)), anchor,
                 map.structures);
    ASSERT_NE(std::llround(path.length_mm), std::llround(muzzle_path.length_mm));
    EXPECT_EQ(p.live.grapple.attach_length_mm, std::llround(path.length_mm));
}

TEST(AdvanceGrappleHookTest, HittingTheGroundRetracts) {
    GameMap const map = bigFlatMap();
    WorldState world = flyingHookWorld(pointAt(3000, 0, 300), mmPerS(0, 0, -100'000));
    EXPECT_EQ(advanceGrappleHook(&world, 0, map, map.structures),
              GrappleFlightOutcome::k_retracting);
    EXPECT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_retracting);
    EXPECT_EQ(world.agents[0].live.grapple.remaining_ns, grappleRow().retract);
    EXPECT_EQ(world.agents[0].live.grapple.pivot_count, 0);
}

TEST(AdvanceGrappleHookTest, ARopeLongerThanTheRangeRetracts) {
    GameMap const map = bigFlatMap();
    double const range = grappleRow().range.numerical_value_in(mm);
    double const centre_z = capsuleCenter(makeGrapplerAt(1, 0, 0, 0)).z.numerical_value_in(mm);
    WorldState world = flyingHookWorld(pointAt(range - 200.0, 0, centre_z), mmPerS(100'000, 0, 0));
    EXPECT_EQ(advanceGrappleHook(&world, 0, map, map.structures),
              GrappleFlightOutcome::k_retracting);
    EXPECT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_retracting);
    EXPECT_EQ(world.agents[0].live.grapple.remaining_ns, grappleRow().retract);
}

TEST(AdvanceGrappleHookTest, AnExpiredFlightRetractsKeepingTheAnchorAndWritesOnlyTheOwnersHook) {
    GameMap const map = bigFlatMap();
    WorldState world = flyingHookWorld(pointAt(3000, 0, 5000), mmPerS(20'000, 0, 0));
    world.agents[0].live.grapple.remaining_ns = 0 * ns;
    world.agents[0].live.body.velocity = mmPerS(1234, -567, 89);
    world.agents.push_back(agentAt(2, 1000.0, 1000.0, 0.0));
    world.agents[1].live.body.velocity = mmPerS(10, 20, 30);
    WorldState const before = world;

    EXPECT_EQ(advanceGrappleHook(&world, 0, map, map.structures),
              GrappleFlightOutcome::k_retracting);
    PlayerState const& p = world.agents[0];
    EXPECT_EQ(p.live.grapple.phase, GrapplePhase::k_retracting);
    EXPECT_EQ(p.live.grapple.remaining_ns, grappleRow().retract);
    EXPECT_QUANTITY_EQ(0 * mm / s, p.live.grapple.hook_velocity.x);
    EXPECT_QUANTITY_EQ(before.agents[0].live.grapple.anchor.x, p.live.grapple.anchor.x);
    EXPECT_QUANTITY_EQ(before.agents[0].live.grapple.anchor.z, p.live.grapple.anchor.z);
    EXPECT_QUANTITY_EQ(before.agents[0].live.body.velocity.x, p.live.body.velocity.x);
    EXPECT_QUANTITY_EQ(before.agents[0].live.body.position.x, p.live.body.position.x);
    EXPECT_QUANTITY_EQ(before.agents[1].live.body.velocity.z, world.agents[1].live.body.velocity.z);
    EXPECT_EQ(world.agents[1].live.grapple.phase, GrapplePhase::k_idle);
}

TEST(AdvanceGrappleHookTest, ASnappedRopeInFlightClearsWithTheArmFloor) {
    GameMap const map = bigFlatMap();
    WorldState world = flyingHookWorld(pointAt(3000, 0, 5000), mmPerS(20'000, 0, 0));
    PlayerState& owner = world.agents[0];
    owner.live.arm.cooldown_remaining = 0 * ns;
    auto const items_before = owner.live.arm.items_ready;
    owner.live.grapple.pivot_count = 1;
    owner.live.grapple.pivots[0].structure = 7;
    owner.live.grapple.pivots[0].kind = RopePivotKind::k_edge;
    owner.live.grapple.pivots[0].winding = 1;
    owner.live.grapple.pivots[0].wrapped_urad = 100'000;

    EXPECT_EQ(advanceGrappleHook(&world, 0, map, map.structures), GrappleFlightOutcome::k_cleared);
    expectRopeCleared(world.agents[0]);
    EXPECT_EQ(world.agents[0].live.arm.items_ready, items_before);
}

// --- cutRopesByDamage ---

namespace {

struct CutScene {
    WorldState world;
    double centre_z_mm = 0.0;
};

// An owner at the origin with a straight rope, level along +x from its launcher muzzle (the rope's
// owner end) to an anchor 8 m along +x; `centre_z_mm` is the rope's height.
CutScene cutScene(GrapplePhase phase = GrapplePhase::k_attached) {
    CutScene scene;
    PlayerState owner = makeGrapplerAt(1, 0.0, 0.0, 0.0);
    Vec3<Length> const rope_end = grappleMuzzlePoint(owner, weaponAimOf(owner).frame);
    scene.centre_z_mm = rope_end.z.numerical_value_in(mm);
    owner.live.grapple.phase = phase;
    owner.live.grapple.target =
        phase == GrapplePhase::k_attached ? GrappleTargetKind::k_world : GrappleTargetKind::k_none;
    owner.live.grapple.target_id = 999;
    owner.live.grapple.attach_length_mm = 8000;
    owner.live.grapple.anchor =
        pointAt(8000.0, rope_end.y.numerical_value_in(mm), scene.centre_z_mm);
    owner.live.arm.cooldown_remaining = 0 * ns;
    scene.world.agents = {owner, agentAt(2, -5000.0, 0.0, 0.0)};
    scene.world.tick = tickFromNanos(5'000'000'000);
    return scene;
}

// A round of `weapon` fired by `owner` that moved this tick across y from -500 to +500 mm at
// x = 4 m and height `z_mm`.
ProjectileState roundAcross(weapon::WeaponType weapon, std::uint64_t owner, double z_mm) {
    ProjectileState p;
    p.spawn.weapon = weapon;
    p.spawn.owner = owner;
    p.live.prev_position = pointAt(4000.0, -500.0, z_mm);
    p.live.position = pointAt(4000.0, 500.0, z_mm);
    return p;
}

double bodyRadiusMm(weapon::WeaponType weapon) {
    return weapon::describe(weapon::projectile(weapon)).radius.numerical_value_in(mm);
}

}  // namespace

TEST(CutRopesByDamageTest, ADiscCrossingTheRopeCutsItWithTheArmFloor) {
    CutScene scene = cutScene();
    ASSERT_EQ(weapon::payload(weapon::WeaponType::k_disc_launcher_m),
              weapon::PayloadType::k_explosive);
    scene.world.projectiles = {
        roundAcross(weapon::WeaponType::k_disc_launcher_m, 2, scene.centre_z_mm)};
    cutRopesByDamage(&scene.world, bigFlatMap());
    expectRopeCleared(scene.world.agents[0]);
}

TEST(CutRopesByDamageTest, TheOwnersOwnRoundCutsIt) {
    CutScene scene = cutScene();
    scene.world.projectiles = {
        roundAcross(weapon::WeaponType::k_disc_launcher_m, 1, scene.centre_z_mm)};
    cutRopesByDamage(&scene.world, bigFlatMap());
    EXPECT_EQ(scene.world.agents[0].live.grapple.phase, GrapplePhase::k_idle);
}

TEST(CutRopesByDamageTest, ARoundJustOutsideBodyPlusRopeRadiusDoesNotCut) {
    weapon::WeaponType const w = weapon::WeaponType::k_disc_launcher_m;
    double const clearance = bodyRadiusMm(w) + grappleRow().rope_radius.numerical_value_in(mm);

    CutScene outside = cutScene();
    outside.world.projectiles = {roundAcross(w, 2, outside.centre_z_mm + clearance + 5.0)};
    cutRopesByDamage(&outside.world, bigFlatMap());
    EXPECT_EQ(outside.world.agents[0].live.grapple.phase, GrapplePhase::k_attached);

    CutScene inside = cutScene();
    inside.world.projectiles = {roundAcross(w, 2, inside.centre_z_mm + clearance - 5.0)};
    cutRopesByDamage(&inside.world, bigFlatMap());
    EXPECT_EQ(inside.world.agents[0].live.grapple.phase, GrapplePhase::k_idle);
}

TEST(CutRopesByDamageTest, AnExplosiveBlastCutsWithinItsRadiusOnly) {
    Explosion blast;
    blast.source_weapon = weapon::WeaponType::k_disc_launcher_m;
    double const radius = explosionRadius(blast).numerical_value_in(mm);

    CutScene near = cutScene();
    blast.spawn_timestamp = near.world.tick;
    blast.position = pointAt(4000.0, 0.0, near.centre_z_mm + 0.5 * radius);
    near.world.explosions = {blast};
    cutRopesByDamage(&near.world, bigFlatMap());
    EXPECT_EQ(near.world.agents[0].live.grapple.phase, GrapplePhase::k_idle);

    CutScene far = cutScene();
    blast.position = pointAt(4000.0, 0.0, far.centre_z_mm + radius + 100.0);
    far.world.explosions = {blast};
    cutRopesByDamage(&far.world, bigFlatMap());
    EXPECT_EQ(far.world.agents[0].live.grapple.phase, GrapplePhase::k_attached);
}

namespace {

// A blast of `w` this tick straight above the rope's middle, `up_share` of its radius up.
Explosion blastAboveTheRope(CutScene const& scene, weapon::WeaponType w, double up_share) {
    Explosion blast;
    blast.source_weapon = w;
    blast.spawn_timestamp = scene.world.tick;
    double const radius = explosionRadius(blast).numerical_value_in(mm);
    blast.position = pointAt(4000.0, 0.0, scene.centre_z_mm + up_share * radius);
    return blast;
}

}  // namespace

TEST(CutRopesByDamageTest, AnOpenBlastWithinTheRadiusOfALegCuts) {
    CutScene scene = cutScene();
    scene.world.explosions = {blastAboveTheRope(scene, weapon::WeaponType::k_disc_launcher_m, 0.5)};
    cutRopesByDamage(&scene.world, bigFlatMap());
    expectRopeCleared(scene.world.agents[0]);
}

TEST(CutRopesByDamageTest, ASlabBetweenTheBlastAndTheLegsNearestPointKeepsTheRope) {
    CutScene scene = cutScene();
    Explosion const blast = blastAboveTheRope(scene, weapon::WeaponType::k_disc_launcher_m, 0.5);
    double const radius = explosionRadius(blast).numerical_value_in(mm);
    scene.world.explosions = {blast};
    GameMap map = bigFlatMap();
    // A horizontal slab between the centre and the rope point straight below it; the rope
    // passes beneath without touching it.
    map.structures.push_back(
        boxAt(4000.0, 0.0, scene.centre_z_mm + 0.25 * radius, 300.0, 300.0, 50.0));
    cutRopesByDamage(&scene.world, map);
    EXPECT_EQ(scene.world.agents[0].live.grapple.phase, GrapplePhase::k_attached);
}

TEST(CutRopesByDamageTest, ABlastFartherThanItsRadiusFromEveryLegKeepsTheRope) {
    CutScene scene = cutScene();
    Explosion blast = blastAboveTheRope(scene, weapon::WeaponType::k_disc_launcher_m, 0.0);
    double const radius = explosionRadius(blast).numerical_value_in(mm);
    blast.position = pointAt(4000.0, 0.0, scene.centre_z_mm + radius + 100.0);
    scene.world.explosions = {blast};
    cutRopesByDamage(&scene.world, bigFlatMap());
    EXPECT_EQ(scene.world.agents[0].live.grapple.phase, GrapplePhase::k_attached);
}

TEST(CutRopesByDamageTest, AnOpenRubberBlastOnTheRopeKeepsIt) {
    ASSERT_EQ(weapon::payload(weapon::WeaponType::k_grenade_impact_rubber),
              weapon::PayloadType::k_rubber);
    CutScene scene = cutScene();
    scene.world.explosions = {
        blastAboveTheRope(scene, weapon::WeaponType::k_grenade_impact_rubber, 0.0)};
    cutRopesByDamage(&scene.world, bigFlatMap());
    EXPECT_EQ(scene.world.agents[0].live.grapple.phase, GrapplePhase::k_attached);
}

TEST(CutRopesByDamageTest, RubberAndShockwaveNeverCut) {
    ASSERT_EQ(weapon::payload(weapon::WeaponType::k_grenade_impact_rubber),
              weapon::PayloadType::k_rubber);
    ASSERT_EQ(weapon::payload(weapon::WeaponType::k_boom_blaster),
              weapon::PayloadType::k_shockwave);
    CutScene scene = cutScene();
    scene.world.projectiles = {
        roundAcross(weapon::WeaponType::k_grenade_impact_rubber, 2, scene.centre_z_mm),
        roundAcross(weapon::WeaponType::k_boom_blaster, 2, scene.centre_z_mm)};
    Explosion rubber_blast;
    rubber_blast.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    rubber_blast.spawn_timestamp = scene.world.tick;
    rubber_blast.position = pointAt(4000.0, 0.0, scene.centre_z_mm);
    scene.world.explosions = {rubber_blast};
    cutRopesByDamage(&scene.world, bigFlatMap());
    EXPECT_EQ(scene.world.agents[0].live.grapple.phase, GrapplePhase::k_attached);
}

TEST(CutRopesByDamageTest, ARoundThroughTheLauncherMuzzleCutsTheRopeAtItsOwnerEnd) {
    CutScene scene = cutScene();
    PlayerState const& owner = scene.world.agents[0];
    Vec3<double> const muzzle = mmDoubles(grappleMuzzlePoint(owner, weaponAimOf(owner).frame));
    double const clearance = bodyRadiusMm(weapon::WeaponType::k_disc_launcher_m) +
                             grappleRow().rope_radius.numerical_value_in(mm);
    ASSERT_GT(magnitude(muzzle - mmDoubles(capsuleCenter(owner))), clearance + 100.0);
    scene.world.projectiles = {roundAcross(weapon::WeaponType::k_disc_launcher_m, 2, muzzle.z)};
    scene.world.projectiles[0].live.prev_position = pointAt(muzzle.x, muzzle.y - 500.0, muzzle.z);
    scene.world.projectiles[0].live.position = pointAt(muzzle.x, muzzle.y + 500.0, muzzle.z);
    cutRopesByDamage(&scene.world, bigFlatMap());
    EXPECT_EQ(scene.world.agents[0].live.grapple.phase, GrapplePhase::k_idle);
}

TEST(CutRopesByDamageTest, TheOwnersRoundFiredAwayFromAnUpAndBackRopeDoesNotCutIt) {
    CutScene scene = cutScene();
    PlayerState& owner = scene.world.agents[0];
    owner.spawn.loadout.weapons[0] = weapon::WeaponType::k_disc_launcher_m;
    owner.live.slots.current = 0;
    owner.live.grapple.anchor = pointAt(-5000.0, 0.0, 8000.0);
    WeaponAim const aim = weaponAimOf(owner);
    Vec3<double> const start = mmDoubles(muzzlePoint(owner, aim, 0));
    Vec3<double> const end = start + aim.frame * 1000.0;
    Vec3<double> const rope_end = mmDoubles(grappleMuzzlePoint(owner, aim.frame));
    double const clearance = bodyRadiusMm(weapon::WeaponType::k_disc_launcher_m) +
                             grappleRow().rope_radius.numerical_value_in(mm);
    ASSERT_GT(magnitude(start - rope_end), clearance);
    ASSERT_GT(dot(aim.frame, start - rope_end), 0.0);
    ProjectileState round = roundAcross(weapon::WeaponType::k_disc_launcher_m, 1, 0.0);
    round.live.prev_position = pointAt(start.x, start.y, start.z);
    round.live.position = pointAt(end.x, end.y, end.z);
    scene.world.projectiles = {round};
    cutRopesByDamage(&scene.world, bigFlatMap());
    EXPECT_EQ(scene.world.agents[0].live.grapple.phase, GrapplePhase::k_attached);
}

TEST(CutRopesByDamageTest, AFlyingRopeIsCutToo) {
    CutScene scene = cutScene(GrapplePhase::k_flying);
    scene.world.projectiles = {
        roundAcross(weapon::WeaponType::k_disc_launcher_m, 2, scene.centre_z_mm)};
    cutRopesByDamage(&scene.world, bigFlatMap());
    expectRopeCleared(scene.world.agents[0]);
}

// --- grappleCutGate and the cut in step() ---

TEST(GrappleCutGateTest, OpenOnlyForAFlyingOrAttachedGrappleOnTheArm) {
    PlayerState p = makeGrapplerAt(1, 0.0, 0.0, 0.0);
    for (GrapplePhase const phase : {GrapplePhase::k_flying, GrapplePhase::k_attached}) {
        p.live.grapple.phase = phase;
        EXPECT_TRUE(grappleCutGate(p)) << static_cast<int>(phase);
    }
    for (GrapplePhase const phase : {GrapplePhase::k_idle, GrapplePhase::k_retracting}) {
        p.live.grapple.phase = phase;
        EXPECT_FALSE(grappleCutGate(p)) << static_cast<int>(phase);
    }
    p.live.grapple.phase = GrapplePhase::k_attached;
    p.live.arm.item = ArmItem::k_grenade;
    EXPECT_FALSE(grappleCutGate(p));
}

TEST(StepWorldGrappleCutTest, HoldingThrowDuringFlightCutsToIdleWithTheFloorAndThePouchKept) {
    GameMap const map = bigFlatMap();
    WorldState world = flyingHookWorld(pointAt(3000, 0, 5000), mmPerS(20'000, 0, 0));
    world.agents[0].live.arm.cooldown_remaining = 0 * ns;
    auto const items_before = world.agents[0].live.arm.items_ready;
    PlayerInputState in;
    in.intents.throw_held = true;
    WorldInput msg;
    msg.agent_inputs = {in};
    world = stepWorld(world, msg, map);
    PlayerState const& p = world.agents[0];
    EXPECT_EQ(p.live.grapple.phase, GrapplePhase::k_idle);
    EXPECT_EQ(p.live.arm.cooldown_remaining,
              weapon::describe(weapon::WeaponType::k_grapple).cooldown);
    EXPECT_EQ(p.live.arm.items_ready, items_before);
}

namespace {

NanosecondI64 const k_tick = k_physics_tick_ns * ns;

NanosecondI64 grappleCooldown() { return weapon::describe(weapon::WeaponType::k_grapple).cooldown; }

WorldInput throwHeld() {
    PlayerInputState in;
    in.intents.throw_held = true;
    WorldInput msg;
    msg.agent_inputs = {in};
    return msg;
}

}  // namespace

TEST(StepWorldGrappleCutTest, ACutKeepsALongerDecayedArmCooldown) {
    GameMap const map = bigFlatMap();
    WorldState world = flyingHookWorld(pointAt(3000, 0, 5000), mmPerS(20'000, 0, 0));
    NanosecondI64 const longer = grappleCooldown() + 50 * k_tick;
    world.agents[0].live.arm.cooldown_remaining = longer;
    world = stepWorld(world, throwHeld(), map);
    EXPECT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_idle);
    EXPECT_EQ(world.agents[0].live.arm.cooldown_remaining, longer - k_tick);
}

TEST(StepWorldGrappleCutTest, AnOverchargedAgentsFlyingHookIsCut) {
    GameMap const map = bigFlatMap();
    WorldState world = flyingHookWorld(pointAt(3000, 0, 5000), mmPerS(20'000, 0, 0));
    world.agents[0].live.vitals.overcharge_remaining_ns = 1'000'000'000 * ns;
    auto const items_before = world.agents[0].live.arm.items_ready;
    WorldInput idle;
    idle.agent_inputs = {PlayerInputState{}};
    world = stepWorld(world, idle, map);
    EXPECT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_idle);
    EXPECT_EQ(world.agents[0].live.grapple.pivot_count, 0);
    EXPECT_EQ(world.agents[0].live.arm.items_ready, items_before);
}

TEST(StepWorldGrappleCutTest, ALateAuthoredCutOfAFlyingHookIsAdmittedWithTheLagOffTheFloor) {
    GameMap const map = bigFlatMap();
    WorldState world = flyingHookWorld(pointAt(3000, 0, 5000), mmPerS(20'000, 0, 0));
    world.tick = tickFromNanos(100 * k_physics_tick_ns);
    world.agents[0].live.arm.cooldown_remaining = 0 * ns;
    AgentAction cut;
    cut.kind = ActionKind::k_grapple_cut;
    cut.tick = tickFromNanos(97 * k_physics_tick_ns);
    cut.seq = 1;
    WorldInput msg;
    msg.agent_inputs = {AgentInput(PlayerControls{}, std::vector<AgentAction>{cut})};
    world = stepWorld(world, msg, map);
    PlayerState const& p = world.agents[0];
    EXPECT_EQ(p.live.grapple.phase, GrapplePhase::k_idle);
    EXPECT_LE(p.live.arm.cooldown_remaining, grappleCooldown() - 3 * k_tick);
    EXPECT_GE(p.live.arm.cooldown_remaining, grappleCooldown() - 4 * k_tick);
}

TEST(StepWorldGrappleRetractTest, ARetractingHookTurnsIdleAfterTheRetractTimeWithoutPulling) {
    GameMap const map = bigFlatMap();
    WorldState world;
    PlayerState owner = makeGrapplerAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple.phase = GrapplePhase::k_retracting;
    owner.live.grapple.anchor = pointAt(20'000, 0, 900);
    owner.live.grapple.attach_length_mm = 1000;
    owner.live.grapple.remaining_ns = grappleRow().retract;
    world.agents = {owner};
    world.rules.constraint = freeHeading();
    WorldInput idle;
    idle.agent_inputs = {PlayerInputState{}};
    std::int64_t const ticks = toNanos(grappleRow().retract) / k_physics_tick_ns;
    for (std::int64_t t = 0; t + 1 < ticks; ++t) {
        world = stepWorld(world, idle, map);
        ASSERT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_retracting) << "tick " << t;
        EXPECT_QUANTITY_EQ(0 * mm / s, world.agents[0].live.body.velocity.x) << "tick " << t;
    }
    world = stepWorld(world, idle, map);
    EXPECT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_idle);
    EXPECT_QUANTITY_EQ(owner.live.body.position.x, world.agents[0].live.body.position.x);
}

TEST(UpdateRopePivotsTest, AThirdPivotSnapsAndLeavesThePivotsAsTheyWere) {
    GameMap const map =
        flatMapWith({poleAt(0.0, 0.0, 3000.0, 300.0), poleAt(0.0, -3000.0, 3000.0, 300.0),
                     poleAt(0.0, -7500.0, 3000.0, 300.0)});
    AgentGrapple g = fixedRope();
    Vec3<Length> const far = mmVec(0, 8000, 1500);
    ASSERT_EQ(update(&g, mmVec(50, -1500, 1500), far, map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    ASSERT_EQ(update(&g, mmVec(0, -6000, 1500), far, map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 2);
    EXPECT_EQ(g.pivots[0].structure, 1);
    EXPECT_EQ(g.pivots[1].structure, 0);
    AgentGrapple const before = g;

    EXPECT_EQ(update(&g, mmVec(0, -10'000, 1500), far, map), RopeUpdate::k_snapped);
    EXPECT_EQ(g.pivot_count, before.pivot_count);
    EXPECT_EQ(g.pivots, before.pivots);
}

TEST(UpdateRopePivotsTest, APointPivotIsRemovedOnceTheLegIsClear) {
    GameMap const map = flatMapWith({floatingPoleAt(5000.0, 0.0, 4000.0, 6000.0, 300.0)});
    AgentGrapple g = fixedRope();
    Vec3<Length> const far = mmVec(10'000, 0, 5995);
    ASSERT_EQ(update(&g, mmVec(0, 0, 5995), far, map), RopeUpdate::k_intact);
    ASSERT_GE(g.pivot_count, 1);
    ASSERT_EQ(g.pivots[0].kind, RopePivotKind::k_point);

    EXPECT_EQ(update(&g, mmVec(8000, 0, 5995), far, map), RopeUpdate::k_intact);
    EXPECT_EQ(g.pivot_count, 0);
}

TEST(UpdateRopePivotsTest, AnAnchorNearTheFarEdgeOfABoxTopWrapsAnEdgeWithBothLegsClear) {
    GameMap const map = flatMapWith({boxAt(5000.0, 0.0, 1000.0, 1000.0, 1000.0, 1000.0)});
    double const hook_r =
        weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
    AgentGrapple g = fixedRope();
    g.target_id = 0;
    Vec3<Length> const owner = mmVec(0, 0, 1000);
    Vec3<Length> const anchor = mmVec(5900, 0, 2000 + hook_r);
    ASSERT_EQ(update(&g, owner, anchor, map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_edge);
    EXPECT_EQ(g.pivots[0].structure, 0);

    EXPECT_EQ(update(&g, owner, anchor, map), RopeUpdate::k_intact);
    EXPECT_EQ(g.pivot_count, 1);
}

TEST(ApplyGrappleTethersTest, ThePullThroughAPivotReachesAHookedAgentAlongItsLastLeg) {
    GameMap const map = flatMapWith({poleAt(3000.0, 0.0, 3000.0, 300.0)});
    WorldState world;
    PlayerState owner = agentAt(1, 0.0, -1000.0, 0.0);
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_agent;
    owner.live.grapple.target_id = 2;
    owner.live.grapple.attach_length_mm = 3000;
    PlayerState const target = agentAt(2, 6000.0, 1000.0, 0.0);
    world.agents = {owner, target};

    applyGrappleTethers(&world, map, map.structures, k_dt);

    AgentGrapple const& g = world.agents[0].live.grapple;
    ASSERT_EQ(g.phase, GrapplePhase::k_attached);
    ASSERT_EQ(g.pivot_count, 1);
    Vec3<double> const centre = mmDoubles(capsuleCenter(target));
    Vec3<double> const contact{static_cast<double>(toMillimeters(g.pivots[0].far_point.x)),
                               static_cast<double>(toMillimeters(g.pivots[0].far_point.y)),
                               static_cast<double>(toMillimeters(g.pivots[0].far_point.z))};
    Vec3<ExactSpeed> const v = world.agents[1].live.body.velocity;
    Vec3<double> const pulled{v.x.numerical_value_in(mm / s) * 1.0,
                              v.y.numerical_value_in(mm / s) * 1.0,
                              v.z.numerical_value_in(mm / s) * 1.0};
    ASSERT_GT(magnitude(pulled), 0.0);
    EXPECT_GT(dot(normalized(pulled), normalized(contact - centre)), 0.999);
}

// --- stepWorld smoke: wrapping a pole ---

namespace {

// Flat floor plus a 6 m vertical cylinder of radius 300 mm 8 m ahead of the origin.
GameMap poleMap() { return flatMapWith({poleAt(8000.0, 0.0, 3000.0, 300.0)}); }

double horizontalDistanceToPole(PlayerState const& p) {
    return std::hypot(static_cast<double>(toMillimeters(p.live.body.position.x)) - 8000.0,
                      static_cast<double>(toMillimeters(p.live.body.position.y)));
}

// Spins up and releases a grapple aimed at the pole's mid-height and flies the hook until it
// stops flying; counts the flying ticks and whether the hook advanced toward the pole on each.
WorldState throwAtPole(suit::SuitType suit, GameMap const& map, int* flying_ticks,
                       bool* anchor_advanced) {
    WorldState world;
    world.agents = {makeGrapplerAt(1, 0.0, 0.0, 0.0, suit)};
    world.rules.constraint = freeHeading();
    PlayerInputState held = aimAt(8000.0, 0.0, 3000.0);
    held.intents.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held};
    for (std::int64_t t = 0; t < grappleSpinupTicks(); ++t) world = stepWorld(world, held_msg, map);
    WorldInput released_msg;
    released_msg.agent_inputs = {aimAt(8000.0, 0.0, 3000.0)};
    *flying_ticks = 0;
    *anchor_advanced = true;
    std::int64_t prev_x = std::numeric_limits<std::int64_t>::min();
    for (int t = 0; t < 200; ++t) {
        world = stepWorld(world, released_msg, map);
        AgentGrapple const& g = world.agents[0].live.grapple;
        if (g.phase != GrapplePhase::k_flying) break;
        ++*flying_ticks;
        std::int64_t const x = toMillimeters(g.anchor.x);
        if (x <= prev_x) *anchor_advanced = false;
        prev_x = x;
    }
    return world;
}

}  // namespace

TEST(StepWorldGrapplePoleSmokeTest, EverySuitsHookFliesThenHoldsThePole) {
    GameMap const map = poleMap();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        int flying = 0;
        bool advanced = false;
        WorldState const world = throwAtPole(suit, map, &flying, &advanced);
        EXPECT_GE(flying, 2) << "suit " << static_cast<int>(suit);
        EXPECT_TRUE(advanced) << "suit " << static_cast<int>(suit);
        EXPECT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_attached)
            << "suit " << static_cast<int>(suit);
        EXPECT_EQ(world.agents[0].live.grapple.target, GrappleTargetKind::k_world);
        EXPECT_EQ(world.agents[0].live.grapple.target_id, 0u);
    }
}

TEST(StepWorldGrapplePoleSmokeTest, ThePullClosesInThenAnOrbitWrapsThePoleAndAThrowPressCuts) {
    GameMap const map = poleMap();
    int flying = 0;
    bool advanced = false;
    WorldState world = throwAtPole(suit::SuitType::k_light, map, &flying, &advanced);
    ASSERT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_attached);

    // The pre-tensioned band pulls the owner toward the pole.
    double const start = horizontalDistanceToPole(world.agents[0]);
    WorldInput idle;
    idle.agent_inputs = {PlayerInputState{}};
    for (int t = 0; t < 100; ++t) world = stepWorld(world, idle, map);
    ASSERT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_attached);
    EXPECT_LT(horizontalDistanceToPole(world.agents[0]), start);

    // A tangential push while skiing (no ground friction to stop it) winds the rope.
    PlayerState& owner = world.agents[0];
    double const rx = static_cast<double>(toMillimeters(owner.live.body.position.x)) - 8000.0;
    double const ry = static_cast<double>(toMillimeters(owner.live.body.position.y));
    double const r = std::hypot(rx, ry);
    ASSERT_GT(r, 300.0);
    owner.live.body.velocity =
        Vec3<ExactSpeed>{std::llround(-ry / r * 10'000.0) * mm / s,
                         std::llround(rx / r * 10'000.0) * mm / s, 0 * mm / s};
    PlayerInputState ski;
    ski.controls.ski_held = true;
    WorldInput ski_msg;
    ski_msg.agent_inputs = {ski};
    bool wrapped = false;
    std::int32_t first_wrap = 0;
    bool grew = false;
    for (int t = 0; t < 200 && world.agents[0].live.grapple.phase == GrapplePhase::k_attached;
         ++t) {
        world = stepWorld(world, ski_msg, map);
        AgentGrapple const& g = world.agents[0].live.grapple;
        for (std::uint8_t i = 0; i < g.pivot_count; ++i) {
            if (g.pivots[i].kind != RopePivotKind::k_round || g.pivots[i].structure != 0) continue;
            if (!wrapped) {
                wrapped = true;
                first_wrap = g.pivots[i].wrapped_urad;
            } else if (g.pivots[i].wrapped_urad > first_wrap) {
                grew = true;
            }
        }
    }
    EXPECT_TRUE(wrapped) << "no k_round pivot on the pole within 2 s";
    EXPECT_TRUE(grew) << "the wrapped angle never grew";

    // A throw press cuts the rope.
    ASSERT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_attached);
    PlayerInputState cut;
    cut.intents.throw_held = true;
    WorldInput cut_msg;
    cut_msg.agent_inputs = {cut};
    world = stepWorld(world, cut_msg, map);
    EXPECT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_idle);
}

namespace {

WorldState fullStretchWorld() {
    WorldState world;
    PlayerState owner = makeGrapplerAt(1, 0.0, 0.0, 0.0);
    double const centre_z = capsuleCenter(owner).z.numerical_value_in(mm);
    owner.live.grapple.phase = GrapplePhase::k_attached;
    owner.live.grapple.target = GrappleTargetKind::k_world;
    owner.live.grapple.target_id = 999;
    owner.live.grapple.attach_length_mm = 5000;
    owner.live.grapple.anchor = pointAt(5000.0, 0.0, centre_z);
    owner.live.look.view_yaw = 0;
    world.agents = {owner};
    return world;
}

Vec3<Speed> speedOf(PlayerState const& p) {
    return {Speed{p.live.body.velocity.x}, Speed{p.live.body.velocity.y},
            Speed{p.live.body.velocity.z}};
}

}  // namespace

TEST(ApplyGrappleTethersTest, AHalfTurnOfTheViewAtFullStretchChangesVelocityByAtMostOneFullStep) {
    GameMap const map = bigFlatMap();
    WorldState world = fullStretchWorld();
    applyGrappleTethers(&world, map, map.structures, k_dt);
    Vec3<Speed> const before = speedOf(world.agents[0]);

    WorldState steady = world;
    WorldState flicked = world;
    flicked.agents[0].live.look.view_yaw = 32768;
    applyGrappleTethers(&steady, map, map.structures, k_dt);
    applyGrappleTethers(&flicked, map, map.structures, k_dt);

    Speed const rounding = 1.0 * mm / s;
    EXPECT_LE(magnitude(speedOf(flicked.agents[0]) - before), fullStep() + rounding);
    EXPECT_QUANTITY_NEAR(speedOf(steady.agents[0]).x, speedOf(flicked.agents[0]).x, rounding);
    EXPECT_QUANTITY_NEAR(speedOf(steady.agents[0]).y, speedOf(flicked.agents[0]).y, rounding);
    EXPECT_QUANTITY_NEAR(speedOf(steady.agents[0]).z, speedOf(flicked.agents[0]).z, rounding);
}

// --- updateRopePivots on a loaded map: equal with and without the structure grid ---

TEST(UpdateRopePivotsGridTest, LegsThroughAndBesideABaseMatchTheGridlessSolids) {
    GameMap const map = loadMap("maps/katabatic_t2.map.ubd");
    ASSERT_FALSE(map.structures.empty());
    std::optional<std::size_t> const found = testing::highestPlainBox(map);
    ASSERT_TRUE(found.has_value());
    std::size_t const roof = *found;
    StructurePrimitive const& r = map.structures[roof];
    double const top = r.center_z_mm + r.half_z_mm;
    StructurePrimitive crate;
    crate.kind = StructureKind::k_box;
    crate.center_x_mm = r.center_x_mm;
    crate.center_y_mm = r.center_y_mm;
    crate.center_z_mm = top + 500.0;
    crate.half_x_mm = 500.0;
    crate.half_y_mm = 500.0;
    crate.half_z_mm = 500.0;
    StructurePrimitive ball;
    ball.kind = StructureKind::k_sphere;
    ball.center_x_mm = r.center_x_mm + r.half_x_mm / 2.0;
    ball.center_y_mm = r.center_y_mm;
    ball.center_z_mm = top + 400.0;
    ball.radius_mm = 400.0;
    StructurePrimitive cone;
    cone.kind = StructureKind::k_frustum;
    cone.center_x_mm = r.center_x_mm - r.half_x_mm / 2.0;
    cone.center_y_mm = r.center_y_mm;
    cone.center_z_mm = top + 600.0;
    cone.half_z_mm = 600.0;
    cone.radius_mm = 500.0;
    cone.top_radius_mm = 200.0;
    std::vector<StructurePrimitive> const extras = {crate, ball, cone};
    std::vector<StructurePrimitive> plain = map.structures;
    plain.insert(plain.end(), extras.begin(), extras.end());
    SolidSet const grid{map, extras};
    ASSERT_NE(grid.grid(), nullptr);

    double const west = r.center_x_mm - r.half_x_mm - 3000.0;
    double const east = r.center_x_mm + r.half_x_mm + 3000.0;
    double const mid_z = r.center_z_mm;
    struct Leg {
        Vec3<Length> owner;
        Vec3<Length> far;
    };
    std::vector<Leg> const legs = {
        // Through the base, along x and diagonally.
        {mmVec(west, r.center_y_mm, mid_z), mmVec(east, r.center_y_mm, mid_z)},
        {mmVec(west, r.center_y_mm - r.half_y_mm, mid_z),
         mmVec(east, r.center_y_mm + r.half_y_mm, mid_z + 1000.0)},
        // Through the extras on the roof.
        {mmVec(west, r.center_y_mm, top + 450.0), mmVec(east, r.center_y_mm, top + 450.0)},
        // Beside the base and above its roof.
        {mmVec(west, r.center_y_mm + r.half_y_mm + 1500.0, mid_z),
         mmVec(east, r.center_y_mm + r.half_y_mm + 1500.0, mid_z)},
        {mmVec(west, r.center_y_mm, top + 3000.0), mmVec(east, r.center_y_mm, top + 3000.0)},
    };
    int changed = 0;
    for (std::size_t k = 0; k < legs.size(); ++k) {
        for (AgentGrapple const& start : {fixedRope(), flyingRope()}) {
            SCOPED_TRACE(::testing::Message() << "leg " << k);
            AgentGrapple with_grid = start;
            AgentGrapple without = start;
            RopeUpdate const a =
                updateRopePivots(&with_grid, legs[k].owner, legs[k].far, map, grid);
            RopeUpdate const b = updateRopePivots(&without, legs[k].owner, legs[k].far, map, plain);
            EXPECT_EQ(a, b);
            ASSERT_EQ(with_grid.pivot_count, without.pivot_count);
            for (std::size_t p = 0; p < with_grid.pivots.size(); ++p) {
                EXPECT_TRUE(with_grid.pivots[p] == without.pivots[p]) << "pivot " << p;
            }
            if (a == RopeUpdate::k_snapped || with_grid.pivot_count > 0) ++changed;
        }
    }
    // Not vacuous: the legs through the base or the extras wrap or snap.
    EXPECT_GT(changed, 0);
}

// --- updateRopePivots: every leg is swept exactly, the far leg too ---

namespace {

double hookRadiusMm() {
    return weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
}

double sweepRadiusMm() { return grappleRow().rope_radius.numerical_value_in(mm) / 2.0; }

Vec3<double> pointMm(Vec3Point<ExactLength> const& p) {
    return {static_cast<double>(toMillimeters(p.x)), static_cast<double>(toMillimeters(p.y)),
            static_cast<double>(toMillimeters(p.z))};
}

// The header's "Sweep X->Y" against one solid.
bool sweepMeets(StructurePrimitive const& solid, Vec3<double> const& from, Vec3<double> const& to) {
    return firstHit(
               solid,
               MovingBody{.bottom_mm = from, .motion_mm = to - from, .radius_mm = sweepRadiusMm()})
        .has_value();
}

// Whether any straight leg of the rope meets `solid`.
bool ropeMeets(AgentGrapple const& g, Vec3<Length> const& owner, Vec3<Length> const& far,
               StructurePrimitive const& solid) {
    Vec3<double> from = mmDoubles(owner);
    for (std::uint8_t i = 0; i < g.pivot_count; ++i) {
        if (sweepMeets(solid, from, pointMm(g.pivots[i].owner_point))) return true;
        from = pointMm(g.pivots[i].far_point);
    }
    return sweepMeets(solid, from, mmDoubles(far));
}

// A rope hooked to the -x face of a block 9 m out and bent round the upright edge of a wall 3 m
// out. The owner climbs beside the wall, so the bend climbs the edge and the far leg tilts up
// about the standing anchor. The wall is structure 0, the block 1, `obstacles` follow.
struct ClimbingRope {
    static constexpr int k_ticks = 176;
    Vec3<Length> anchor = mmVec(9000.0 - hookRadiusMm(), 900.0, 1000.0);
    GameMap map;
    AgentGrapple rope;

    explicit ClimbingRope(std::vector<StructurePrimitive> const& obstacles = {}) {
        std::vector<StructurePrimitive> structures = {
            boxAt(3000.0, -2000.0, 2500.0, 10.0, 2500.0, 2500.0),
            boxAt(9500.0, 900.0, 2500.0, 500.0, 1000.0, 2500.0)};
        structures.insert(structures.end(), obstacles.begin(), obstacles.end());
        map = flatMapWith(std::move(structures));
        rope = fixedRope();
        rope.target_id = 1;
    }

    static Vec3<Length> ownerAt(int tick) { return mmVec(0.0, 0.0, 1000.0 + 20.0 * tick); }

    RopeUpdate step(int tick) { return update(&rope, ownerAt(tick), anchor, map); }

    bool meets(int tick, StructurePrimitive const& solid) const {
        return ropeMeets(rope, ownerAt(tick), anchor, solid);
    }
};

// A bar lying across the far leg's path, above where the leg starts.
StructurePrimitive barAcrossTheFarLeg() {
    StructurePrimitive bar;
    bar.kind = StructureKind::k_capsule;
    bar.center_x_mm = 6000.0;
    bar.center_y_mm = 700.0;
    bar.center_z_mm = 1800.0;
    bar.yaw_rad = std::numbers::pi / 2.0;
    bar.pitch_rad = std::numbers::pi / 2.0;
    bar.half_z_mm = 1500.0;
    bar.radius_mm = 200.0;
    return bar;
}

StructurePrimitive beamAcrossTheFarLeg() {
    return boxAt(6000.0, 700.0, 1800.0, 200.0, 1500.0, 200.0);
}

}  // namespace

TEST(UpdateRopePivotsTest, AClimbingBendWithNothingInTheWayStaysTheOnlyBend) {
    ClimbingRope scene;
    bool crosses_the_bar = false;
    std::int64_t lowest = 0;
    std::int64_t highest = 0;
    for (int t = 0; t < ClimbingRope::k_ticks; ++t) {
        ASSERT_EQ(scene.step(t), RopeUpdate::k_intact) << "tick " << t;
        ASSERT_EQ(scene.rope.pivot_count, 1) << "tick " << t;
        EXPECT_EQ(scene.rope.pivots[0].structure, 0) << "tick " << t;
        highest = toMillimeters(scene.rope.pivots[0].far_point.z);
        if (t == 0) lowest = highest;
        crosses_the_bar = crosses_the_bar || scene.meets(t, barAcrossTheFarLeg());
    }
    EXPECT_GT(highest, lowest) << "the bend climbs the edge";
    EXPECT_TRUE(crosses_the_bar) << "the obstacle tests need this leg to run into the bar";
}

TEST(UpdateRopePivotsTest, AFarLegClimbingIntoASecondStructureBendsThereWithTheAnchorStill) {
    StructurePrimitive const bar = barAcrossTheFarLeg();
    ClimbingRope scene({bar});
    bool bent = false;
    for (int t = 0; t < ClimbingRope::k_ticks; ++t) {
        ASSERT_EQ(scene.step(t), RopeUpdate::k_intact) << "tick " << t;
        ASSERT_GE(scene.rope.pivot_count, 1) << "tick " << t;
        EXPECT_EQ(scene.rope.pivots[0].structure, 0) << "tick " << t;
        EXPECT_FALSE(scene.meets(t, bar)) << "tick " << t;
        if (t == 0) {
            ASSERT_EQ(scene.rope.pivot_count, 1);
        }
        if (scene.rope.pivot_count == 2) {
            bent = true;
            EXPECT_EQ(scene.rope.pivots[1].structure, 2) << "tick " << t;
            EXPECT_EQ(scene.rope.pivots[1].kind, RopePivotKind::k_round) << "tick " << t;
        }
    }
    EXPECT_TRUE(bent);
}

TEST(UpdateRopePivotsTest, AFarLegClimbingIntoASecondBoxSnapsAtTheTouchKeepingThePivots) {
    StructurePrimitive const beam = beamAcrossTheFarLeg();
    ClimbingRope scene({beam});
    bool snapped = false;
    for (int t = 0; t < ClimbingRope::k_ticks && !snapped; ++t) {
        AgentGrapple const before = scene.rope;
        snapped = scene.step(t) == RopeUpdate::k_snapped;
        if (snapped) {
            EXPECT_GT(t, 0);
            EXPECT_EQ(scene.rope.pivot_count, before.pivot_count);
            EXPECT_EQ(scene.rope.pivots, before.pivots);
        } else {
            ASSERT_EQ(scene.rope.pivot_count, 1) << "tick " << t;
            EXPECT_FALSE(scene.meets(t, beam)) << "tick " << t;
        }
    }
    EXPECT_TRUE(snapped);
}

// The hook lies on a block's top; the far leg leaves over the block's rim within the sweep's
// radius of the top, but from in front of the top's plane, so the rope does not enter the block.
TEST(UpdateRopePivotsTest, TheAnchorsOwnStructureBrushedByTheFarLegAddsNoBend) {
    double const top = 2000.0;
    StructurePrimitive const block = boxAt(6000.0, 0.0, top / 2.0, 1000.0, 1500.0, top / 2.0);
    GameMap const map = flatMapWith({boxAt(4900.0, -2000.0, 2500.0, 10.0, 2800.0, 2500.0), block});
    Vec3<Length> const anchor = mmVec(6000.0, 900.0, top + hookRadiusMm());
    int brushed = 0;
    for (double owner_z = top - 1500.0; owner_z <= top; owner_z += 1.0) {
        Vec3<Length> const owner = mmVec(0.0, 0.0, owner_z);
        AgentGrapple g = fixedRope();
        g.target_id = 1;
        RopeUpdate const first = update(&g, owner, anchor, map);
        if (first == RopeUpdate::k_intact && g.pivot_count == 1 && g.pivots[0].structure == 0 &&
            toMillimeters(g.pivots[0].far_point.z) >= static_cast<std::int64_t>(top) &&
            sweepMeets(block, pointMm(g.pivots[0].far_point), mmDoubles(anchor))) {
            ++brushed;
            EXPECT_EQ(update(&g, owner, anchor, map), RopeUpdate::k_intact) << owner_z;
            EXPECT_EQ(g.pivot_count, 1) << owner_z;
        }
    }
    EXPECT_GT(brushed, 0) << "no owner height made the far leg brush the block";
}

namespace {

// A tower on the floor at the origin, narrowing or widening upward, and the distances of a rope
// wound round it: the far end low, the owner end high, both close, so that its two contacts lie
// where the tower's radius differs.
struct TaperedTower {
    double bottom_radius;
    double top_radius;
    double height;
    double far_distance;
    double owner_distance;

    StructurePrimitive solid() const {
        StructurePrimitive tower = poleAt(0.0, 0.0, height / 2.0, bottom_radius);
        tower.top_radius_mm = top_radius;
        return tower;
    }
    double surfaceRadiusAt(double z) const {
        return bottom_radius + (top_radius - bottom_radius) * z / height;
    }
    double ownerZ() const { return 0.9 * height; }

    // The rope has one round pivot on the tower, both its contacts lie a rope radius off the
    // surface and neither leg meets the tower.
    void expectOneBendOnTheSurface(AgentGrapple const& g, Vec3<Length> const& owner,
                                   Vec3<Length> const& far) const {
        ASSERT_EQ(g.pivot_count, 1);
        EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_round);
        EXPECT_EQ(g.pivots[0].structure, 0);
        double const rope_radius = grappleRow().rope_radius.numerical_value_in(mm);
        double const slant = std::hypot(1.0, (top_radius - bottom_radius) / height);
        for (Vec3<double> const& contact :
             {pointMm(g.pivots[0].far_point), pointMm(g.pivots[0].owner_point)}) {
            double const off =
                (std::hypot(contact.x, contact.y) - surfaceRadiusAt(contact.z)) / slant;
            EXPECT_NEAR(off, rope_radius, 1.0);
        }
        EXPECT_FALSE(sweepMeets(solid(), pointMm(g.pivots[0].far_point), mmDoubles(far)));
        EXPECT_FALSE(sweepMeets(solid(), pointMm(g.pivots[0].owner_point), mmDoubles(owner)));
    }
};

constexpr std::array<TaperedTower, 3> k_towers = {{{.bottom_radius = 1700.0,
                                                    .top_radius = 1500.0,
                                                    .height = 8852.0,
                                                    .far_distance = 2500.0,
                                                    .owner_distance = 2600.0},
                                                   {.bottom_radius = 1500.0,
                                                    .top_radius = 1700.0,
                                                    .height = 8852.0,
                                                    .far_distance = 2500.0,
                                                    .owner_distance = 2600.0},
                                                   {.bottom_radius = 6000.0,
                                                    .top_radius = 5000.0,
                                                    .height = 21'755.0,
                                                    .far_distance = 7500.0,
                                                    .owner_distance = 7600.0}}};

}  // namespace

TEST(UpdateRopePivotsTest, AnAnchoredRopeWindingRoundATaperedTowerKeepsItsOneBend) {
    for (TaperedTower const& tower : k_towers) {
        SCOPED_TRACE(::testing::Message() << "height " << tower.height);
        GameMap const map = flatMapWith({tower.solid()});
        Vec3<Length> const anchor = mmVec(tower.far_distance, 0.0, 500.0);
        AgentGrapple g = fixedRope();
        double const step = 100.0 / tower.owner_distance;
        for (double angle = 2.5; angle < 2.5 + 3.0 * std::numbers::pi; angle += step) {
            SCOPED_TRACE(::testing::Message() << "owner at " << angle << " rad");
            Vec3<Length> const owner =
                mmVec(tower.owner_distance * std::cos(angle),
                      tower.owner_distance * std::sin(angle), tower.ownerZ());
            ASSERT_EQ(update(&g, owner, anchor, map), RopeUpdate::k_intact);
            ASSERT_NO_FATAL_FAILURE(tower.expectOneBendOnTheSurface(g, owner, anchor));
        }
    }
}

TEST(UpdateRopePivotsTest, AFlyingHookPassingATaperedTowerKeepsItsOneBend) {
    for (TaperedTower const& tower : k_towers) {
        SCOPED_TRACE(::testing::Message() << "height " << tower.height);
        GameMap const map = flatMapWith({tower.solid()});
        Vec3<Length> const owner = mmVec(-tower.owner_distance, 0.0, tower.ownerZ());
        AgentGrapple g = flyingRope();
        for (double flown = 0.0; flown <= 1500.0; flown += 100.0) {
            SCOPED_TRACE(::testing::Message() << "flown " << flown);
            Vec3<Length> const hook = mmVec(0.8 * tower.far_distance + 0.3 * flown,
                                            0.24 * tower.far_distance - flown, 500.0);
            ASSERT_EQ(update(&g, owner, hook, map), RopeUpdate::k_intact);
            ASSERT_NO_FATAL_FAILURE(tower.expectOneBendOnTheSurface(g, owner, hook));
        }
    }
}

// The hook flies round a box behind the edge the rope bends over, until the straight far leg would
// cut through that same box: a second edge, so the rope snaps.
TEST(UpdateRopePivotsTest, AFarLegMeetingTheBoxOfItsOwnEdgePivotAgainSnaps) {
    StructurePrimitive const box = boxAt(0.0, 0.0, 1000.0, 1000.0, 1000.0, 1000.0);
    GameMap const map = flatMapWith({box});
    Vec3<Length> const owner = mmVec(-1000.0, -2000.0, 1000.0);
    AgentGrapple g = flyingRope();
    bool snapped = false;
    int kept = 0;
    for (double angle = 0.2; angle < std::numbers::pi && !snapped; angle += 0.04) {
        SCOPED_TRACE(::testing::Message() << "hook at " << angle << " rad");
        Vec3<Length> const hook = mmVec(2500.0 * std::cos(angle), 2500.0 * std::sin(angle), 1000.0);
        AgentGrapple const before = g;
        snapped = update(&g, owner, hook, map) == RopeUpdate::k_snapped;
        if (snapped) {
            ASSERT_EQ(before.pivot_count, 1);
            EXPECT_TRUE(sweepMeets(box, pointMm(before.pivots[0].far_point), mmDoubles(hook)));
            EXPECT_FALSE(sweepMeets(box, pointMm(before.pivots[0].owner_point), mmDoubles(owner)));
            EXPECT_EQ(g.pivot_count, before.pivot_count);
            EXPECT_EQ(g.pivots, before.pivots);
        } else {
            ++kept;
            ASSERT_EQ(g.pivot_count, 1);
            EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_edge);
            EXPECT_FALSE(ropeMeets(g, owner, hook, box));
        }
    }
    EXPECT_TRUE(snapped);
    EXPECT_GT(kept, 1);
}

TEST(UpdateRopePivotsTest, AThinPlateAnywhereAlongAFortyMetreLegIsMet) {
    double const half_leg = 20'000.0;
    Vec3<Length> const owner = mmVec(-half_leg, 0, 1000);
    Vec3<Length> const far = mmVec(half_leg, 0, 1000);
    int tried = 0;
    for (double x = -half_leg + 100.0; x <= half_leg - 100.0; x += 97.3) {
        GameMap const map = flatMapWith({boxAt(x, 0.0, 1000.0, 10.0, 300.0, 300.0)});
        AgentGrapple g = fixedRope();
        RopeUpdate const result = update(&g, owner, far, map);
        EXPECT_TRUE(result == RopeUpdate::k_snapped || g.pivot_count == 1) << "plate at " << x;
        ++tried;
    }
    EXPECT_GT(tried, 100);
}

// A deployable's upright corner pointing at the leg from the side: within the sweep's radius only
// over a few millimetres of the leg, which any stepping along it can miss.
TEST(UpdateRopePivotsTest, ACornerJustInsideTheSweepsRadiusIsMetAndJustOutsideIsNot) {
    double const half_leg = 20'000.0;
    double const half = 100.0;
    double const corner = half * std::numbers::sqrt2;
    GameMap const map = bigFlatMap();
    for (double x = -half_leg + 500.0; x <= half_leg - 500.0; x += 197.3) {
        for (bool const inside : {true, false}) {
            double const gap = sweepRadiusMm() + (inside ? -0.1 : 0.1);
            StructurePrimitive crate = boxAt(x, corner + gap, 1000.0, half, half, half);
            crate.yaw_rad = std::numbers::pi / 4.0;
            std::vector<StructurePrimitive> const solids = {crate};
            AgentGrapple g = fixedRope();
            EXPECT_EQ(updateRopePivots(&g, mmVec(-half_leg, 0, 1000), mmVec(half_leg, 0, 1000), map,
                                       solids),
                      inside ? RopeUpdate::k_snapped : RopeUpdate::k_intact)
                << "corner at " << x << " gap " << gap;
        }
    }
}

namespace {

double uniform(std::mt19937_64& rng, double lo, double hi) {
    // Built from the raw bits: std::uniform_real_distribution differs between standard libraries.
    return lo + (hi - lo) * static_cast<double>(rng() >> 11U) * 0x1.0p-53;
}

Vec3<Length> lengthsOf(Vec3<double> const& v) { return mmVec(v.x, v.y, v.z); }

}  // namespace

// Hooks cast at the skatepark's structures hold there while their owners drift away; each rope is
// advanced over the map's grid and over the bare structures.
TEST(UpdateRopePivotsGridTest, DriftingRopesOnTheSkateparkMatchTheGridlessSolids) {
    constexpr int k_casts = 300;
    constexpr int k_ticks = 60;
    GameMap const map = loadMap("maps/ubd_skatepark.map.ubd");
    SolidSet const grid{map};
    SolidSet const plain{map.structures};
    ASSERT_NE(grid.grid(), nullptr);
    ASSERT_EQ(plain.grid(), nullptr);
    std::mt19937_64 rng(10);
    int attached = 0;
    int bent = 0;
    int two_bends = 0;
    for (int n = 0; n < k_casts; ++n) {
        SCOPED_TRACE(n);
        StructurePrimitive const& s = map.structures[rng() % map.structures.size()];
        Vec3<double> const centre{s.center_x_mm, s.center_y_mm, s.center_z_mm};
        Vec3<double> owner =
            centre + Vec3<double>{uniform(rng, -15000, 15000), uniform(rng, -15000, 15000),
                                  uniform(rng, 0, 8000)};
        Vec3<double> const dir = normalized(centre - owner);
        Vec3Point<ExactLength> const origin = pointAt(owner.x, owner.y, owner.z);
        std::vector<PlayerState> const nobody;
        GrappleHit const hit = grappleCast(origin, dir, grappleRow().range, map, grid, nobody, 0,
                                           std::span<FlagState const>{});
        GrappleHit const bare = grappleCast(origin, dir, grappleRow().range, map, plain, nobody, 0,
                                            std::span<FlagState const>{});
        ASSERT_EQ(hit.outcome, bare.outcome);
        ASSERT_EQ(hit.target_id, bare.target_id);
        EXPECT_QUANTITY_EQ(bare.anchor.x, hit.anchor.x);
        EXPECT_QUANTITY_EQ(bare.anchor.y, hit.anchor.y);
        EXPECT_QUANTITY_EQ(bare.anchor.z, hit.anchor.z);
        if (hit.outcome != GrappleCastOutcome::k_attached) continue;
        ++attached;
        AgentGrapple a = fixedRope();
        a.target_id = hit.target_id;
        AgentGrapple b = a;
        Vec3<Length> const far = lengthsOf(pointMm(hit.anchor));
        Vec3<double> const drift{uniform(rng, -200, 200), uniform(rng, -200, 200),
                                 uniform(rng, -60, 60)};
        bool counted_one = false;
        bool counted_two = false;
        for (int t = 0; t < k_ticks; ++t) {
            RopeUpdate const with_grid = updateRopePivots(&a, lengthsOf(owner), far, map, grid);
            RopeUpdate const without = updateRopePivots(&b, lengthsOf(owner), far, map, plain);
            ASSERT_EQ(with_grid, without) << "tick " << t;
            ASSERT_EQ(a.pivot_count, b.pivot_count) << "tick " << t;
            ASSERT_EQ(a.pivots, b.pivots) << "tick " << t;
            counted_one = counted_one || a.pivot_count >= 1;
            counted_two = counted_two || a.pivot_count >= 2;
            if (with_grid == RopeUpdate::k_snapped) break;
            owner = owner + drift;
        }
        bent += counted_one ? 1 : 0;
        two_bends += counted_two ? 1 : 0;
    }
    EXPECT_GT(attached, k_casts / 4);
    EXPECT_GT(bent, 0);
    EXPECT_GT(two_bends, 0);
}

// --- stepWorld smoke on a loaded map ---

TEST(StepWorldGrappleSmokeTest, AHookFiredAtAStructureOfALoadedMapAttachesAndPulls) {
    GameMap const map = loadMap("maps/katabatic_t2.map.ubd");
    std::optional<std::size_t> const found = testing::highestPlainBox(map);
    ASSERT_TRUE(found.has_value());
    StructurePrimitive const& roof = map.structures[*found];
    double const top = roof.center_z_mm + roof.half_z_mm;
    double const side = 10'000.0;

    WorldState world;
    world.rules.constraint = freeHeading();
    world.agents = {makeGrapplerAt(1, roof.center_x_mm - side, roof.center_y_mm, top + side)};
    PlayerInputState held = aimAt(roof.center_x_mm, roof.center_y_mm, top);
    held.intents.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held};
    for (std::int64_t t = 0; t < grappleSpinupTicks(); ++t) world = stepWorld(world, held_msg, map);
    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_msg;
    released_msg.agent_inputs = {released};
    world = flyHook(stepWorld(world, released_msg, map), released_msg, map);

    AgentGrapple const& g = world.agents[0].live.grapple;
    ASSERT_EQ(g.phase, GrapplePhase::k_attached);
    EXPECT_EQ(g.target, GrappleTargetKind::k_world);
    ASSERT_LT(g.target_id, map.structures.size());

    ExactSpeed const before = world.agents[0].live.body.velocity.x;
    for (int t = 0; t < 10; ++t) world = stepWorld(world, released_msg, map);
    EXPECT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_attached);
    EXPECT_GT(world.agents[0].live.body.velocity.x, before) << "pulled toward the anchor, +x";
}

// --- ropePivotAxis against the world's own frame of a tilted structure ---

TEST(RopePivotAxisTiltTest, TheEdgesOfATiltedBoxAndWedgeRunBetweenItsTurnedCorners) {
    using CornerPair = std::pair<std::size_t, std::size_t>;
    std::vector<CornerPair> const box_edges = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                               {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    std::vector<CornerPair> const wedge_edges = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5},
                                                 {1, 4}, {2, 5}, {0, 4}, {3, 5}};
    for (StructureKind const kind : {StructureKind::k_box, StructureKind::k_wedge}) {
        StructurePrimitive s = boxAt(1000.0, -2000.0, 3000.0, 900.0, 600.0, 400.0);
        s.kind = kind;
        s.yaw_rad = 0.7;
        s.pitch_rad = -0.4;
        s.roll_rad = 0.9;
        if (kind == StructureKind::k_box) s.top_inset_pos_x_mm = 200.0;
        StructureCorners const corners = structureCorners(s);
        std::vector<CornerPair> const& edges =
            kind == StructureKind::k_box ? box_edges : wedge_edges;
        for (std::size_t f = 0; f < edges.size(); ++f) {
            SCOPED_TRACE(::testing::Message()
                         << "kind " << static_cast<int>(kind) << " edge " << f);
            std::optional<RopeAxis> const axis =
                ropePivotAxis(s, RopePivotKind::k_edge, static_cast<std::uint8_t>(f), {}, {}, {},
                              grappleRow().rope_radius.numerical_value_in(mm));
            ASSERT_TRUE(axis.has_value());
            Vec3<double> const start = structureWorldPoint(s, corners.points[edges[f].first]);
            Vec3<double> const end = structureWorldPoint(s, corners.points[edges[f].second]);
            EXPECT_LT(magnitude(axis->origin_mm - start), 1e-6);
            EXPECT_LT(magnitude(axis->origin_mm + axis->direction * axis->extent_max_mm - end),
                      1e-6);
        }
    }
}

// --- updateRopePivots while the owner moves: corners, pipes, joints, tower tops ---

namespace {

double ropeLengthMm(AgentGrapple const& g, Vec3<Length> const& owner, Vec3<Length> const& far,
                    GameMap const& map) {
    return ropePath(g, mmDoubles(owner), mmDoubles(far), map.structures).length_mm;
}

// Moves the owner end along `way` in steps of at most `step_mm`, updating `g` at each place and
// calling `check(owner end)` while the rope holds. Stops at a snap or a fatal failure.
template <typename Check>
RopeUpdate walkOwner(AgentGrapple* g, std::vector<Vec3<double>> const& way, double step_mm,
                     Vec3<Length> const& far, GameMap const& map, Check const& check) {
    for (std::size_t i = 1; i < way.size(); ++i) {
        Vec3<double> const leg = way[i] - way[i - 1];
        int const steps = static_cast<int>(std::ceil(magnitude(leg) / step_mm));
        for (int k = 0; k <= steps; ++k) {
            Vec3<Length> const owner =
                lengthsOf(way[i - 1] + leg * (static_cast<double>(k) / steps));
            if (update(g, owner, far, map) == RopeUpdate::k_snapped) return RopeUpdate::k_snapped;
            check(owner);
            if (::testing::Test::HasFatalFailure()) return RopeUpdate::k_intact;
        }
    }
    return RopeUpdate::k_intact;
}

AgentGrapple ropeHookedTo(std::uint64_t structure) {
    AgentGrapple g = fixedRope();
    g.target_id = structure;
    return g;
}

// A pipe along y whose section covers `sweep` symmetric about straight down, centred at height
// `cz`: shells at 3 m and 3.3 m.
StructurePrimitive openPipeAt(double cz, double sweep, ArcEdge edge) {
    StructurePrimitive p = ringAt(0.0, cz);
    p.radius_mm = 3000.0;
    p.length_mm = 8000.0;
    p.sweep_start_rad = -sweep / 2.0;
    p.sweep_rad = sweep;
    p.arc_edge = edge;
    return p;
}

// Where a hook holds on the pipe's inner wall, `angle` from straight down toward +x.
Vec3<Length> hookInside(StructurePrimitive const& pipe, double angle) {
    double const r = pipe.radius_mm - hookRadiusMm();
    return mmVec(r * std::sin(angle), 0.0, pipe.center_z_mm - r * std::cos(angle));
}

// Out over the +x lip of a half pipe centred at 5 m and down beside it.
std::vector<Vec3<double>> const k_over_the_lip = {
    {2000.0, 0.0, 5600.0}, {4500.0, 300.0, 5600.0}, {4500.0, 300.0, 3500.0}};

}  // namespace

TEST(UpdateRopePivotsTest, AnOwnerRisingOverACornerLosesTheBendAndHasTheStraightRope) {
    GameMap const map = flatMapWith({thinWallAt(3000.0)});
    for (double const far_y : {600.0, 700.0}) {
        for (double const owner_y : {-400.0, 0.0, 200.0}) {
            SCOPED_TRACE(::testing::Message() << "far y " << far_y << " owner y " << owner_y);
            AgentGrapple g = fixedRope();
            Vec3<Length> const far = mmVec(6000.0, far_y, 1000.0);
            Vec3<double> const top{0.0, owner_y, 6000.0};
            ASSERT_EQ(update(&g, mmVec(0.0, owner_y, 1000.0), far, map), RopeUpdate::k_intact);
            ASSERT_EQ(g.pivot_count, 1);
            ASSERT_EQ(walkOwner(&g, {{0.0, owner_y, 1000.0}, top}, 50.0, far, map,
                                [](Vec3<Length> const&) {}),
                      RopeUpdate::k_intact);
            EXPECT_EQ(g.pivot_count, 0);
            EXPECT_NEAR(ropeLengthMm(g, lengthsOf(top), far, map), magnitude(mmDoubles(far) - top),
                        1e-6);
        }
    }
}

TEST(UpdateRopePivotsTest, ARopeOverARoundedLipHoldsOneEdgeWithItsLegsClearOfThePipe) {
    StructurePrimitive const pipe = openPipeAt(5000.0, std::numbers::pi, ArcEdge::k_rounded);
    GameMap const map = flatMapWith({pipe});
    struct Hold {
        AgentGrapple rope;
        Vec3<Length> far;
    };
    // Held above the pipe by nothing of it, by its far wall (the owner outside is still in front of
    // that anchor's face plane) and by the wall under the lip (the owner outside is behind it).
    std::vector<Hold> const holds = {{fixedRope(), mmVec(0.0, 0.0, 6500.0)},
                                     {ropeHookedTo(0), hookInside(pipe, -std::numbers::pi / 3.0)},
                                     {ropeHookedTo(0), hookInside(pipe, std::numbers::pi / 3.0)}};
    for (std::size_t n = 0; n < holds.size(); ++n) {
        SCOPED_TRACE(::testing::Message() << "hold " << n);
        AgentGrapple g = holds[n].rope;
        RopeUpdate const result =
            walkOwner(&g, k_over_the_lip, 20.0, holds[n].far, map, [&](Vec3<Length> const& owner) {
                ASSERT_LE(g.pivot_count, 1);
                if (g.pivot_count == 1) {
                    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_edge);
                }
                ASSERT_FALSE(ropeMeets(g, owner, holds[n].far, pipe));
            });
        EXPECT_EQ(result, RopeUpdate::k_intact);
        EXPECT_EQ(g.pivot_count, 1);
    }
}

TEST(UpdateRopePivotsTest, ARopePulledDownOverAFlatRimSnapsAtItsSecondEdge) {
    StructurePrimitive const pipe = openPipeAt(5000.0, std::numbers::pi, ArcEdge::k_straight);
    GameMap const map = flatMapWith({pipe});
    for (double const angle : {-std::numbers::pi / 3.0, std::numbers::pi / 3.0}) {
        SCOPED_TRACE(angle);
        Vec3<Length> const far = hookInside(pipe, angle);
        AgentGrapple g = ropeHookedTo(0);
        bool bent = false;
        RopeUpdate const result =
            walkOwner(&g, k_over_the_lip, 20.0, far, map, [&](Vec3<Length> const& owner) {
                bent = bent || (g.pivot_count == 1 && g.pivots[0].kind == RopePivotKind::k_edge);
                ASSERT_LE(g.pivot_count, 1);
                ASSERT_FALSE(ropeMeets(g, owner, far, pipe));
            });
        EXPECT_EQ(result, RopeUpdate::k_snapped);
        EXPECT_TRUE(bent) << "the first edge held before the second one snapped it";
    }
}

TEST(UpdateRopePivotsTest, ARopeRoundAClosedPipeLeavesItsLegsClearOnEitherSide) {
    StructurePrimitive const pipe = ringAt(5000.0, 3000.0);
    GameMap const map = flatMapWith({pipe});
    for (double const owner_z : {2500.0, 3000.0, 3400.0}) {
        for (double const owner_y : {-1200.0, 0.0, 800.0}) {
            SCOPED_TRACE(::testing::Message() << "owner at " << owner_y << ", " << owner_z);
            Vec3<Length> const owner = mmVec(0.0, owner_y, owner_z);
            Vec3<Length> const far = mmVec(10'000.0, 0.0, 3000.0);
            AgentGrapple g = fixedRope();
            for (int tick = 0; tick < 3; ++tick) {
                ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
                ASSERT_EQ(g.pivot_count, 1);
                EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_round);
                EXPECT_FALSE(ropeMeets(g, owner, far, pipe));
            }
        }
    }
}

TEST(UpdateRopePivotsTest, ARopeRoundAPipeSlidesPastTheJointToTheNextPiece) {
    StructurePrimitive first = ringAt(5000.0, 3000.0);
    first.center_y_mm = -2000.0;
    first.end_joined = true;
    StructurePrimitive second = ringAt(5000.0, 3000.0);
    second.center_y_mm = 2000.0;
    second.start_joined = true;
    GameMap const map = flatMapWith({first, second});
    AgentGrapple g = fixedRope();
    for (double y = -1500.0; y <= 1500.0; y += 20.0) {
        SCOPED_TRACE(y);
        Vec3<Length> const owner = mmVec(0.0, y, 3000.0);
        Vec3<Length> const far = mmVec(10'000.0, y, 3000.0);
        ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
        ASSERT_EQ(g.pivot_count, 1);
        EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_round);
        EXPECT_FALSE(ropeMeets(g, owner, far, first));
        EXPECT_FALSE(ropeMeets(g, owner, far, second));
    }
    EXPECT_EQ(g.pivots[0].structure, 1);
}

namespace {

// The places of a rope end moving along `way` in steps of at most `step_mm`.
std::vector<Vec3<double>> placesAlong(std::vector<Vec3<double>> const& way, double step_mm) {
    std::vector<Vec3<double>> places = {way.front()};
    for (std::size_t i = 1; i < way.size(); ++i) {
        Vec3<double> const leg = way[i] - way[i - 1];
        int const steps = static_cast<int>(std::ceil(magnitude(leg) / step_mm));
        for (int k = 1; k <= steps; ++k) {
            places.push_back(way[i - 1] + leg * (static_cast<double>(k) / steps));
        }
    }
    return places;
}

int bendsOfKind(AgentGrapple const& g, RopePivotKind kind) {
    int n = 0;
    for (std::uint8_t i = 0; i < g.pivot_count; ++i) n += g.pivots[i].kind == kind ? 1 : 0;
    return n;
}

// From beside and below a pipe centred at 5 m, up beside it and in over its +x lip.
std::vector<Vec3<double>> const k_up_and_in = {
    {6000.0, 0.0, 1500.0}, {6000.0, 300.0, 9000.0}, {2000.0, 600.0, 9000.0}};

// How much longer than its ends moved applyGrappleTethers lets a rope grow in a tick.
constexpr double k_jump_slack_mm = 200.0;

// 2 and 90 m/s, in mm per tick.
constexpr std::array<double, 2> k_slow_and_fast = {20.0, 900.0};

}  // namespace

// One rope end stands beside and below a half pipe; the other climbs on the far side, comes in over
// the lip and goes back the same way.
TEST(UpdateRopePivotsTest, ARopeRoundAHalfPipePassesFromTheShellOverTheRimAndBack) {
    Vec3<double> const standing{-6000.0, 0.0, 1500.0};
    for (ArcEdge const edge : {ArcEdge::k_straight, ArcEdge::k_rounded}) {
        StructurePrimitive const pipe = openPipeAt(5000.0, std::numbers::pi, edge);
        GameMap const map = flatMapWith({pipe});
        for (double const step : k_slow_and_fast) {
            for (bool const owner_moves : {true, false}) {
                SCOPED_TRACE(::testing::Message() << "rounded " << (edge == ArcEdge::k_rounded)
                                                  << " step " << step << " owner " << owner_moves);
                AgentGrapple g = fixedRope();
                auto const move_to = [&](Vec3<double> const& place) {
                    Vec3<Length> const owner = lengthsOf(owner_moves ? place : standing);
                    Vec3<Length> const far = lengthsOf(owner_moves ? standing : place);
                    ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
                    ASSERT_FALSE(ropeMeets(g, owner, far, pipe));
                };
                auto const length_at = [&](Vec3<double> const& place) {
                    return ropeLengthMm(g, lengthsOf(owner_moves ? place : standing),
                                        lengthsOf(owner_moves ? standing : place), map);
                };
                std::vector<Vec3<double>> places = placesAlong(k_up_and_in, step);
                bool shell_alone = false;
                for (Vec3<double> const& place : places) {
                    ASSERT_NO_FATAL_FAILURE(move_to(place)) << place.x << " " << place.z;
                    shell_alone = shell_alone || (g.pivot_count == 1 &&
                                                  g.pivots[0].kind == RopePivotKind::k_round);
                    if (place.z == places.front().z) {
                        ASSERT_EQ(g.pivot_count, 0) << "test setup: starts straight";
                    }
                }
                EXPECT_TRUE(shell_alone) << "the shell comes before the rim";
                ASSERT_EQ(g.pivot_count, 2);
                RopePivot const& moving_side = g.pivots[owner_moves ? 0 : 1];
                RopePivot const& standing_side = g.pivots[owner_moves ? 1 : 0];
                EXPECT_EQ(moving_side.kind, RopePivotKind::k_edge);
                EXPECT_EQ(standing_side.kind, RopePivotKind::k_round);

                std::reverse(places.begin(), places.end());
                shell_alone = false;
                for (Vec3<double> const& place : places) {
                    ASSERT_NO_FATAL_FAILURE(move_to(place)) << place.x << " " << place.z;
                    shell_alone = shell_alone || (g.pivot_count == 1 &&
                                                  g.pivots[0].kind == RopePivotKind::k_round);
                    if (shell_alone) {
                        EXPECT_EQ(bendsOfKind(g, RopePivotKind::k_edge), 0) << place.z;
                    }
                }
                EXPECT_TRUE(shell_alone) << "the rim goes before the shell";
                EXPECT_EQ(g.pivot_count, 0);
                EXPECT_NEAR(length_at(places.back()), magnitude(places.back() - standing), 1e-6);
            }
        }
    }
}

namespace {

constexpr std::array<double, 4> k_gentle_slopes = {-0.152, -0.092, 0.092, 0.152};

// The way of a rope end over the +x lip of a pipe centred at 5 m, well past the end of its shell.
std::vector<Vec3<double>> wayOverTheLip(double sweep) {
    std::vector<Vec3<double>> way = k_up_and_in;
    if (sweep > std::numbers::pi) {
        way.push_back({-1000.0, 600.0, 9500.0});
        way.push_back({-1000.0, 600.0, 8000.0});
    }
    return way;
}

// A place in the vertical cross-section of a pipe along y it lies in.
struct SectionPlace {
    double angle;
    double radius;
};

// The angle runs from straight down toward +x, in [0, 2 pi).
SectionPlace inSection(StructurePrimitive const& pipe, Vec3<double> const& p) {
    double const x = p.x - pipe.center_x_mm;
    double const z = p.z - pipe.center_z_mm - pipe.slope * (p.y - pipe.center_y_mm);
    double const angle = std::atan2(x, -z);
    return {angle < 0.0 ? angle + 2.0 * std::numbers::pi : angle, std::hypot(x, z)};
}

// How far past the sweep's +x end a rope laid up round the +x side would leave the shell for `to`,
// if the shell went on: the tangent of the cross-section's circle.
double pastTheEnd(StructurePrimitive const& pipe, Vec3<double> const& to) {
    SectionPlace const p = inSection(pipe, to);
    double const r = pipeOuterRadius(pipe) + grappleRow().rope_radius.numerical_value_in(mm);
    return p.angle - std::acos(std::min(r / p.radius, 1.0)) -
           (pipe.sweep_start_rad + pipe.sweep_rad);
}

// The shell's contact beside the rim: on the line at the +x end's angle, a rope radius outside the
// outer shell, to the rounding of its stored whole mm.
void expectOnTheEndLine(StructurePrimitive const& pipe, Vec3<double> const& contact) {
    double const r = pipeOuterRadius(pipe) + grappleRow().rope_radius.numerical_value_in(mm);
    SectionPlace const c = inSection(pipe, contact);
    EXPECT_NEAR(c.radius, r, 1.0);
    EXPECT_NEAR(c.angle * r, (pipe.sweep_start_rad + pipe.sweep_rad) * r, 1.0);
}

}  // namespace

// The same on pipes of a gentle slope either way: no snap, legs clear, no jump in length. Where
// shell and rim are both there, the rim winds as the shell does and the shell's contact beside it
// lies on the end's line. On the way in the rim is there once the rope is well past the end.
void expectShellToRimAndBackOnGentleSlopes(ArcEdge edge, double sweep) {
    Vec3<double> const standing{-6000.0, 0.0, 1500.0};
    std::vector<Vec3<double>> const way = wayOverTheLip(sweep);
    // The header's 26 degrees on a flat rim, with room for the tilted section, and 8 on a lip.
    double const joined_by = (edge == ArcEdge::k_straight ? 29.0 : 8.0) * std::numbers::pi / 180.0;
    for (double const slope : k_gentle_slopes) {
        StructurePrimitive pipe = openPipeAt(5000.0, sweep, edge);
        pipe.slope = slope;
        GameMap const map = flatMapWith({pipe});
        for (double const step : k_slow_and_fast) {
            auto const there_and_back = [&](bool owner_moves) {
                SCOPED_TRACE(::testing::Message() << "slope " << slope << " sweep " << sweep
                                                  << " step " << step << " owner " << owner_moves);
                AgentGrapple g = fixedRope();
                std::vector<Vec3<double>> places = placesAlong(way, step);
                std::size_t const there = places.size();
                std::vector<Vec3<double>> const back(places.rbegin(), places.rend());
                places.insert(places.end(), back.begin(), back.end());
                double length = magnitude(places.front() - standing);
                for (std::size_t i = 0; i < places.size(); ++i) {
                    SCOPED_TRACE(::testing::Message() << places[i].x << " " << places[i].z);
                    Vec3<Length> const owner = lengthsOf(owner_moves ? places[i] : standing);
                    Vec3<Length> const far = lengthsOf(owner_moves ? standing : places[i]);
                    ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
                    ASSERT_FALSE(ropeMeets(g, owner, far, pipe));
                    double const moved = i == 0 ? 0.0 : magnitude(places[i] - places[i - 1]);
                    double const now = ropeLengthMm(g, owner, far, map);
                    ASSERT_LE(now, length + moved + k_jump_slack_mm);
                    length = now;
                    bool const both = bendsOfKind(g, RopePivotKind::k_round) == 1 &&
                                      bendsOfKind(g, RopePivotKind::k_edge) == 1;
                    if (both) {
                        ASSERT_EQ(g.pivots[0].winding, g.pivots[1].winding);
                        ASSERT_NO_FATAL_FAILURE(
                            expectOnTheEndLine(pipe, pointMm(owner_moves ? g.pivots[1].owner_point
                                                                         : g.pivots[0].far_point)));
                    }
                    if (i < there && places[i].z > 7000.0 &&
                        pastTheEnd(pipe, places[i]) > joined_by) {
                        ASSERT_TRUE(both) << "past the end by " << pastTheEnd(pipe, places[i]);
                    }
                    if (i + 1 == there) {
                        ASSERT_TRUE(both) << "the rope lies over the rim";
                    }
                }
                EXPECT_EQ(g.pivot_count, 0);
            };
            there_and_back(true);
            there_and_back(false);
        }
    }
}

TEST(UpdateRopePivotsTest, OnAGentlySlopedRoundedLipTheRimJoinsTheShellWithItsWinding) {
    expectShellToRimAndBackOnGentleSlopes(ArcEdge::k_rounded, std::numbers::pi);
}

TEST(UpdateRopePivotsTest, OnAGentlySlopedThreeQuarterPipeTheLipJoinsTheShellWithItsWinding) {
    expectShellToRimAndBackOnGentleSlopes(ArcEdge::k_rounded, 1.5 * std::numbers::pi);
}

TEST(UpdateRopePivotsTest, OnAGentlySlopedFlatRimTheRimJoinsTheShellWithItsWinding) {
    expectShellToRimAndBackOnGentleSlopes(ArcEdge::k_straight, std::numbers::pi);
}

TEST(UpdateRopePivotsTest, OnAGentlySlopedThreeQuarterPipeTheFlatRimJoinsTheShellWithItsWinding) {
    expectShellToRimAndBackOnGentleSlopes(ArcEdge::k_straight, 1.5 * std::numbers::pi);
}

TEST(UpdateRopePivotsTest, OnAGentlySlopedPipeOf225DegreesTheRimJoinsTheShellWithItsWinding) {
    expectShellToRimAndBackOnGentleSlopes(ArcEdge::k_rounded, 1.25 * std::numbers::pi);
    expectShellToRimAndBackOnGentleSlopes(ArcEdge::k_straight, 1.25 * std::numbers::pi);
}

// Both ends stand still for five seconds, where the rim has just joined the shell (there it may
// come and go) and well past the end.
TEST(UpdateRopePivotsTest, ARopeAtRestOverASlopedPipesRimDoesNotCreep) {
    Vec3<double> const standing{-6000.0, 0.0, 1500.0};
    for (ArcEdge const edge : {ArcEdge::k_straight, ArcEdge::k_rounded}) {
        for (double const sweep : {1.25 * std::numbers::pi, 1.5 * std::numbers::pi}) {
            for (double const slope : k_gentle_slopes) {
                StructurePrimitive pipe = openPipeAt(5000.0, sweep, edge);
                pipe.slope = slope;
                GameMap const map = flatMapWith({pipe});
                auto const come_to_rest = [&](bool owner_moves, bool just_joined) {
                    SCOPED_TRACE(::testing::Message()
                                 << "rounded " << (edge == ArcEdge::k_rounded) << " sweep " << sweep
                                 << " slope " << slope << " owner " << owner_moves
                                 << " just joined " << just_joined);
                    AgentGrapple g = fixedRope();
                    Vec3<Length> owner = lengthsOf(standing);
                    Vec3<Length> far = owner;
                    for (Vec3<double> const& place :
                         placesAlong(wayOverTheLip(sweep), k_slow_and_fast[0])) {
                        (owner_moves ? owner : far) = lengthsOf(place);
                        ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
                        if (just_joined && g.pivot_count == 2) break;
                    }
                    ASSERT_EQ(g.pivot_count, 2);
                    AgentGrapple const start = g;
                    double const length = ropeLengthMm(g, owner, far, map);
                    double farthest = 0.0;
                    double most_change = 0.0;
                    for (int tick = 0; tick < 500; ++tick) {
                        ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact) << tick;
                        ASSERT_EQ(bendsOfKind(g, RopePivotKind::k_round), 1) << tick;
                        if (!just_joined) {
                            ASSERT_EQ(bendsOfKind(g, RopePivotKind::k_edge), 1) << tick;
                        }
                        most_change = std::max(most_change,
                                               std::abs(ropeLengthMm(g, owner, far, map) - length));
                        for (std::uint8_t i = 0; i < g.pivot_count; ++i) {
                            RopePivot const& now = g.pivots[i];
                            RopePivot const& then = now.kind == start.pivots[0].kind
                                                        ? start.pivots[0]
                                                        : start.pivots[1];
                            farthest = std::max(
                                {farthest,
                                 magnitude(pointMm(now.owner_point) - pointMm(then.owner_point)),
                                 magnitude(pointMm(now.far_point) - pointMm(then.far_point))});
                        }
                    }
                    EXPECT_LE(farthest, 3.0);
                    EXPECT_LE(most_change, 3.0);
                };
                for (bool const owner_moves : {true, false}) {
                    come_to_rest(owner_moves, true);
                    come_to_rest(owner_moves, false);
                }
            }
        }
    }
}

// One rope end stays above the pipe's opening; the other goes out over the lip, down beside the
// pipe and in under it at 2 m/s. In its middle and 400 mm from its open end, where that end's rims
// are near the leg too: from a rim no other rim is offered, so the shell takes the second bend.
TEST(UpdateRopePivotsTest, ARopeBentAtTheRimSwingsOntoTheShellWithoutASnap) {
    for (double const outer : {3300.0, 6000.0}) {
        for (double const sweep : {std::numbers::pi, 1.5 * std::numbers::pi}) {
            for (ArcEdge const edge : {ArcEdge::k_rounded, ArcEdge::k_straight}) {
                StructurePrimitive pipe = openPipeAt(2.0 * outer, sweep, edge);
                pipe.radius_mm = outer - pipe.thickness_mm;
                GameMap const map = flatMapWith({pipe});
                for (double const y : {0.0, pipe.length_mm / 2.0 - 400.0}) {
                    for (bool const owner_moves : {true, false}) {
                        SCOPED_TRACE(::testing::Message()
                                     << "outer radius " << outer << " sweep " << sweep
                                     << " rounded " << (edge == ArcEdge::k_rounded) << " y " << y
                                     << " owner " << owner_moves);
                        auto const place_at = [&](double x, double z) {
                            return Vec3<double>{x * outer, y, (2.0 + z) * outer};
                        };
                        Vec3<Length> const still = lengthsOf(place_at(-0.2, 1.3));
                        AgentGrapple g = fixedRope();
                        bool rim_alone = false;
                        for (Vec3<double> const& place :
                             placesAlong({place_at(0.5, 1.6), place_at(1.5, 1.6),
                                          place_at(1.5, -0.5), place_at(0.3, -1.6)},
                                         k_slow_and_fast[0])) {
                            SCOPED_TRACE(::testing::Message() << place.x << " " << place.z);
                            Vec3<Length> const owner = owner_moves ? lengthsOf(place) : still;
                            Vec3<Length> const far = owner_moves ? still : lengthsOf(place);
                            ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
                            ASSERT_FALSE(ropeMeets(g, owner, far, pipe));
                            rim_alone = rim_alone || (g.pivot_count == 1 &&
                                                      g.pivots[0].kind == RopePivotKind::k_edge);
                            if (!rim_alone) {
                                ASSERT_EQ(g.pivot_count, 0) << "the rim comes first";
                            }
                        }
                        EXPECT_TRUE(rim_alone);
                        ASSERT_EQ(g.pivot_count, 2);
                        EXPECT_EQ(g.pivots[owner_moves ? 0 : 1].kind, RopePivotKind::k_round);
                        EXPECT_EQ(g.pivots[owner_moves ? 1 : 0].kind, RopePivotKind::k_edge);
                    }
                }
            }
        }
    }
}

namespace {

// A sloped pipe of a 300 mm wall centred two outer radii up, too long for its open ends to matter.
StructurePrimitive wideSlopedPipe(double outer, double sweep, double slope, ArcEdge edge) {
    StructurePrimitive pipe = openPipeAt(2.0 * outer, sweep, edge);
    pipe.radius_mm = outer - pipe.thickness_mm;
    pipe.length_mm = 40'000.0;
    pipe.slope = slope;
    return pipe;
}

template <typename Check>
void forEachWideSlopedPipe(Check const& check) {
    for (double const outer : {6000.0, 12'500.0}) {
        for (double const sweep : {1.25 * std::numbers::pi, 1.5 * std::numbers::pi}) {
            for (double const slope : k_gentle_slopes) {
                for (ArcEdge const edge : {ArcEdge::k_straight, ArcEdge::k_rounded}) {
                    SCOPED_TRACE(::testing::Message()
                                 << "outer radius " << outer << " sweep " << sweep << " slope "
                                 << slope << " rounded " << (edge == ArcEdge::k_rounded));
                    check(wideSlopedPipe(outer, sweep, slope, edge));
                }
            }
        }
    }
}

// The place in the section y = 0 at `angle` from straight down toward +x, `from_axis` off the axis.
Vec3<double> placeInSection(StructurePrimitive const& pipe, double angle, double from_axis) {
    return {pipe.center_x_mm + from_axis * std::sin(angle), 0.0,
            pipe.center_z_mm - from_axis * std::cos(angle)};
}

// One bend round the shell and one at a rim of the sweep's +x end, winding the same way.
void expectShellAndRimOfThePlusXLip(AgentGrapple const& g) {
    ASSERT_EQ(g.pivot_count, 2);
    ASSERT_EQ(bendsOfKind(g, RopePivotKind::k_round), 1);
    ASSERT_EQ(bendsOfKind(g, RopePivotKind::k_edge), 1);
    EXPECT_EQ(g.pivots[0].winding, g.pivots[1].winding);
    RopePivot const& rim = g.pivots[g.pivots[0].kind == RopePivotKind::k_edge ? 0 : 1];
    EXPECT_EQ(rim.feature / 2, 1) << "ropePivotAxis: features 2 and 3 are the rims of end 1";
    EXPECT_GT(toMillimeters(rim.owner_point.x), 0);
}

}  // namespace

// One rope end rests above the opening; the other goes down outside the +x lip and in under the
// pipe: the rope bends at the rim first and then swings on round the shell.
TEST(UpdateRopePivotsTest, ARopeOverTheLipOfAWideSlopedPipeSwingsOnRoundItsShell) {
    forEachWideSlopedPipe([](StructurePrimitive const& pipe) {
        GameMap const map = flatMapWith({pipe});
        double const outer = pipeOuterRadius(pipe);
        double const centre = pipe.center_z_mm;
        double const ends_z = placeInSection(pipe, pipe.sweep_rad / 2.0, outer).z;
        std::vector<Vec3<double>> const way = {{outer + 1000.0, 0.0, ends_z + 1000.0},
                                               {outer + 1000.0, 0.0, centre - outer},
                                               {0.0, 0.0, centre - outer - 1000.0}};
        auto const swing = [&](double rest_x, double step, bool owner_moves) {
            SCOPED_TRACE(::testing::Message() << "resting at " << rest_x << " step " << step
                                              << " owner " << owner_moves);
            Vec3<Length> const resting = mmVec(rest_x, 0.0, ends_z + 1500.0);
            AgentGrapple g = fixedRope();
            bool rim_alone = false;
            for (Vec3<double> const& place : placesAlong(way, step)) {
                Vec3<Length> const moving = lengthsOf(place);
                ASSERT_EQ(
                    update(&g, owner_moves ? moving : resting, owner_moves ? resting : moving, map),
                    RopeUpdate::k_intact)
                    << place.x << " " << place.z;
                rim_alone =
                    rim_alone || (g.pivot_count == 1 && g.pivots[0].kind == RopePivotKind::k_edge);
            }
            EXPECT_TRUE(rim_alone) << "the rim comes before the shell";
            expectShellAndRimOfThePlusXLip(g);
        };
        for (double const rest_x : {-0.2 * outer, 0.2 * outer}) {
            for (double const step : {20.0, 300.0}) {
                swing(rest_x, step, true);
                swing(rest_x, step, false);
            }
        }
    });
}

// A rope round the bottom of the shell of which one end comes round to just past the +x lip and
// then crosses more than half the opening at once: it still lies over the lip it left the shell by.
TEST(UpdateRopePivotsTest, ARopeEndCrossingTheOpeningInOneTickStaysOnTheLipItLeftBy) {
    forEachWideSlopedPipe([](StructurePrimitive const& pipe) {
        GameMap const map = flatMapWith({pipe});
        double const outer = pipeOuterRadius(pipe);
        double const from_axis = outer + 500.0;
        double const lip = pipe.sweep_rad / 2.0;
        double const opening = 2.0 * std::numbers::pi - pipe.sweep_rad;
        Vec3<Length> const resting = mmVec(-outer - 2000.0, 0.0, pipe.center_z_mm - outer / 2.0);
        auto const cross = [&](bool owner_moves) {
            SCOPED_TRACE(::testing::Message() << "owner " << owner_moves);
            AgentGrapple g = fixedRope();
            auto const move_to = [&](double angle) {
                Vec3<Length> const moving = lengthsOf(placeInSection(pipe, angle, from_axis));
                ASSERT_EQ(
                    update(&g, owner_moves ? moving : resting, owner_moves ? resting : moving, map),
                    RopeUpdate::k_intact)
                    << "at " << angle;
            };
            double const start = -std::numbers::pi / 6.0;
            double const stop = lip + 0.1 * opening;
            int const steps = static_cast<int>(std::ceil((stop - start) * from_axis / 20.0));
            for (int k = 0; k <= steps; ++k) {
                ASSERT_NO_FATAL_FAILURE(move_to(start + (stop - start) * k / steps));
                if (k == 0) {
                    ASSERT_EQ(g.pivot_count, 0) << "test setup: starts straight";
                }
            }
            ASSERT_EQ(bendsOfKind(g, RopePivotKind::k_round), 1) << "test setup: round the shell";
            ASSERT_NO_FATAL_FAILURE(move_to(lip + 0.6 * opening));
            expectShellAndRimOfThePlusXLip(g);
        };
        cross(true);
        cross(false);
    });
}

// The lip has the rope's one edge pivot, so the edge of a box beside the pipe snaps it.
TEST(UpdateRopePivotsTest, ARopeOnARoundedLipSnapsAtTheEdgeOfABox) {
    StructurePrimitive const pipe = openPipeAt(5000.0, std::numbers::pi, ArcEdge::k_rounded);
    StructurePrimitive const box = boxAt(5300.0, 0.0, 1500.0, 500.0, 2000.0, 1500.0);
    Vec3<Length> const resting = mmVec(0.0, 0.0, 6500.0);
    std::vector<Vec3<double>> const places =
        placesAlong({{2000.0, 0.0, 5600.0}, {6500.0, 0.0, 5600.0}, {6500.0, 0.0, 1000.0}}, 20.0);
    for (bool const owner_moves : {true, false}) {
        SCOPED_TRACE(owner_moves);
        auto const owner_at = [&](Vec3<double> const& p) {
            return owner_moves ? lengthsOf(p) : resting;
        };
        auto const far_at = [&](Vec3<double> const& p) {
            return owner_moves ? resting : lengthsOf(p);
        };
        GameMap const without_box = flatMapWith({pipe});
        GameMap const with_box = flatMapWith({pipe, box});
        AgentGrapple free = fixedRope();
        AgentGrapple g = fixedRope();
        bool snapped = false;
        for (Vec3<double> const& place : places) {
            SCOPED_TRACE(::testing::Message() << place.x << " " << place.z);
            ASSERT_EQ(update(&free, owner_at(place), far_at(place), without_box),
                      RopeUpdate::k_intact);
            if (snapped) continue;
            AgentGrapple const before = g;
            snapped = update(&g, owner_at(place), far_at(place), with_box) == RopeUpdate::k_snapped;
            if (snapped) {
                EXPECT_TRUE(ropeMeets(free, owner_at(place), far_at(place), box));
                ASSERT_EQ(before.pivot_count, 1);
                EXPECT_EQ(before.pivots[0].kind, RopePivotKind::k_edge);
                EXPECT_EQ(before.pivots[0].structure, 0);
                EXPECT_EQ(g.pivot_count, before.pivot_count);
                EXPECT_EQ(g.pivots, before.pivots);
            } else {
                ASSERT_FALSE(ropeMeets(g, owner_at(place), far_at(place), box));
            }
        }
        EXPECT_TRUE(snapped);
        EXPECT_EQ(free.pivot_count, 1) << "without the box the lip keeps the rope";
    }
}

namespace {

// A flying hook that swings behind an upright pole, so that the rope bends round the pole's +y side
// and its far leg turns toward -y. The pole is structure 0, `others` follow.
struct SwingBehindAPole {
    Vec3<Length> owner = mmVec(0.0, -1000.0, 1500.0);
    std::vector<Vec3<double>> places =
        placesAlong({{7000.0, 2000.0, 1500.0}, {7000.0, -4000.0, 1500.0}}, 20.0);
    GameMap map;
    AgentGrapple rope = flyingRope();
    AgentGrapple before_snap;

    explicit SwingBehindAPole(std::vector<StructurePrimitive> const& others) {
        std::vector<StructurePrimitive> structures = {poleAt(3000.0, 0.0, 1500.0, 300.0)};
        structures.insert(structures.end(), others.begin(), others.end());
        map = flatMapWith(std::move(structures));
    }

    RopeUpdate run() {
        for (Vec3<double> const& place : places) {
            before_snap = rope;
            if (update(&rope, owner, lengthsOf(place), map) == RopeUpdate::k_snapped) {
                return RopeUpdate::k_snapped;
            }
        }
        return RopeUpdate::k_intact;
    }

    bool meets(StructurePrimitive const& solid) const {
        return ropeMeets(rope, owner, lengthsOf(places.back()), solid);
    }
};

}  // namespace

TEST(UpdateRopePivotsTest, AFarLegBehindARoundPivotBendsAtTheNextStructure) {
    StructurePrimitive const pole = poleAt(5000.0, -1500.0, 1500.0, 300.0);
    StructurePrimitive const box = boxAt(5000.0, -2500.0, 1500.0, 300.0, 1300.0, 1500.0);

    SwingBehindAPole alone({});
    ASSERT_EQ(alone.run(), RopeUpdate::k_intact);
    ASSERT_EQ(alone.rope.pivot_count, 1);
    ASSERT_EQ(alone.rope.pivots[0].kind, RopePivotKind::k_round);

    for (bool const at_box : {false, true}) {
        SCOPED_TRACE(at_box);
        StructurePrimitive const& next = at_box ? box : pole;
        ASSERT_TRUE(alone.meets(next)) << "test setup: the far leg runs into it";
        SwingBehindAPole scene({next});
        ASSERT_EQ(scene.run(), RopeUpdate::k_intact);
        ASSERT_EQ(scene.rope.pivot_count, 2);
        EXPECT_EQ(scene.rope.pivots[0].kind, RopePivotKind::k_round);
        EXPECT_EQ(scene.rope.pivots[0].structure, 0);
        EXPECT_EQ(scene.rope.pivots[1].kind,
                  at_box ? RopePivotKind::k_edge : RopePivotKind::k_round);
        EXPECT_EQ(scene.rope.pivots[1].structure, 1);
        EXPECT_FALSE(scene.meets(next));
    }
}

// The same box, met by a rope that already bends at the edge of a wall before the pole.
TEST(UpdateRopePivotsTest, AFarLegBehindARoundPivotSnapsAtABoxWhenTheRopeHasItsEdge) {
    StructurePrimitive const wall = boxAt(1500.0, -2500.0, 1500.0, 10.0, 2500.0, 1500.0);
    StructurePrimitive const box = boxAt(5000.0, -2500.0, 1500.0, 300.0, 1300.0, 1500.0);

    SwingBehindAPole without_box({wall});
    ASSERT_EQ(without_box.run(), RopeUpdate::k_intact);

    SwingBehindAPole scene({wall, box});
    EXPECT_EQ(scene.run(), RopeUpdate::k_snapped);
    ASSERT_EQ(scene.before_snap.pivot_count, 2);
    EXPECT_EQ(scene.before_snap.pivots[0].kind, RopePivotKind::k_edge);
    EXPECT_EQ(scene.before_snap.pivots[0].structure, 1);
    EXPECT_EQ(scene.before_snap.pivots[1].kind, RopePivotKind::k_round);
    EXPECT_EQ(scene.before_snap.pivots[1].structure, 0);
    EXPECT_EQ(scene.rope.pivot_count, scene.before_snap.pivot_count);
    EXPECT_EQ(scene.rope.pivots, scene.before_snap.pivots);
}

// A rope slantwise round the inner side of a closed curved pipe: the cylinder that stands in for
// the shell is straight, so the farther apart its contacts lie, the deeper they lie in the pipe.
TEST(UpdateRopePivotsTest, AShellBendWithAContactDeepInsideTheShellIsNotKept) {
    double const bend_radius = 12'000.0;
    double const height = 5000.0;
    StructurePrimitive pipe = openPipeAt(height, 2.0 * std::numbers::pi, ArcEdge::k_straight);
    pipe.kind = StructureKind::k_bend;
    pipe.length_mm = 0.0;
    pipe.bend_radius_mm = bend_radius;
    pipe.bend_rad = 2.0;
    pipe.yaw_rad = -1.0;
    GameMap const map = flatMapWith({pipe});
    double const rope_radius = grappleRow().rope_radius.numerical_value_in(mm);
    auto const depth_in_shell = [&](Vec3<double> const& p) {
        return pipeOuterRadius(pipe) - std::hypot(std::hypot(p.x, p.y) - bend_radius, p.z - height);
    };
    for (bool const deep : {false, true}) {
        SCOPED_TRACE(deep);
        double const along = deep ? 5000.0 : 800.0;
        double const from_axis = 4150.0;
        double const angle = 1.15;
        double const x = bend_radius - from_axis * std::cos(angle);
        Vec3<double> const far{x, along, height + from_axis * std::sin(angle)};
        Vec3<double> const owner{x, -along, height - from_axis * std::sin(angle)};
        Vec3<double> const near{bend_radius - pipeOuterRadius(pipe), 0.0, height};
        std::optional<RopeAxis> const axis =
            ropePivotAxis(pipe, RopePivotKind::k_round, 0, far, owner, near, rope_radius);
        ASSERT_TRUE(axis.has_value());
        PivotSolution const plus = solvePivot(*axis, 1, 0.0, far, owner, false);
        PivotSolution const minus = solvePivot(*axis, -1, 0.0, far, owner, false);
        bool const forward = plus.holds && (!minus.holds || plus.wrapped_rad < minus.wrapped_rad);
        PivotSolution const& s = forward ? plus : minus;
        ASSERT_TRUE(s.holds);
        double const depth =
            std::max(depth_in_shell(s.far_point_mm), depth_in_shell(s.owner_point_mm));
        if (deep) {
            ASSERT_GT(depth, 110.0) << "test setup";
        } else {
            ASSERT_LT(depth, 0.0) << "test setup";
        }
        AgentGrapple g = fixedRope();
        g.pivot_count = 1;
        g.pivots[0] = RopePivot{
            .kind = RopePivotKind::k_round,
            .structure = 0,
            .feature = 0,
            .winding = static_cast<std::int8_t>(forward ? 1 : -1),
            .wrapped_urad = static_cast<std::int32_t>(std::lround(s.wrapped_rad * 1e6)),
            .far_point = pointAt(s.far_point_mm.x, s.far_point_mm.y, s.far_point_mm.z),
            .owner_point = pointAt(s.owner_point_mm.x, s.owner_point_mm.y, s.owner_point_mm.z)};
        RopeUpdate const result = update(&g, lengthsOf(owner), lengthsOf(far), map);
        bool const kept =
            result == RopeUpdate::k_intact && bendsOfKind(g, RopePivotKind::k_round) > 0;
        EXPECT_EQ(kept, !deep);
    }
}

TEST(UpdateRopePivotsTest, ARopeFromTheShellPulledDownIntoTheHalfPipeSnapsAtAFlatRimsInnerEdge) {
    Vec3<Length> const far = mmVec(-6000.0, 0.0, 1500.0);
    std::vector<Vec3<double>> way = k_up_and_in;
    way.push_back({1000.0, 600.0, 3500.0});
    for (ArcEdge const edge : {ArcEdge::k_straight, ArcEdge::k_rounded}) {
        for (double const step : k_slow_and_fast) {
            SCOPED_TRACE(::testing::Message()
                         << "rounded " << (edge == ArcEdge::k_rounded) << " step " << step);
            StructurePrimitive const pipe = openPipeAt(5000.0, std::numbers::pi, edge);
            GameMap const map = flatMapWith({pipe});
            AgentGrapple g = fixedRope();
            RopeUpdate const result = walkOwner(
                &g, way, step, far, map,
                [&](Vec3<Length> const& owner) { ASSERT_FALSE(ropeMeets(g, owner, far, pipe)); });
            EXPECT_EQ(result,
                      edge == ArcEdge::k_straight ? RopeUpdate::k_snapped : RopeUpdate::k_intact);
            EXPECT_EQ(bendsOfKind(g, RopePivotKind::k_edge), 1) << "it had passed the outer edge";
        }
    }
}

// Whether the rope then keeps to a curved pipe is not promised.
TEST(UpdateRopePivotsTest, ARopeRoundACurvedHalfPipeBends) {
    StructurePrimitive pipe = openPipeAt(5000.0, std::numbers::pi, ArcEdge::k_rounded);
    pipe.kind = StructureKind::k_bend;
    pipe.length_mm = 0.0;
    pipe.bend_radius_mm = 12'000.0;
    pipe.center_x_mm = -pipe.bend_radius_mm;
    pipe.bend_rad = 1.0;
    pipe.yaw_rad = -0.5;
    GameMap const map = flatMapWith({pipe});
    for (double const step : k_slow_and_fast) {
        AgentGrapple g = fixedRope();
        bool bent = false;
        static_cast<void>(
            walkOwner(&g, k_up_and_in, step, mmVec(-6000.0, 0.0, 1500.0), map,
                      [&](Vec3<Length> const&) { bent = bent || g.pivot_count > 0; }));
        EXPECT_TRUE(bent) << step;
    }
}

TEST(UpdateRopePivotsTest, ALegFromInsideAPipeThroughItsWallFarFromEveryRimSnaps) {
    StructurePrimitive pipe = ringAt(5000.0, 3000.0);
    pipe.length_mm = 20'000.0;
    GameMap const map = flatMapWith({pipe});
    AgentGrapple g = fixedRope();
    EXPECT_EQ(update(&g, mmVec(0.0, 0.0, 3000.0), mmVec(5000.0, 0.0, 3000.0), map),
              RopeUpdate::k_snapped);
    EXPECT_EQ(g.pivot_count, 0);
}

// The owner passes the end of the edge the rope bends over until the leg from there meets a solid:
// another edge takes the bend's place in that tick.
TEST(UpdateRopePivotsTest, AnEdgeTheRopeHasPassedTheEndOfIsReplacedByTheNextOneWithoutASnap) {
    struct Setup {
        std::vector<StructurePrimitive> blocks;
        Vec3<double> far;
        Vec3<double> from;
        Vec3<double> to;
        int steps;
    };
    // Round the corner of one box, and from one of two flush boxes to the other.
    std::vector<Setup> const setups = {{{boxAt(0.0, -500.0, 5000.0, 500.0, 500.0, 1500.0)},
                                        {-500.0, -2500.0, 3000.0},
                                        {-2500.0, 3500.0, 5000.0},
                                        {5000.0, 3500.0, 5000.0},
                                        375},
                                       {{boxAt(0.0, -500.0, 5000.0, 1500.0, 500.0, 1000.0),
                                         boxAt(0.0, 500.0, 5000.0, 1500.0, 500.0, 1000.0)},
                                        {0.0, 6000.0, 4000.0},
                                        {2000.0, -1500.0, 4000.0},
                                        {-1000.0, -5000.0, 7000.0},
                                        275}};
    for (Setup const& setup : setups) {
        SCOPED_TRACE(::testing::Message() << setup.blocks.size() << " blocks");
        GameMap const map = flatMapWith(setup.blocks);
        Vec3<Length> const far = lengthsOf(setup.far);
        AgentGrapple g = fixedRope();
        int replaced = 0;
        for (int k = 0; k <= setup.steps && replaced == 0; ++k) {
            SCOPED_TRACE(::testing::Message() << "step " << k);
            auto const owner_at = [&](int step) {
                Vec3<double> const p = setup.from + (setup.to - setup.from) *
                                                        (static_cast<double>(step) / setup.steps);
                return mmVec(std::round(p.x), std::round(p.y), std::round(p.z));
            };
            Vec3<Length> const owner = owner_at(k);
            AgentGrapple const before = g;
            ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
            for (StructurePrimitive const& block : map.structures) {
                EXPECT_FALSE(ropeMeets(g, owner, far, block));
            }
            if (before.pivot_count == 0) continue;
            ASSERT_EQ(g.pivot_count, 1);
            ASSERT_EQ(g.pivots[0].kind, RopePivotKind::k_edge);
            if (g.pivots[0].structure == before.pivots[0].structure &&
                g.pivots[0].feature == before.pivots[0].feature) {
                continue;
            }
            ++replaced;
            Vec3<Length> const last = owner_at(k - 1);
            EXPECT_NEAR(ropeLengthMm(g, owner, far, map), ropeLengthMm(before, last, far, map),
                        magnitude(mmDoubles(owner - last)) + 1.0)
                << "the rope does not jump";
        }
        EXPECT_EQ(replaced, 1);
    }
}

TEST(UpdateRopePivotsTest, ABendOnTheEdgeOfFlushBlocksWaitsAtTheirJointWhileItsLegsAreClear) {
    GameMap const map = flatMapWith({boxAt(5000.0, -1500.0, 1000.0, 1000.0, 1500.0, 1000.0),
                                     boxAt(5000.0, 1500.0, 1000.0, 1000.0, 1500.0, 1000.0)});
    Vec3<Length> const far = mmVec(9000.0, 0.0, 2800.0);
    AgentGrapple g = fixedRope();
    RopeUpdate const result = walkOwner(&g, {{3000.0, -1500.0, 500.0}, {3000.0, 1500.0, 500.0}},
                                        20.0, far, map, [&](Vec3<Length> const& owner) {
                                            ASSERT_EQ(g.pivot_count, 1);
                                            EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_edge);
                                            EXPECT_EQ(g.pivots[0].structure, 0);
                                            for (StructurePrimitive const& block : map.structures) {
                                                EXPECT_FALSE(ropeMeets(g, owner, far, block))
                                                    << owner.y;
                                            }
                                        });
    EXPECT_EQ(result, RopeUpdate::k_intact);
    EXPECT_NEAR(pointMm(g.pivots[0].owner_point).y, 0.0, 1.0) << "at the joint";
}

namespace {

// A tower floating 2 m up and 4 m tall, so that both its flat ends can be hooked.
struct FloatingTower {
    double bottom_radius;
    double top_radius;
    static constexpr double k_bottom = 2000.0;
    static constexpr double k_top = 6000.0;

    StructurePrimitive solid() const {
        StructurePrimitive p = floatingPoleAt(0.0, 0.0, k_bottom, k_top, bottom_radius);
        p.top_radius_mm = top_radius;
        return p;
    }
    double widest() const { return std::max(bottom_radius, top_radius); }
    // A hook on the top (or the bottom) face, half way out toward `angle`.
    Vec3<Length> hookOn(bool top, double angle) const {
        double const r = 0.5 * (top ? top_radius : bottom_radius);
        return mmVec(r * std::cos(angle), r * std::sin(angle),
                     top ? k_top + hookRadiusMm() : k_bottom - hookRadiusMm());
    }
    // `depth` past the hooked face's plane, on the tower's side of it.
    static double heightPast(bool top, double depth) {
        return top ? k_top - depth : k_bottom + depth;
    }
};

// Straight, narrowing and widening upward.
constexpr std::array<FloatingTower, 3> k_floating_towers = {
    {{.bottom_radius = 800.0, .top_radius = 800.0},
     {.bottom_radius = 1000.0, .top_radius = 700.0},
     {.bottom_radius = 700.0, .top_radius = 1000.0}}};

}  // namespace

TEST(UpdateRopePivotsTest, AHookOnATowersFlatEndKeepsTheRopeOfAnOwnerPassingTheRim) {
    for (FloatingTower const& tower : k_floating_towers) {
        GameMap const map = flatMapWith({tower.solid()});
        double const x = tower.widest() + 700.0;
        for (bool const top : {true, false}) {
            for (double const angle : {0.3, 2.0, 3.0}) {
                // 5 and 30 m/s.
                for (double const step : {50.0, 300.0}) {
                    SCOPED_TRACE(::testing::Message()
                                 << "bottom radius " << tower.bottom_radius << " top " << top
                                 << " hook at " << angle << " step " << step);
                    Vec3<Length> const far = tower.hookOn(top, angle);
                    AgentGrapple g = ropeHookedTo(0);
                    std::optional<Vec3<Length>> before;
                    double length = 0.0;
                    RopeUpdate const result = walkOwner(
                        &g,
                        {{x, 0.0, FloatingTower::heightPast(top, -1500.0)},
                         {x, 0.0, FloatingTower::heightPast(top, 1500.0)}},
                        step, far, map, [&](Vec3<Length> const& owner) {
                            double const now = ropeLengthMm(g, owner, far, map);
                            if (before.has_value()) {
                                double const moved = magnitude(mmDoubles(owner - *before));
                                EXPECT_LE(now, length + moved + 1.0) << owner.z;
                            }
                            before = owner;
                            length = now;
                        });
                    EXPECT_EQ(result, RopeUpdate::k_intact);
                    EXPECT_GE(g.pivot_count, 1);
                }
            }
        }
    }
}

TEST(UpdateRopePivotsTest, TheFirstBendAtATowersFlatEndLeavesBothLegsOutOfTheTower) {
    for (FloatingTower const& tower : k_floating_towers) {
        GameMap const map = flatMapWith({tower.solid()});
        for (bool const top : {true, false}) {
            Vec3<Length> const far = tower.hookOn(top, 0.0);
            for (double const away : {300.0, 2000.0}) {
                for (double const depth : {200.0, 800.0, 2000.0}) {
                    for (double angle = std::numbers::pi / 2.0; angle <= 1.5 * std::numbers::pi;
                         angle += 0.1) {
                        SCOPED_TRACE(::testing::Message()
                                     << "bottom radius " << tower.bottom_radius << " top " << top
                                     << " owner " << away << " away, " << depth << " past, at "
                                     << angle);
                        double const rho = tower.widest() + away;
                        Vec3<Length> const owner =
                            mmVec(rho * std::cos(angle), rho * std::sin(angle),
                                  FloatingTower::heightPast(top, depth));
                        AgentGrapple g = ropeHookedTo(0);
                        ASSERT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
                        ASSERT_EQ(g.pivot_count, 1);
                        EXPECT_FALSE(ropeMeets(g, owner, far, tower.solid()));
                    }
                }
            }
        }
    }
}

// --- applyGrappleTethers: a rope that jumps snaps ---

namespace {

// An owner at rest with a stretched, straight rope of 8 m along +x whose stored bends know nothing
// of a corner that pushes it `aside_mm` sideways in its middle.
struct PushedRope {
    WorldState world;
    GameMap map;

    explicit PushedRope(double aside_mm) {
        PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
        double const z = capsuleCenter(owner).z.numerical_value_in(mm);
        owner.live.grapple = fixedRope();
        owner.live.grapple.attach_length_mm = 5000;
        owner.live.grapple.anchor = pointAt(8000.0, 0.0, z);
        world.agents = {owner};
        map = flatMapWith({testing::cornerPointing({4000.0, aside_mm, z}, {0.0, 1.0, 0.0})});
    }
    // How much longer than the straight rope the bent one is.
    double detourMm() const {
        AgentGrapple g = world.agents[0].live.grapple;
        Vec3<Length> const owner = capsuleCenter(world.agents[0]);
        Vec3<Length> const far = lengthsOf(pointMm(g.anchor));
        double const straight = ropeLengthMm(g, owner, far, map);
        EXPECT_EQ(update(&g, owner, far, map), RopeUpdate::k_intact);
        EXPECT_EQ(g.pivot_count, 1);
        return ropeLengthMm(g, owner, far, map) - straight;
    }
};

}  // namespace

TEST(ApplyGrappleTethersTest, ARopeThatJumpsLongerThanItsEndsMovedIsClearedWithoutAPull) {
    PushedRope scene(1500.0);
    ASSERT_GT(scene.detourMm(), k_jump_slack_mm + 50.0);
    applyGrappleTethers(&scene.world, scene.map, scene.map.structures, k_dt);
    expectRopeCleared(scene.world.agents[0]);
    EXPECT_QUANTITY_EQ(0 * mm / s, scene.world.agents[0].live.body.velocity.x);
    EXPECT_QUANTITY_EQ(0 * mm / s, scene.world.agents[0].live.body.velocity.y);
    EXPECT_QUANTITY_EQ(0 * mm / s, scene.world.agents[0].live.body.velocity.z);
}

TEST(ApplyGrappleTethersTest, ARopeWithADetourUnderTheSlackStaysAndPulls) {
    PushedRope scene(500.0);
    double const detour = scene.detourMm();
    ASSERT_GT(detour, 1.0);
    ASSERT_LT(detour, k_jump_slack_mm - 50.0);
    applyGrappleTethers(&scene.world, scene.map, scene.map.structures, k_dt);
    EXPECT_EQ(scene.world.agents[0].live.grapple.phase, GrapplePhase::k_attached);
    EXPECT_EQ(scene.world.agents[0].live.grapple.pivot_count, 1);
    EXPECT_GT(scene.world.agents[0].live.body.velocity.x, 0 * mm / s);
}

TEST(ApplyGrappleTethersTest, EndsPartingAtSixtyMetresPerSecondOnAClearLineKeepTheRope) {
    GameMap const map = bigFlatMap();
    std::int64_t const step_mm = 60'000 * k_physics_tick_ns / 1'000'000'000;
    for (bool const target_moves : {false, true}) {
        SCOPED_TRACE(target_moves);
        WorldState world;
        PlayerState owner = agentAt(1, 0.0, 0.0, 0.0);
        PlayerState const target = agentAt(2, 6000.0, 0.0, 0.0);
        owner.live.grapple.phase = GrapplePhase::k_attached;
        owner.live.grapple.target = GrappleTargetKind::k_agent;
        owner.live.grapple.target_id = 2;
        owner.live.grapple.attach_length_mm = 6000;
        owner.live.grapple.anchor =
            pointAt(6000.0, 0.0, capsuleCenter(target).z.numerical_value_in(mm));
        world.agents = {owner, target};
        for (int tick = 0; tick < 10; ++tick) {
            AgentBody& body = world.agents[target_moves ? 1 : 0].live.body;
            body.prev_position = body.position;
            body.position.x = body.position.x + (target_moves ? step_mm : -step_mm) * mm;
            applyGrappleTethers(&world, map, map.structures, k_dt);
            ASSERT_EQ(world.agents[0].live.grapple.phase, GrapplePhase::k_attached) << tick;
            body.prev_position = body.position;
        }
    }
}

// --- stepWorld: the view does not move the rope ---

namespace {

// A light agent 5 mm beside a long wall, hooked to a block 40 m ahead; with `bent`, a corner on the
// other side pushes the rope aside half way.
struct BesideAWall {
    GameMap map;
    WorldState world;
    double wall_face_mm = 0.0;

    explicit BesideAWall(bool bent) {
        PlayerState owner = makeGrapplerAt(1, 0.0, 0.0, 0.0);
        wall_face_mm = suit::describe(owner.spawn.suit_type).radius.numerical_value_in(mm) + 5.0;
        double const z = capsuleCenter(owner).z.numerical_value_in(mm);
        std::vector<StructurePrimitive> solids = {
            boxAt(0.0, wall_face_mm + 500.0, 5000.0, 30'000.0, 500.0, 5000.0),
            boxAt(40'500.0, 0.0, 5000.0, 500.0, 300.0, 5000.0)};
        if (bent) solids.push_back(testing::cornerPointing({20'000.0, 100.0, z}, {0.0, 1.0, 0.0}));
        map = flatMapWith(std::move(solids));
        owner.live.grapple = ropeHookedTo(1);
        owner.live.grapple.attach_length_mm = 40'000;
        owner.live.grapple.anchor = pointAt(40'000.0 - hookRadiusMm(), 0.0, z);
        world.agents = {owner};
        world.rules.constraint = freeHeading();
    }
};

}  // namespace

TEST(StepWorldGrappleViewTest, TurningOnceRoundBesideAWallLeavesTheRopeAndThePullAsTheyAre) {
    for (bool const bent : {false, true}) {
        SCOPED_TRACE(bent ? "with a bend" : "straight");
        BesideAWall const scene(bent);
        WorldState still = scene.world;
        WorldState turning = scene.world;
        constexpr int k_ticks = 100;
        int muzzle_in_the_wall = 0;
        for (int t = 1; t <= k_ticks; ++t) {
            SCOPED_TRACE(t);
            WorldInput idle;
            idle.agent_inputs = {PlayerInputState{}};
            WorldInput turned = idle;
            PlayerInputState look;
            look.controls.view_yaw = static_cast<std::uint16_t>(65536 * t / k_ticks);
            turned.agent_inputs = {look};
            still = stepWorld(still, idle, scene.map);
            turning = stepWorld(turning, turned, scene.map);
            PlayerState const& a = still.agents[0];
            PlayerState const& b = turning.agents[0];
            ASSERT_EQ(a.live.grapple.phase, GrapplePhase::k_attached);
            ASSERT_EQ(b.live.grapple.phase, GrapplePhase::k_attached);
            EXPECT_EQ(a.live.grapple.pivot_count, bent ? 1 : 0);
            EXPECT_EQ(a.live.grapple.pivot_count, b.live.grapple.pivot_count);
            EXPECT_EQ(a.live.grapple.pivots, b.live.grapple.pivots);
            EXPECT_EQ(a.live.grapple.attach_length_mm, b.live.grapple.attach_length_mm);
            EXPECT_QUANTITY_EQ(a.live.body.velocity.x, b.live.body.velocity.x);
            EXPECT_QUANTITY_EQ(a.live.body.velocity.y, b.live.body.velocity.y);
            EXPECT_QUANTITY_EQ(a.live.body.velocity.z, b.live.body.velocity.z);
            Vec3<Length> const anchor = lengthsOf(pointMm(a.live.grapple.anchor));
            EXPECT_DOUBLE_EQ(ropeLengthMm(a.live.grapple, ropeOwnerEnd(a), anchor, scene.map),
                             ropeLengthMm(b.live.grapple, ropeOwnerEnd(b), anchor, scene.map));
            double const muzzle_y = grappleOwnerEnd(b, std::nullopt).y.numerical_value_in(mm);
            if (muzzle_y > scene.wall_face_mm) ++muzzle_in_the_wall;
        }
        EXPECT_GT(still.agents[0].live.body.velocity.x, 0 * mm / s) << "the rope pulls";
        EXPECT_GT(muzzle_in_the_wall, 0) << "the turn carries the launcher into the wall";
    }
}

// --- the hook's flight range ---

TEST(StepWorldGrappleRangeTest, TheHookTurnsBackInTheFirstTickPastTheRangeFromTheMuzzle) {
    GameMap const map = bigFlatMap();
    double const range = grappleRow().range.numerical_value_in(mm);
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(static_cast<int>(suit));
        WorldState world;
        world.agents = {makeGrapplerAt(1, 0.0, 0.0, 0.0, suit)};
        world.rules.constraint = freeHeading();
        PlayerInputState held = aimAt(30'000.0, 0.0, 30'000.0);
        held.intents.throw_held = true;
        WorldInput held_msg;
        held_msg.agent_inputs = {held};
        for (std::int64_t t = 0; t < grappleSpinupTicks(); ++t) {
            world = stepWorld(world, held_msg, map);
        }
        WorldInput released_msg;
        released_msg.agent_inputs = {aimAt(30'000.0, 0.0, 30'000.0)};
        int flown = 0;
        for (int t = 0; t < 500; ++t) {
            NanosecondI64 const flight_left = world.agents[0].live.grapple.remaining_ns;
            world = stepWorld(world, released_msg, map);
            PlayerState const& p = world.agents[0];
            double const distance = magnitude(pointMm(p.live.grapple.anchor) -
                                              mmDoubles(grappleOwnerEnd(p, std::nullopt)));
            if (p.live.grapple.phase != GrapplePhase::k_flying) {
                EXPECT_EQ(p.live.grapple.phase, GrapplePhase::k_retracting);
                EXPECT_GT(flight_left, 2 * k_tick) << "the range ends the flight, not its time";
                EXPECT_GT(distance, range);
                break;
            }
            ++flown;
            ASSERT_LE(distance, range) << "tick " << t;
        }
        EXPECT_GT(flown, 10);
        EXPECT_NE(world.agents[0].live.grapple.phase, GrapplePhase::k_flying);
    }
}

// --- launcherGrapple and the cuts of the drawn rope ---

namespace {

// A damaging round thin enough to pass one of two ropes a hand's width apart.
constexpr weapon::WeaponType k_thin_round = weapon::WeaponType::k_impaler_m;
static_assert(weapon::payload(k_thin_round) == weapon::PayloadType::k_kinetic);

// An owner whose launcher stands to one side of its capsule centre, with a hook out to 8 m at right
// angles to that side, and an upright corner 2 m along between the two straight lines to the hook.
struct LauncherScene {
    PlayerState owner;
    GameMap map;
    Vec3<Length> launcher;
    Vec3<Length> anchor;
    Vec3<double> side;
    double between_mm = 0.0;

    // `blocks_launcher`: the corner stands in the launcher's line and clears the centre's; else the
    // other way round. The stored bends are those of the centre's rope.
    explicit LauncherScene(bool blocks_launcher, GrapplePhase phase = GrapplePhase::k_attached) {
        owner = makeGrapplerAt(1, 0.0, 0.0, 0.0);
        Vec3<double> const centre = mmDoubles(capsuleCenter(owner));
        launcher = grappleOwnerEnd(owner, std::nullopt);
        Vec3<double> const off = mmDoubles(launcher) - centre;
        side = normalized(Vec3<double>{off.x, off.y, 0.0});
        between_mm = std::hypot(off.x, off.y) * 0.75;
        EXPECT_GT(between_mm, 150.0) << "the two lines are too close to stand a corner between";
        Vec3<double> const ahead = cross(Vec3<double>{0.0, 0.0, 1.0}, side);
        Vec3<double> const hook = centre + ahead * 8000.0;
        Vec3<double> const corner = centre + ahead * 2000.0 + side * (0.5 * between_mm);
        map = flatMapWith({testing::cornerPointing(corner, side * (blocks_launcher ? -1.0 : 1.0))});
        owner.live.grapple = fixedRope();
        owner.live.grapple.anchor = pointAt(hook.x, hook.y, hook.z);
        owner.live.grapple.attach_length_mm = 8000;
        anchor = lengthsOf(pointMm(owner.live.grapple.anchor));
        EXPECT_EQ(update(&owner.live.grapple, capsuleCenter(owner), anchor, map),
                  RopeUpdate::k_intact);
        owner.live.grapple.phase = phase;
    }

    // A world of this owner and a round of `shooter` that falls 1 m through `at` this tick.
    WorldState worldWithRoundThrough(Vec3<double> const& at) const {
        WorldState world;
        world.rules.constraint = freeHeading();
        world.tick = tickFromNanos(5'000'000'000);
        world.agents = {owner};
        ProjectileState round;
        round.spawn.weapon = k_thin_round;
        round.spawn.owner = 2;
        round.live.prev_position = pointAt(at.x, at.y, at.z + 500.0);
        round.live.position = pointAt(at.x, at.y, at.z - 500.0);
        world.projectiles = {round};
        return world;
    }
};

void expectSameGrapple(AgentGrapple const& a, AgentGrapple const& b) {
    EXPECT_EQ(a.phase, b.phase);
    EXPECT_EQ(a.target, b.target);
    EXPECT_EQ(a.target_id, b.target_id);
    EXPECT_EQ(a.attach_length_mm, b.attach_length_mm);
    EXPECT_EQ(pointMm(a.anchor).x, pointMm(b.anchor).x);
    EXPECT_EQ(pointMm(a.anchor).y, pointMm(b.anchor).y);
    EXPECT_EQ(pointMm(a.anchor).z, pointMm(b.anchor).z);
    EXPECT_QUANTITY_EQ(a.hook_velocity.x, b.hook_velocity.x);
    EXPECT_QUANTITY_EQ(a.hook_velocity.y, b.hook_velocity.y);
    EXPECT_QUANTITY_EQ(a.hook_velocity.z, b.hook_velocity.z);
    EXPECT_EQ(a.remaining_ns, b.remaining_ns);
    EXPECT_EQ(a.pivot_count, b.pivot_count);
    EXPECT_EQ(a.pivots, b.pivots);
}

}  // namespace

TEST(LauncherGrappleTest, ABendThatDoesNotHoldFromTheLauncherIsGone) {
    for (GrapplePhase const phase : {GrapplePhase::k_attached, GrapplePhase::k_flying}) {
        LauncherScene const scene(false, phase);
        ASSERT_EQ(scene.owner.live.grapple.pivot_count, 1);
        AgentGrapple const drawn = launcherGrapple(scene.owner, std::nullopt, scene.map);
        EXPECT_EQ(drawn.pivot_count, 0);
        AgentGrapple rest = drawn;
        rest.pivots = scene.owner.live.grapple.pivots;
        rest.pivot_count = scene.owner.live.grapple.pivot_count;
        expectSameGrapple(rest, scene.owner.live.grapple);
    }
}

TEST(LauncherGrappleTest, ABendOnlyTheLauncherNeedsIsAddedAndItsLegsAreClear) {
    LauncherScene const scene(true);
    ASSERT_EQ(scene.owner.live.grapple.pivot_count, 0);
    AgentGrapple const drawn = launcherGrapple(scene.owner, std::nullopt, scene.map);
    ASSERT_EQ(drawn.pivot_count, 1);
    EXPECT_EQ(drawn.pivots[0].kind, RopePivotKind::k_edge);
    EXPECT_FALSE(ropeMeets(drawn, scene.launcher, scene.anchor, scene.map.structures[0]));
}

TEST(LauncherGrappleTest, AnIdleOrRetractingHookKeepsItsStoredGrapple) {
    for (GrapplePhase const phase : {GrapplePhase::k_idle, GrapplePhase::k_retracting}) {
        LauncherScene const scene(false, phase);
        ASSERT_EQ(scene.owner.live.grapple.pivot_count, 1);
        expectSameGrapple(launcherGrapple(scene.owner, std::nullopt, scene.map),
                          scene.owner.live.grapple);
    }
}

TEST(LauncherGrappleTest, WhenTheUpdateSnapsItIsTheStoredGrapple) {
    LauncherScene scene(false);
    scene.owner.live.grapple.pivots[0].structure = 7;
    AgentGrapple probe = scene.owner.live.grapple;
    ASSERT_EQ(update(&probe, scene.launcher, scene.anchor, scene.map), RopeUpdate::k_snapped);
    expectSameGrapple(launcherGrapple(scene.owner, std::nullopt, scene.map),
                      scene.owner.live.grapple);
}

// A block behind the launcher, out of the rope's way: inside it or within a rope radius of it the
// stored bends stand, farther off those of the update.
TEST(LauncherGrappleTest, ALauncherInOrTouchingAStructureKeepsTheStoredBends) {
    for (bool const blocks_launcher : {true, false}) {
        for (double const gap : {-100.0, 10.0, 20.0}) {
            SCOPED_TRACE(::testing::Message()
                         << "corner before the launcher " << blocks_launcher << " gap " << gap);
            LauncherScene scene(blocks_launcher);
            Vec3<double> const ahead = cross(Vec3<double>{0.0, 0.0, 1.0}, scene.side);
            double const half = 500.0;
            Vec3<double> const behind = mmDoubles(scene.launcher) - ahead * (half + gap);
            StructurePrimitive block = boxAt(behind.x, behind.y, behind.z, half, half, half);
            block.yaw_rad = std::atan2(ahead.y, ahead.x);
            scene.map.structures.push_back(block);
            AgentGrapple const& stored = scene.owner.live.grapple;
            AgentGrapple updated = stored;
            RopeUpdate const result = update(&updated, scene.launcher, scene.anchor, scene.map);
            if (gap > 0.0) {
                ASSERT_EQ(result, RopeUpdate::k_intact) << "test setup";
                ASSERT_NE(updated.pivot_count, stored.pivot_count) << "test setup";
            }
            AgentGrapple const drawn = launcherGrapple(scene.owner, std::nullopt, scene.map);
            if (gap < grappleRow().rope_radius.numerical_value_in(mm)) {
                expectSameGrapple(drawn, stored);
            } else {
                expectSameGrapple(drawn, updated);
            }
        }
    }
}

// The owner sinks beside a three-quarter pipe, hooked inside it over its lip, looking all ways:
// where the bulging shell stands between its launcher and the lip but not between its centre and
// the lip.
TEST(LauncherGrappleTest, APipesShellBetweenTheLauncherAndTheLipAddsABendRoundIt) {
    StructurePrimitive const pipe = openPipeAt(6000.0, 1.5 * std::numbers::pi, ArcEdge::k_rounded);
    GameMap const map = flatMapWith({pipe});
    Vec3<Length> const far = hookInside(pipe, -std::numbers::pi / 3.0);
    PlayerState owner = makeGrapplerAt(1, 0.0, 0.0, 0.0);
    owner.live.grapple = ropeHookedTo(0);
    Vec3<double> const far_mm = mmDoubles(far);
    owner.live.grapple.anchor = pointAt(far_mm.x, far_mm.y, far_mm.z);
    Vec3<Length> const anchor = lengthsOf(pointMm(owner.live.grapple.anchor));
    double const half_height = mmDoubles(capsuleCenter(owner)).z;
    int added = 0;
    RopeUpdate const result = walkOwner(
        &owner.live.grapple, {{0.0, 0.0, 9500.0}, {4500.0, 0.0, 9500.0}, {4500.0, 0.0, 5000.0}},
        20.0, anchor, map, [&](Vec3<Length> const& centre) {
            Vec3<double> const at = mmDoubles(centre);
            owner.live.body.position = pointAt(at.x, at.y, at.z - half_height);
            AgentGrapple const& stored = owner.live.grapple;
            if (stored.pivot_count != 1 || stored.pivots[0].kind != RopePivotKind::k_edge) return;
            for (int n = 0; n < 16; ++n) {
                int const yaw = n / 2 * 8192;
                owner.live.look.view_yaw = static_cast<std::uint16_t>(yaw);
                owner.live.look.view_pitch = n % 2 == 0 ? 0 : -12'000;
                Vec3<Length> const launcher = grappleOwnerEnd(owner, std::nullopt);
                MovingBody const beside_the_launcher{
                    .bottom_mm = mmDoubles(launcher),
                    .motion_mm = {},
                    .radius_mm = grappleRow().rope_radius.numerical_value_in(mm) + 1.0};
                if (firstHit(pipe, beside_the_launcher).has_value() ||
                    !sweepMeets(pipe, mmDoubles(launcher), pointMm(stored.pivots[0].owner_point))) {
                    continue;
                }
                SCOPED_TRACE(::testing::Message() << "height " << at.z << " yaw " << yaw);
                ++added;
                AgentGrapple const drawn = launcherGrapple(owner, std::nullopt, map);
                ASSERT_EQ(drawn.pivot_count, 2);
                EXPECT_EQ(drawn.pivots[0].kind, RopePivotKind::k_round);
                EXPECT_EQ(drawn.pivots[1].kind, RopePivotKind::k_edge);
                EXPECT_FALSE(ropeMeets(drawn, launcher, anchor, pipe));
            }
        });
    EXPECT_EQ(result, RopeUpdate::k_intact);
    EXPECT_GT(added, 0);
}

TEST(CutRopesByDamageTest, ARoundThroughABendOnlyTheLaunchersRopeHasCuts) {
    LauncherScene const scene(true);
    AgentGrapple const drawn = launcherGrapple(scene.owner, std::nullopt, scene.map);
    ASSERT_EQ(drawn.pivot_count, 1);
    Vec3<double> const bend = pointMm(drawn.pivots[0].owner_point);
    double const clearance =
        bodyRadiusMm(k_thin_round) + grappleRow().rope_radius.numerical_value_in(mm);
    double const aside = dot(bend - mmDoubles(capsuleCenter(scene.owner)), scene.side);
    ASSERT_GT(aside, clearance) << "the round is clear of the centre's rope";
    ASSERT_GT(scene.between_mm - aside, clearance) << "and of the launcher's unbent one";

    WorldState world = scene.worldWithRoundThrough(bend);
    cutRopesByDamage(&world, scene.map);
    expectRopeCleared(world.agents[0]);
}

TEST(CutRopesByDamageTest, ARoundWhereOnlyTheCentresRopeRunsKeepsItAndItsStoredBends) {
    LauncherScene const scene(true);
    AgentGrapple const drawn = launcherGrapple(scene.owner, std::nullopt, scene.map);
    ASSERT_EQ(drawn.pivot_count, 1);
    Vec3<double> const bend = pointMm(drawn.pivots[0].owner_point);
    Vec3<double> const centre = mmDoubles(capsuleCenter(scene.owner));
    double const aside = dot(bend - centre, scene.side);

    WorldState world = scene.worldWithRoundThrough(bend - scene.side * aside);
    cutRopesByDamage(&world, scene.map);
    expectSameGrapple(world.agents[0].live.grapple, scene.owner.live.grapple);
}

}  // namespace unbound
