/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A rope on a deployable (GrappleTargetKind::k_deployable): what the hook stores on attach, the far
// end and its detach rules in applyGrappleTethers, carryRopeAnchors, and the whole of it through
// stepWorld. Neither the length of a fall nor the strength of the pull is asserted.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/grapple_step.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/agent_fixtures.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/structure_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/rope.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr SecondF64 k_dt = k_physics_tick;
constexpr std::uint64_t k_owner = 1;
constexpr std::uint64_t k_shooter = 2;

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return {x_mm * mm, y_mm * mm, z_mm * mm};
}

Vec3<ExactSpeed> mmPerS(std::int64_t x, std::int64_t y, std::int64_t z) {
    return {x * mm / s, y * mm / s, z * mm / s};
}

void expectSamePoint(Vec3Point<ExactLength> const& want, Vec3Point<ExactLength> const& got) {
    EXPECT_QUANTITY_EQ(want.x, got.x);
    EXPECT_QUANTITY_EQ(want.y, got.y);
    EXPECT_QUANTITY_EQ(want.z, got.z);
}

void expectSameVec(Vec3<ExactSpeed> const& want, Vec3<ExactSpeed> const& got) {
    EXPECT_QUANTITY_EQ(want.x, got.x);
    EXPECT_QUANTITY_EQ(want.y, got.y);
    EXPECT_QUANTITY_EQ(want.z, got.z);
}

void expectSameVec(Vec3<ExactLength> const& want, Vec3<ExactLength> const& got) {
    EXPECT_QUANTITY_EQ(want.x, got.x);
    EXPECT_QUANTITY_EQ(want.y, got.y);
    EXPECT_QUANTITY_EQ(want.z, got.z);
}

PlayerState agentAt(std::uint64_t id, Vec3Point<ExactLength> feet) {
    PlayerState p = freshAgent();
    p.spawn.agent_id = id;
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.grounded = feet.z == 0 * mm;
    p.live.arm.item = ArmItem::k_grapple;
    return p;
}

// A deployable of `kind` at rest; a box is a 1 m cube.
DeployableState deployableAt(std::uint64_t id, Vec3Point<ExactLength> center,
                             DeployableKind kind = DeployableKind::k_box) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.kind = kind;
    d.spawn.half_extents = kind == DeployableKind::k_box
                               ? Vec3<ExactLength>{500 * mm, 500 * mm, 500 * mm}
                               : deployableHalfExtents(kind);
    d.spawn.hitpoints_max = kind == DeployableKind::k_mine ? k_mine_hitpoints : 500;
    d.live.hitpoints = d.spawn.hitpoints_max;
    d.live.center = center;
    if (kind == DeployableKind::k_mine) d.live.mine_arm_remaining_ns = k_mine_arm_delay_ns;
    return d;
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

ExactLength hookRadius() {
    return exactLengthFromMm(static_cast<std::int64_t>(
        weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm)));
}

NanosecondI64 armFloor() { return weapon::describe(weapon::WeaponType::k_grapple).cooldown; }

DeployableState const* find(WorldState const& w, std::uint64_t id) {
    for (DeployableState const& d : w.deployables) {
        if (d.spawn.id == id) return &d;
    }
    return nullptr;
}

// The agent's hook in flight at `from` with `velocity`.
void throwHook(PlayerState* p, Vec3Point<ExactLength> from, Vec3<ExactSpeed> velocity) {
    AgentGrapple& g = p->live.grapple;
    g = AgentGrapple{};
    g.phase = GrapplePhase::k_flying;
    g.anchor = from;
    g.hook_velocity = velocity;
    g.remaining_ns = weapon::describe(weapon::WeaponType::k_grapple).lifetime;
}

AgentGrapple ropeOn(GrappleTargetKind target, std::uint64_t target_id,
                    Vec3Point<ExactLength> anchor, std::int32_t attach_length_mm) {
    AgentGrapple g;
    g.phase = GrapplePhase::k_attached;
    g.target = target;
    g.target_id = target_id;
    g.anchor = anchor;
    g.attach_length_mm = attach_length_mm;
    return g;
}

void expectIdle(AgentGrapple const& g) {
    EXPECT_EQ(g.phase, GrapplePhase::k_idle);
    EXPECT_EQ(g.target, GrappleTargetKind::k_none);
    EXPECT_EQ(g.target_id, 0u);
    EXPECT_EQ(g.attach_length_mm, 0);
    EXPECT_EQ(g.pivot_count, 0);
    expectSameVec(mmPerS(0, 0, 0), g.hook_velocity);
}

void tether(WorldState* w, GameMap const& map) {
    std::vector<StructurePrimitive> const solids = deployableSolids(w->deployables);
    applyGrappleTethers(w, map, SolidSet{map, solids}, k_dt);
}

// --- advanceGrappleHook ---

// One map box and two deployables side by side along y, the hook just in front of `hook_y_mm`.
struct ThreeTargets {
    GameMap map = wideFlatFloor();
    WorldState world;

    explicit ThreeTargets(std::int64_t hook_y_mm) {
        map.structures = {boxAt(6000.0, -3000.0, 1000.0, 500.0, 500.0, 1000.0)};
        world.agents = {agentAt(k_owner, pointAt(0, 0, 0))};
        throwHook(&world.agents[0], pointAt(5000, hook_y_mm, 1000), mmPerS(100'000, 0, 0));
        world.deployables = {deployableAt(41, pointAt(6000, 0, 1000)),
                             deployableAt(17, pointAt(6000, 3000, 1000))};
    }
    GrappleFlightOutcome advance() {
        std::vector<StructurePrimitive> const solids = deployableSolids(world.deployables);
        return advanceGrappleHook(&world, 0, map, SolidSet{map, solids});
    }
};

TEST(RopeDeployableAttachTest, AHookOnAMapStructureStoresKWorldWithItsIndex) {
    ThreeTargets scene(-3000);
    ASSERT_EQ(scene.advance(), GrappleFlightOutcome::k_attached);
    AgentGrapple const& g = scene.world.agents[0].live.grapple;
    EXPECT_EQ(g.target, GrappleTargetKind::k_world);
    EXPECT_EQ(g.target_id, 0u);
}

TEST(RopeDeployableAttachTest, AHookOnADeployableStoresThatDeployablesId) {
    for (auto const& [hook_y_mm, id] :
         {std::pair<std::int64_t, std::uint64_t>{0, 41}, {3000, 17}}) {
        SCOPED_TRACE(id);
        ThreeTargets scene(hook_y_mm);
        ASSERT_EQ(scene.advance(), GrappleFlightOutcome::k_attached);
        AgentGrapple const& g = scene.world.agents[0].live.grapple;
        EXPECT_EQ(g.phase, GrapplePhase::k_attached);
        EXPECT_EQ(g.target, GrappleTargetKind::k_deployable);
        EXPECT_EQ(g.target_id, id);
        EXPECT_GT(g.attach_length_mm, 0);
    }
}

// --- applyGrappleTethers: the far end on a deployable ---

// An owner at rest on a rope to the near face of deployable 7, 6 m away, attached at
// `attach_length_mm`: shorter than the rope is, so it is stretched.
WorldState ropedWorld(std::int32_t attach_length_mm = 5000) {
    WorldState w;
    PlayerState owner = agentAt(k_owner, pointAt(0, 0, 0));
    owner.live.grapple =
        ropeOn(GrappleTargetKind::k_deployable, 7, pointAt(6000, 0, 1000), attach_length_mm);
    owner.live.arm.cooldown_remaining = armFloor() / 4;
    owner.live.arm.charge_ns = 5'000'000 * ns;
    w.agents = {owner};
    w.deployables = {deployableAt(7, pointAt(6500 + toMillimeters(hookRadius()), 0, 1000))};
    return w;
}

void expectLetGoWithoutTouchingTheArm(WorldState const& before, WorldState const& after) {
    PlayerState const& was = before.agents[0];
    PlayerState const& is = after.agents[0];
    expectIdle(is.live.grapple);
    expectSamePoint(was.live.grapple.anchor, is.live.grapple.anchor);
    EXPECT_EQ(is.live.arm.cooldown_remaining, was.live.arm.cooldown_remaining);
    EXPECT_EQ(is.live.arm.charge_ns, was.live.arm.charge_ns);
    expectSameVec(was.live.body.velocity, is.live.body.velocity);
}

TEST(RopeDeployableTetherTest, WithItsDeployableGoneTheRopeLetsGoWithoutTheArmCooldown) {
    WorldState w = ropedWorld();
    w.deployables.clear();
    WorldState const before = w;
    tether(&w, wideFlatFloor());
    expectLetGoWithoutTouchingTheArm(before, w);
}

TEST(RopeDeployableTetherTest, WithItsDeployableAtZeroHitpointsTheRopeLetsGo) {
    WorldState w = ropedWorld();
    w.deployables[0].live.hitpoints = 0;
    WorldState const before = w;
    tether(&w, wideFlatFloor());
    expectLetGoWithoutTouchingTheArm(before, w);
}

TEST(RopeDeployableTetherTest, AnotherDeployableAtTheIndexOfTheLostOneDoesNotHoldTheRope) {
    WorldState w = ropedWorld();
    w.deployables[0].spawn.id = 8;
    WorldState const before = w;
    tether(&w, wideFlatFloor());
    expectLetGoWithoutTouchingTheArm(before, w);
}

TEST(RopeDeployableTetherTest, ADeployableAtRestPullsAsAWallAndIsUnchanged) {
    WorldState on_box = ropedWorld();
    DeployableState const box = on_box.deployables[0];
    tether(&on_box, wideFlatFloor());

    WorldState on_wall = ropedWorld();
    on_wall.deployables.clear();
    on_wall.agents[0].live.grapple.target = GrappleTargetKind::k_world;
    on_wall.agents[0].live.grapple.target_id = 0;
    GameMap map = wideFlatFloor();
    map.structures = {deployableSolid(box)};
    tether(&on_wall, map);

    PlayerState const& owner = on_box.agents[0];
    ASSERT_EQ(owner.live.grapple.phase, GrapplePhase::k_attached);
    EXPECT_GT(owner.live.body.velocity.x, 0 * mm / s);
    expectSameVec(on_wall.agents[0].live.body.velocity, owner.live.body.velocity);
    expectSamePoint(pointAt(6000, 0, 1000), owner.live.grapple.anchor);

    DeployableState const& after = on_box.deployables[0];
    expectSamePoint(box.live.center, after.live.center);
    EXPECT_EQ(after.live.hitpoints, box.live.hitpoints);
    EXPECT_FALSE(after.live.falling);
    expectSameVec(mmPerS(0, 0, 0), after.live.fall_velocity);
}

// Past the hard stop the owner takes over the speed at which the far end leaves: the rope sees the
// deployable's own velocity, and never changes it.
TEST(RopeDeployableTetherTest, AMovingDeployableActsAtItsOwnVelocityAndIsNotSlowed) {
    auto const pull = [](Vec3<ExactSpeed> fall_velocity) {
        WorldState w = ropedWorld(4000);
        EXPECT_LT(grappleMaxLength(4000.0 * mm), 5900.0 * mm) << "the rope is past its hard stop";
        w.deployables[0].live.falling = true;
        w.deployables[0].live.fall_velocity = fall_velocity;
        DeployableState const before = w.deployables[0];
        tether(&w, wideFlatFloor());
        EXPECT_EQ(w.agents[0].live.grapple.phase, GrapplePhase::k_attached);
        expectSamePoint(pointAt(6000, 0, 1000), w.agents[0].live.grapple.anchor);
        expectSameVec(fall_velocity, w.deployables[0].live.fall_velocity);
        expectSamePoint(before.live.center, w.deployables[0].live.center);
        EXPECT_TRUE(w.deployables[0].live.falling);
        return w.agents[0].live.body.velocity.x;
    };
    ExactSpeed const at_rest = pull(mmPerS(0, 0, 0));
    EXPECT_GT(at_rest, 0 * mm / s);
    EXPECT_GT(pull(mmPerS(10'000, 0, 0)), at_rest);
    EXPECT_LE(pull(mmPerS(-10'000, 0, 0)), at_rest);
}

// The accepted cut: a deployable is no wrap target, not even the one the rope hangs on
// (ISSUE 26-12-22-66).
TEST(RopeDeployableTetherTest, ARopeWhoseOwnBoxComesBetweenSnapsWithTheArmCooldown) {
    WorldState w = ropedWorld();
    w.deployables[0].live.center = pointAt(5500 - toMillimeters(hookRadius()), 0, 1000);
    tether(&w, wideFlatFloor());
    expectIdle(w.agents[0].live.grapple);
    EXPECT_GE(w.agents[0].live.arm.cooldown_remaining, armFloor());
    expectSameVec(mmPerS(0, 0, 0), w.agents[0].live.body.velocity);
}

// A wall corner reaching `aside_mm` into the middle of a straight 8 m rope to a deployable at rest
// pushes the rope aside: a small detour is a bend, one past the slack of 200 mm is a wrong edge.
TEST(RopeDeployableTetherTest, ARopeOnADeployableAtRestThatJumpsToAWrongEdgeIsStillCut) {
    for (bool const wrong_edge : {false, true}) {
        SCOPED_TRACE(wrong_edge);
        WorldState w;
        PlayerState owner = agentAt(k_owner, pointAt(0, 0, 0));
        Vec3<Length> const owner_end = ropeOwnerEnd(owner);
        std::int64_t const z = static_cast<std::int64_t>(owner_end.z.numerical_value_in(mm));
        owner.live.grapple = ropeOn(GrappleTargetKind::k_deployable, 7, pointAt(8000, 0, z), 5000);
        w.agents = {owner};
        w.deployables = {deployableAt(7, pointAt(8500 + toMillimeters(hookRadius()), 0, z))};
        GameMap map = wideFlatFloor();
        map.structures = {testing::cornerPointing(
            {4000.0, wrong_edge ? 1500.0 : 500.0, static_cast<double>(z)}, {0.0, 1.0, 0.0})};
        tether(&w, map);

        PlayerState const& after = w.agents[0];
        if (wrong_edge) {
            expectIdle(after.live.grapple);
            EXPECT_GE(after.live.arm.cooldown_remaining, armFloor());
            expectSameVec(mmPerS(0, 0, 0), after.live.body.velocity);
        } else {
            EXPECT_EQ(after.live.grapple.phase, GrapplePhase::k_attached);
            EXPECT_EQ(after.live.grapple.pivot_count, 1);
            EXPECT_GT(after.live.body.velocity.x, 0 * mm / s);
        }
    }
}

// --- carryRopeAnchors ---

// Ropes of agents 1 and 2 on deployable 7, of agent 3 on deployable 9.
WorldState threeRopes() {
    WorldState w;
    w.deployables = {deployableAt(7, pointAt(6000, 0, 5000)),
                     deployableAt(9, pointAt(9000, 0, 5000))};
    w.agents = {agentAt(1, pointAt(0, 0, 0)), agentAt(2, pointAt(0, 2000, 0)),
                agentAt(3, pointAt(0, 4000, 0))};
    w.agents[0].live.grapple =
        ropeOn(GrappleTargetKind::k_deployable, 7, pointAt(5450, 0, 5000), 8000);
    w.agents[1].live.grapple =
        ropeOn(GrappleTargetKind::k_deployable, 7, pointAt(6100, 200, 5550), 9000);
    w.agents[2].live.grapple =
        ropeOn(GrappleTargetKind::k_deployable, 9, pointAt(8450, 0, 5000), 10'000);
    return w;
}

TEST(CarryRopeAnchorsTest, EveryRopeOnAMovedDeployableMovesWithItAndTheOthersStay) {
    WorldState w = threeRopes();
    WorldState const before = w;
    Vec3<ExactLength> const way{30 * mm, -20 * mm, -410 * mm};
    w.deployables[0].live.center = w.deployables[0].live.center + way;
    WorldState const moved = w;
    carryRopeAnchors(&w, before.deployables);

    expectSamePoint(before.agents[0].live.grapple.anchor + way, w.agents[0].live.grapple.anchor);
    expectSamePoint(before.agents[1].live.grapple.anchor + way, w.agents[1].live.grapple.anchor);
    expectSamePoint(before.agents[2].live.grapple.anchor, w.agents[2].live.grapple.anchor);

    // Writes only the anchors and hook velocities.
    expectSamePoint(moved.deployables[0].live.center, w.deployables[0].live.center);
    for (std::size_t i = 0; i < w.agents.size(); ++i) {
        AgentGrapple const& was = before.agents[i].live.grapple;
        AgentGrapple const& is = w.agents[i].live.grapple;
        EXPECT_EQ(is.phase, was.phase);
        EXPECT_EQ(is.target, was.target);
        EXPECT_EQ(is.target_id, was.target_id);
        EXPECT_EQ(is.attach_length_mm, was.attach_length_mm);
        expectSamePoint(before.agents[i].live.body.position, w.agents[i].live.body.position);
        expectSameVec(before.agents[i].live.body.velocity, w.agents[i].live.body.velocity);
    }
}

TEST(CarryRopeAnchorsTest, TheHookVelocityIsTheWayOfTheTickAndZeroWhenTheDeployableStoodStill) {
    WorldState w = threeRopes();
    std::vector<DeployableState> before = w.deployables;
    w.deployables[0].live.center =
        w.deployables[0].live.center + Vec3<ExactLength>{30 * mm, -20 * mm, -410 * mm};
    carryRopeAnchors(&w, before);
    // 30, -20 and -410 mm in a tick of 10 ms.
    expectSameVec(mmPerS(3000, -2000, -41'000), w.agents[0].live.grapple.hook_velocity);
    expectSameVec(mmPerS(3000, -2000, -41'000), w.agents[1].live.grapple.hook_velocity);
    expectSameVec(mmPerS(0, 0, 0), w.agents[2].live.grapple.hook_velocity);

    before = w.deployables;
    carryRopeAnchors(&w, before);
    expectSameVec(mmPerS(0, 0, 0), w.agents[0].live.grapple.hook_velocity);
    expectSameVec(mmPerS(0, 0, 0), w.agents[1].live.grapple.hook_velocity);
}

TEST(CarryRopeAnchorsTest, ADeployableIsFoundByItsIdNotByItsPlaceInTheList) {
    WorldState w = threeRopes();
    std::vector<DeployableState> const before = {w.deployables[1], w.deployables[0]};
    Vec3Point<ExactLength> const anchor = w.agents[0].live.grapple.anchor;
    Vec3<ExactLength> const way{0 * mm, 0 * mm, -100 * mm};
    w.deployables[0].live.center = w.deployables[0].live.center + way;
    carryRopeAnchors(&w, before);
    expectSamePoint(anchor + way, w.agents[0].live.grapple.anchor);
}

TEST(CarryRopeAnchorsTest, ADeployableMissingBeforeOrAfterMovesNothing) {
    for (bool const missing_before : {false, true}) {
        SCOPED_TRACE(missing_before);
        WorldState w = threeRopes();
        std::vector<DeployableState> before = w.deployables;
        Vec3Point<ExactLength> const anchor = w.agents[0].live.grapple.anchor;
        w.deployables[0].live.center = pointAt(6000, 0, 4000);
        std::vector<DeployableState>& list = missing_before ? before : w.deployables;
        list.erase(list.begin());
        carryRopeAnchors(&w, before);
        expectSamePoint(anchor, w.agents[0].live.grapple.anchor);
        EXPECT_EQ(w.agents[0].live.grapple.phase, GrapplePhase::k_attached);
    }
}

TEST(CarryRopeAnchorsTest, ADestroyedDeployableStillCarriesItsRope) {
    WorldState w = threeRopes();
    std::vector<DeployableState> const before = w.deployables;
    Vec3Point<ExactLength> const anchor = w.agents[0].live.grapple.anchor;
    Vec3<ExactLength> const way{0 * mm, 0 * mm, -100 * mm};
    w.deployables[0].live.center = w.deployables[0].live.center + way;
    w.deployables[0].live.hitpoints = 0;
    carryRopeAnchors(&w, before);
    expectSamePoint(anchor + way, w.agents[0].live.grapple.anchor);
}

// Every other rope and hook stays, also with a `target_id` equal to the moved deployable's id.
TEST(CarryRopeAnchorsTest, OtherTargetsAndPhasesStayAsTheyAre) {
    struct Case {
        GrapplePhase phase;
        GrappleTargetKind target;
    };
    for (Case const c : {Case{GrapplePhase::k_attached, GrappleTargetKind::k_world},
                         Case{GrapplePhase::k_attached, GrappleTargetKind::k_agent},
                         Case{GrapplePhase::k_attached, GrappleTargetKind::k_flag},
                         Case{GrapplePhase::k_flying, GrappleTargetKind::k_none},
                         Case{GrapplePhase::k_retracting, GrappleTargetKind::k_none},
                         Case{GrapplePhase::k_idle, GrappleTargetKind::k_none}}) {
        SCOPED_TRACE(::testing::Message() << "phase " << static_cast<int>(c.phase) << " target "
                                          << static_cast<int>(c.target));
        WorldState w = threeRopes();
        std::vector<DeployableState> const before = w.deployables;
        AgentGrapple& g = w.agents[0].live.grapple;
        g.phase = c.phase;
        g.target = c.target;
        g.hook_velocity = mmPerS(1000, 200, -30);
        Vec3Point<ExactLength> const anchor = g.anchor;
        w.deployables[0].live.center = pointAt(6000, 0, 4000);
        carryRopeAnchors(&w, before);
        expectSamePoint(anchor, g.anchor);
        expectSameVec(mmPerS(1000, 200, -30), g.hook_velocity);
    }
}

// --- stepWorld ---

enum class Face : std::uint8_t { k_side, k_top, k_underside };

constexpr std::array<DeployableKind, 4> k_kinds = {DeployableKind::k_box, DeployableKind::k_mine,
                                                   DeployableKind::k_protector_turret,
                                                   DeployableKind::k_marker_turret};

// Agent 1's rope in a world without a movement plane.
struct Scene {
    GameMap map = wideFlatFloor();
    WorldState world;

    Scene(Vec3Point<ExactLength> owner_feet, std::vector<DeployableState> deployables) {
        world.rules.constraint = freeHeading();
        world.agents = {agentAt(k_owner, owner_feet)};
        world.deployables = std::move(deployables);
        world.next_deployable_id = 1000;
    }

    AgentGrapple const& rope() const { return world.agents[0].live.grapple; }
    NanosecondI64 cooldown() const { return world.agents[0].live.arm.cooldown_remaining; }

    void step() {
        WorldInput in;
        in.agent_inputs.assign(world.agents.size(), AgentInput{PlayerInputState{}});
        world = stepWorld(world, in, map);
    }
    // A step after which the owner is back where it was, at rest.
    void stepHeld() {
        AgentBody const body = world.agents[0].live.body;
        step();
        world.agents[0].live.body = body;
    }
    // Sends the hook onto `face` of deployable `id` from close by; true when the rope holds it.
    bool hook(std::uint64_t id, Face face) {
        DeployableState const* const d = find(world, id);
        if (d == nullptr) return false;
        ExactLength const gap = hookRadius() + 300 * mm;
        Vec3Point<ExactLength> from = d->live.center;
        Vec3<ExactSpeed> velocity = mmPerS(100'000, 0, 0);
        if (face == Face::k_side) from.x = from.x - d->spawn.half_extents.x - gap;
        if (face == Face::k_top) {
            from.z = from.z + d->spawn.half_extents.z + gap;
            velocity = mmPerS(0, 0, -100'000);
        }
        if (face == Face::k_underside) {
            from.z = from.z - d->spawn.half_extents.z - gap;
            velocity = mmPerS(0, 0, 100'000);
        }
        throwHook(&world.agents[0], from, velocity);
        stepHeld();
        return holds(id);
    }
    bool holds(std::uint64_t id) const {
        return rope().phase == GrapplePhase::k_attached &&
               rope().target == GrappleTargetKind::k_deployable && rope().target_id == id;
    }
    // The anchor as seen from the centre of deployable `id`.
    Vec3<ExactLength> offsetFrom(std::uint64_t id) const {
        return rope().anchor - find(world, id)->live.center;
    }
    // Shoots deployable `id` from beyond it (+x) until it is gone; the owner is held meanwhile.
    void shoot(std::uint64_t id) {
        for (DeployableState& d : world.deployables) {
            if (d.spawn.id == id) d.live.hitpoints = 1;
        }
        DeployableState const d = *find(world, id);
        ProjectileState round;
        round.spawn.id = (k_shooter << 32) | 1;
        round.spawn.owner = k_shooter;
        round.spawn.weapon = weapon::WeaponType::k_impaler_m;
        round.spawn.spawn_timestamp = world.tick;
        round.live.position = d.live.center;
        round.live.position.x = round.live.position.x + d.spawn.half_extents.x + 400 * mm;
        round.live.prev_position = round.live.position;
        round.live.velocity = mmPerS(-100'000, 0, 0);
        world.projectiles = {round};
        for (int t = 0; t < 5 && find(world, id) != nullptr; ++t) stepHeld();
        ASSERT_EQ(find(world, id), nullptr) << "the round never destroyed it";
        world.projectiles.clear();
    }
};

// Where an owner has the rope clear of the hooked box: on the floor for a side, above it for a top.
Vec3Point<ExactLength> ownerFeetFor(Face face) {
    return pointAt(0, 0, face == Face::k_top ? 12'000 : 0);
}

TEST(RopeDeployableWorldTest, TheRopesEndKeepsItsPlaceOnEveryKindThroughTheFallAndAfterLanding) {
    for (DeployableKind const kind : k_kinds) {
        for (Face const face : {Face::k_side, Face::k_top}) {
            SCOPED_TRACE(::testing::Message() << "kind " << static_cast<int>(kind) << " face "
                                              << static_cast<int>(face));
            Scene scene(ownerFeetFor(face), {deployableAt(7, pointAt(12'000, 0, 5000), kind)});
            ASSERT_TRUE(scene.hook(7, face));
            Vec3<ExactLength> const offset = scene.offsetFrom(7);
            Vec3Point<ExactLength> const hooked_at = scene.rope().anchor;

            scene.world.deployables[0].live.falling = true;
            int ticks_at_rest = 0;
            for (int t = 0; t < 600 && ticks_at_rest < 50; ++t) {
                scene.stepHeld();
                ASSERT_NE(find(scene.world, 7), nullptr) << "the landing destroyed it";
                ASSERT_TRUE(scene.holds(7)) << "tick " << t;
                expectSameVec(offset, scene.offsetFrom(7));
                ASSERT_FALSE(HasFailure()) << "tick " << t;
                if (!find(scene.world, 7)->live.falling) ++ticks_at_rest;
            }
            EXPECT_EQ(ticks_at_rest, 50) << "it never landed";
            EXPECT_LT(scene.rope().anchor.z, hooked_at.z);
        }
    }
}

// Falling faster than the band's jump allowance per tick, and hooked in mid-fall.
TEST(RopeDeployableWorldTest, ABoxFallingSixtyMetresPerSecondIsHookedInFlightAndKeepsTheRope) {
    DeployableState box = deployableAt(7, pointAt(12'000, 0, 25'000));
    box.live.falling = true;
    box.live.fall_velocity = mmPerS(0, 0, -60'000);
    Scene scene(pointAt(0, 0, 0), {box});
    ASSERT_TRUE(scene.hook(7, Face::k_side));
    Vec3<ExactLength> const offset = scene.offsetFrom(7);
    // The hook came at the height of the centre.
    EXPECT_QUANTITY_NEAR(0.0 * mm, Length{offset.z}, 10.0 * mm);
    for (int t = 0; t < 20; ++t) {
        Vec3Point<ExactLength> const was = find(scene.world, 7)->live.center;
        scene.stepHeld();
        ASSERT_TRUE(find(scene.world, 7)->live.falling);
        ASSERT_GT(was.z - find(scene.world, 7)->live.center.z, 200 * mm);
        ASSERT_TRUE(scene.holds(7)) << "tick " << t;
        expectSameVec(offset, scene.offsetFrom(7));
    }
}

TEST(RopeDeployableWorldTest, OneTickAfterItsBoxIsShotTheRopeIsGoneAndTheArmIsFree) {
    for (Face const face : {Face::k_side, Face::k_top}) {
        for (bool const falling : {false, true}) {
            SCOPED_TRACE(::testing::Message()
                         << "face " << static_cast<int>(face) << " falling " << falling);
            Scene scene(ownerFeetFor(face), {deployableAt(7, pointAt(12'000, 0, 5000))});
            ASSERT_TRUE(scene.hook(7, face));
            scene.world.agents[0].live.arm.cooldown_remaining = 0 * ns;
            scene.world.deployables[0].live.falling = falling;
            scene.shoot(7);
            ASSERT_FALSE(HasFatalFailure());
            scene.stepHeld();
            expectIdle(scene.rope());
            EXPECT_EQ(scene.cooldown(), 0 * ns);
        }
    }
}

TEST(RopeDeployableWorldTest, ACooldownStillRunningWhenTheBoxDiesOnlyRunsOn) {
    Scene scene(ownerFeetFor(Face::k_side), {deployableAt(7, pointAt(12'000, 0, 5000))});
    ASSERT_TRUE(scene.hook(7, Face::k_side));
    NanosecondI64 const left = armFloor() / 2;
    scene.world.agents[0].live.arm.cooldown_remaining = left;
    scene.shoot(7);
    ASSERT_FALSE(HasFatalFailure());
    scene.stepHeld();
    expectIdle(scene.rope());
    EXPECT_LT(scene.cooldown(), left);
    EXPECT_GT(scene.cooldown(), 0 * ns);
}

TEST(RopeDeployableWorldTest, AnotherDeployableDyingEarlierInTheListLeavesTheRopeOnItsOwn) {
    Scene scene(pointAt(0, 0, 0), {deployableAt(3, pointAt(12'000, 6000, 5000)),
                                   deployableAt(7, pointAt(12'000, 0, 5000)),
                                   deployableAt(9, pointAt(12'000, -6000, 5000))});
    ASSERT_TRUE(scene.hook(7, Face::k_side));
    Vec3<ExactLength> const offset = scene.offsetFrom(7);
    scene.shoot(3);
    ASSERT_FALSE(HasFatalFailure());
    // Only its own deployable falls now: the rope follows that one.
    ASSERT_EQ(scene.world.deployables[0].spawn.id, 7u);
    scene.world.deployables[0].live.falling = true;
    for (int t = 0; t < 30; ++t) {
        scene.stepHeld();
        ASSERT_TRUE(scene.holds(7)) << "tick " << t;
        expectSameVec(offset, scene.offsetFrom(7));
    }
    EXPECT_LT(scene.world.deployables[0].live.center.z, 5000 * mm);
}

TEST(RopeDeployableWorldTest, TheNextDeployableMovingIntoTheLostOnesPlaceDoesNotHoldTheRope) {
    Scene scene(pointAt(0, 0, 0), {deployableAt(7, pointAt(12'000, 0, 5000)),
                                   deployableAt(9, pointAt(12'000, -6000, 5000))});
    ASSERT_TRUE(scene.hook(7, Face::k_side));
    scene.world.agents[0].live.arm.cooldown_remaining = 0 * ns;
    scene.shoot(7);
    ASSERT_FALSE(HasFatalFailure());
    ASSERT_EQ(scene.world.deployables.size(), 1u);
    ASSERT_EQ(scene.world.deployables[0].spawn.id, 9u);
    scene.stepHeld();
    expectIdle(scene.rope());
    EXPECT_EQ(scene.cooldown(), 0 * ns);
}

TEST(RopeDeployableWorldTest, ARopeBentRoundAWallIsGoneOneTickAfterItsBoxAndTheArmIsFree) {
    Scene scene(pointAt(0, 0, 0), {deployableAt(7, pointAt(6550, 900, 1000))});
    // Across the straight way, ending at y = 500 mm: the rope bends over its upright edge.
    scene.map.structures = {boxAt(3000.0, -2000.0, 1000.0, 10.0, 2500.0, 1000.0)};
    ASSERT_TRUE(scene.hook(7, Face::k_side));
    ASSERT_EQ(scene.rope().pivot_count, 1);
    ASSERT_EQ(scene.rope().pivots[0].kind, RopePivotKind::k_edge);
    scene.world.agents[0].live.arm.cooldown_remaining = 0 * ns;
    scene.shoot(7);
    ASSERT_FALSE(HasFatalFailure());
    scene.stepHeld();
    expectIdle(scene.rope());
    EXPECT_EQ(scene.rope().pivots[0], RopePivot{});
    EXPECT_EQ(scene.cooldown(), 0 * ns);
}

// Hooked on the underside, the box falls past the owner and comes between it and the hook: the
// accepted snap (ISSUE 26-12-22-66).
TEST(RopeDeployableWorldTest, ABoxHookedFromBelowThatFallsPastTheOwnerSnapsTheRopeWithTheCooldown) {
    Scene scene(pointAt(0, 0, 5000), {deployableAt(7, pointAt(6000, 0, 9000))});
    ASSERT_TRUE(scene.hook(7, Face::k_underside));
    scene.world.agents[0].live.arm.cooldown_remaining = 0 * ns;
    Vec3<Length> const owner_end = ropeOwnerEnd(scene.world.agents[0]);
    scene.world.deployables[0].live.falling = true;
    for (int t = 0; t < 300 && scene.rope().phase == GrapplePhase::k_attached; ++t) {
        scene.stepHeld();
    }
    expectIdle(scene.rope());
    EXPECT_GE(scene.cooldown(), armFloor());
    DeployableState const* const box = find(scene.world, 7);
    ASSERT_NE(box, nullptr) << "the box is still there";
    EXPECT_GT(box->live.hitpoints, 0);
    EXPECT_LT(Length{box->live.center.z} - box->spawn.half_extents.z, owner_end.z);
}

// A box falling at 60 m/s just beyond the top edge of a tower, its hook level with the edge about
// ten ticks after the attach; the owner stands off on the tower's other side, level with the edge.
struct FallBehindATower {
    Scene scene;

    FallBehindATower() : scene(pointAt(-10'000, 0, 29'100), {fallingBox()}) {
        scene.map.structures = {boxAt(-150.0, 0.0, 15'000.0, 150.0, 5000.0, 15'000.0)};
        throwHook(&scene.world.agents[0], pointAt(650 - 1500, 0, 36'160),
                  mmPerS(80'000, 0, -60'000));
    }
    static DeployableState fallingBox() {
        DeployableState box = deployableAt(7, pointAt(650, 0, 36'160));
        box.live.hitpoints = 1'000'000;
        box.live.falling = true;
        box.live.fall_velocity = mmPerS(0, 0, -60'000);
        return box;
    }
    DeployableState const& box() const { return scene.world.deployables[0]; }
    void attach() {
        for (int t = 0; t < 5 && !scene.holds(7); ++t) scene.stepHeld();
        ASSERT_TRUE(scene.holds(7));
        ASSERT_EQ(scene.rope().pivot_count, 0) << "the rope starts straight";
    }
};

TEST(RopeDeployableWorldTest, TheFirstBendOverAnEdgeWhileTheBoxFallsFastKeepsTheRope) {
    FallBehindATower fall;
    fall.attach();
    ASSERT_FALSE(HasFatalFailure());
    Vec3<ExactLength> const offset = fall.scene.offsetFrom(7);
    int ticks_bent = 0;
    for (int t = 0; t < 40 && ticks_bent < 15; ++t) {
        fall.scene.stepHeld();
        ASSERT_TRUE(fall.scene.holds(7)) << "tick " << t;
        expectSameVec(offset, fall.scene.offsetFrom(7));
        ASSERT_TRUE(fall.box().live.falling);
        if (fall.scene.rope().pivot_count > 0) ++ticks_bent;
    }
    EXPECT_EQ(ticks_bent, 15) << "the rope never bent over the edge, or lost the bend";
}

// The box lands on a ledge in the tick of the first bend, and in the ticks beside it.
TEST(RopeDeployableWorldTest, TheFirstBendInTheTickTheBoxLandsKeepsTheRope) {
    // Where the box is after each tick of the free fall, and the tick of the first bend.
    FallBehindATower free_fall;
    free_fall.attach();
    ASSERT_FALSE(HasFatalFailure());
    std::vector<Vec3Point<ExactLength>> centers;
    int bend_tick = -1;
    for (int t = 0; t < 40 && (bend_tick < 0 || t <= bend_tick + 1); ++t) {
        free_fall.scene.stepHeld();
        ASSERT_TRUE(free_fall.scene.holds(7)) << "tick " << t;
        centers.push_back(free_fall.box().live.center);
        if (bend_tick < 0 && free_fall.scene.rope().pivot_count > 0) bend_tick = t;
    }
    ASSERT_GT(bend_tick, 0);

    for (int const later : {-1, 0, 1}) {
        SCOPED_TRACE(later);
        int const landing_tick = bend_tick + later;
        FallBehindATower fall;
        // The ledge's top is just above where the free fall has the box's bottom after
        // `landing_tick`: 5 mm, more than the rounding of the centre and far less than a tick's
        // fall.
        double const top = static_cast<double>(
            toMillimeters(centers[static_cast<std::size_t>(landing_tick)].z) - 500 + 5);
        fall.scene.map.structures.push_back(boxAt(1500.0, 0.0, top - 100.0, 1000.0, 1000.0, 100.0));
        fall.attach();
        ASSERT_FALSE(HasFatalFailure());
        Vec3<ExactLength> const offset = fall.scene.offsetFrom(7);
        for (int t = 0; t < landing_tick + 20; ++t) {
            fall.scene.stepHeld();
            ASSERT_TRUE(fall.scene.holds(7)) << "tick " << t;
            expectSameVec(offset, fall.scene.offsetFrom(7));
            EXPECT_EQ(fall.box().live.falling, t < landing_tick) << "tick " << t;
            EXPECT_EQ(fall.scene.rope().pivot_count > 0, t >= bend_tick) << "tick " << t;
        }
        expectSameVec(mmPerS(0, 0, 0), fall.scene.rope().hook_velocity);
    }
}

// --- when a rope lets go ---

TEST(RopeDeployableLetGoTest, ADirectHitThatDestroysTheBoxFreesTheRopeInTheSameTick) {
    Scene scene(pointAt(0, 0, 0), {deployableAt(7, pointAt(12'000, 0, 5000))});
    ASSERT_TRUE(scene.hook(7, Face::k_side));
    scene.world.agents[0].live.arm.cooldown_remaining = 0 * ns;
    scene.shoot(7);  // returns after the tick in which the box is gone
    ASSERT_FALSE(HasFatalFailure());
    expectIdle(scene.rope());
    EXPECT_EQ(scene.cooldown(), 0 * ns);
}

TEST(RopeDeployableLetGoTest, ALandingThatDestroysTheBoxFreesTheRopeInTheSameTick) {
    Scene scene(pointAt(0, 0, 0), {deployableAt(7, pointAt(12'000, 0, 1500))});
    ASSERT_TRUE(scene.hook(7, Face::k_side));
    scene.world.agents[0].live.arm.cooldown_remaining = 0 * ns;
    scene.world.deployables[0].live.falling = true;
    scene.world.deployables[0].live.fall_velocity = mmPerS(0, 0, -200'000);
    scene.stepHeld();
    ASSERT_EQ(find(scene.world, 7), nullptr) << "it did not break on landing";
    expectIdle(scene.rope());
    EXPECT_EQ(scene.cooldown(), 0 * ns);
}

TEST(RopeDeployableLetGoTest, ABoxCulledAtTheBoundsFreesTheRopeOnTheNextTick) {
    Scene scene(pointAt(0, 0, 0), {deployableAt(7, pointAt(30'000, 0, 5000))});
    ASSERT_TRUE(scene.hook(7, Face::k_side));
    scene.world.agents[0].live.arm.cooldown_remaining = 0 * ns;
    scene.world.deployables[0].live.falling = true;
    scene.world.deployables[0].live.fall_velocity = mmPerS(2'000'000, 0, 0);
    scene.stepHeld();
    ASSERT_EQ(find(scene.world, 7), nullptr) << "it did not leave the bounds";
    EXPECT_TRUE(scene.holds(7));
    scene.stepHeld();
    expectIdle(scene.rope());
    EXPECT_EQ(scene.cooldown(), 0 * ns);
}

// A disc bursts on a wall just behind a hooked box of `half_x` and destroys it. True when the box
// is gone after a tick in which a blast went off, `*scene` left right after that tick.
bool blastBehindTheBox(Scene* scene, ExactLength half_x) {
    DeployableState box = deployableAt(7, pointAt(10'000, 0, 5000));
    box.spawn.half_extents.x = half_x;
    box.live.center.x = box.live.center.x + half_x;
    box.live.hitpoints = 1;
    double const back =
        static_cast<double>(toMillimeters(box.live.center.x + half_x - pointAt(0, 0, 0).x));
    scene->map.structures = {boxAt(back + 1500.0, 0.0, 5000.0, 500.0, 3000.0, 5000.0)};
    scene->world.deployables = {box};
    if (!scene->hook(7, Face::k_side)) return false;
    scene->world.agents[0].live.arm.cooldown_remaining = 0 * ns;

    ProjectileState disc;
    disc.spawn.id = (k_shooter << 32) | 1;
    disc.spawn.owner = k_shooter;
    disc.spawn.weapon = weapon::WeaponType::k_disc_launcher_m;
    disc.spawn.spawn_timestamp = scene->world.tick;
    disc.live.position = box.live.center;
    disc.live.position.x = disc.live.position.x + half_x + 400 * mm;
    disc.live.prev_position = disc.live.position;
    disc.live.velocity = mmPerS(50'000, 0, 0);
    scene->world.projectiles = {disc};
    for (int t = 0; t < 5 && find(scene->world, 7) != nullptr; ++t) {
        EXPECT_TRUE(scene->holds(7)) << "the rope went before the blast";
        scene->stepHeld();
    }
    return find(scene->world, 7) == nullptr && !scene->world.explosions.empty();
}

ExactLength discBlastRadius() {
    Explosion blast;
    blast.source_weapon = weapon::WeaponType::k_disc_launcher_m;
    return exactLengthFromMm(
        static_cast<std::int64_t>(explosionRadius(blast).numerical_value_in(mm)));
}

// The box is as long as the blast's radius, so the blast behind it ends short of the rope.
TEST(RopeDeployableLetGoTest, ABlastThatDoesNotReachTheRopeFreesItOnTheNextTickWithoutTheCooldown) {
    Scene scene(pointAt(0, 0, 0), {});
    ASSERT_TRUE(blastBehindTheBox(&scene, discBlastRadius() / 2));
    EXPECT_TRUE(scene.holds(7)) << "the rope outlives its box by the rest of that tick";
    EXPECT_EQ(scene.cooldown(), 0 * ns);
    scene.stepHeld();
    expectIdle(scene.rope());
    EXPECT_EQ(scene.cooldown(), 0 * ns);
}

TEST(RopeDeployableLetGoTest, ABlastThatReachesTheRopeCutsItInItsOwnTickWithTheCooldown) {
    ASSERT_GT(discBlastRadius(), 2500 * mm) << "the blast reaches round a 1 m box";
    Scene scene(pointAt(0, 0, 0), {});
    ASSERT_TRUE(blastBehindTheBox(&scene, 500 * mm));
    expectIdle(scene.rope());
    EXPECT_GE(scene.cooldown(), armFloor());
}

// The hover mine row's blast radius: what a mine of `payload` explodes with.
ExactLength mineBlastRadius(weapon::PayloadType payload) {
    Explosion blast;
    blast.source_weapon = weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, payload);
    return exactLengthFromMm(
        static_cast<std::int64_t>(explosionRadius(blast).numerical_value_in(mm)));
}

// A mine's blast starts at its centre and reaches a hook on a mine of the game's size, so the
// explosive mine here is as long as its blast; a rubber mine keeps its size, its burst cuts
// nothing.
TEST(RopeDeployableLetGoTest, AMineWhoseBlastSparesTheRopeFreesItOnTheNextTickWithoutTheCooldown) {
    for (weapon::PayloadType const payload :
         {weapon::PayloadType::k_explosive, weapon::PayloadType::k_rubber}) {
        SCOPED_TRACE(::testing::Message() << "payload " << static_cast<int>(payload));
        DeployableState mine = deployableAt(7, pointAt(20'000, 0, 5000), DeployableKind::k_mine);
        mine.spawn.payload = payload;
        if (payload == weapon::PayloadType::k_explosive) {
            mine.spawn.half_extents.x = mineBlastRadius(payload);
        }
        Scene scene(pointAt(0, 0, 0), {mine});
        ASSERT_TRUE(scene.hook(7, Face::k_side));
        scene.world.agents[0].live.arm.cooldown_remaining = 0 * ns;

        // Armed, and its nearest agent, the owner, farther off than it was: stepMine detonates it.
        DeployableLive& live = scene.world.deployables[0].live;
        live.mine_arm_remaining_ns = 0 * ns;
        live.mine_armed = true;
        live.mine_alert = true;
        live.mine_nearest_mm = 1;
        scene.stepHeld();
        ASSERT_EQ(find(scene.world, 7), nullptr) << "it did not detonate";
        ASSERT_FALSE(scene.world.explosions.empty());
        EXPECT_TRUE(scene.holds(7)) << "the rope outlives its mine by the rest of that tick";
        EXPECT_EQ(scene.cooldown(), 0 * ns);

        scene.stepHeld();
        expectIdle(scene.rope());
        EXPECT_EQ(scene.cooldown(), 0 * ns);
    }
}

TEST(RopeDeployableLetGoTest, AProtectorItsOwnerReplacesFreesTheRopeInTheSameTick) {
    Scene scene(pointAt(0, 0, 0),
                {deployableAt(7, pointAt(12'000, 0, 5000), DeployableKind::k_protector_turret)});
    scene.world.deployables[0].spawn.owner = k_shooter;
    ASSERT_TRUE(scene.hook(7, Face::k_side));
    scene.world.agents[0].live.arm.cooldown_remaining = 0 * ns;

    PlayerState placer = agentAt(k_shooter, pointAt(0, -8000, 0));
    placer.spawn.suit_type = suit::SuitType::k_heavy;
    placer.spawn.arm_weapon = weapon::WeaponType::k_protector;
    placer.live.arm.item = ArmItem::k_protector_turret;
    placer.live.arm.items_ready = armCapacity(placer.spawn.suit_type, placer.live.arm.item);
    ASSERT_GT(placer.live.arm.items_ready, 0);
    scene.world.agents.push_back(placer);

    std::int64_t const spinup =
        toNanos(armSpinupNs(ArmItem::k_protector_turret)) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < spinup + 100 && find(scene.world, 7) != nullptr; ++t) {
        ASSERT_TRUE(scene.holds(7)) << "the rope went before the protector, tick " << t;
        PlayerInputState place;
        place.controls.aim_target = pointAt(3000, -8000, 0);
        place.intents.throw_held = t < spinup;
        WorldInput in;
        in.agent_inputs = {PlayerInputState{}, place};
        AgentBody const body = scene.world.agents[0].live.body;
        scene.world = stepWorld(scene.world, in, scene.map);
        scene.world.agents[0].live.body = body;
    }
    ASSERT_EQ(find(scene.world, 7), nullptr) << "it was never replaced";
    ASSERT_EQ(scene.world.deployables.size(), 1u);
    ASSERT_EQ(scene.world.deployables[0].spawn.kind, DeployableKind::k_protector_turret);
    expectIdle(scene.rope());
    EXPECT_EQ(scene.cooldown(), 0 * ns);
}

// End to end from the throw key: the hook flies to a box on a tower, the rope pulls the owner and
// never the box, the box is shot, and the owner is loose with a free arm.
TEST(RopeDeployableSmokeTest, AThrownHookHoldsABoxOnATowerUntilTheBoxIsShot) {
    Scene scene(pointAt(0, 0, 0), {deployableAt(7, pointAt(12'000, 0, 6500))});
    scene.map.structures = {boxAt(12'000.0, 0.0, 3000.0, 400.0, 400.0, 3000.0)};
    PlayerState& owner = scene.world.agents[0];
    owner.spawn.arm_weapon = weapon::WeaponType::k_grapple;
    owner.live.arm.items_ready = armCapacity(owner.spawn.suit_type, ArmItem::k_grapple);
    std::int64_t const spinup = toNanos(armSpinupNs(ArmItem::k_grapple)) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < spinup + 100 && !scene.holds(7); ++t) {
        PlayerInputState in;
        in.controls.aim_target = pointAt(12'000, 0, 6500);
        in.intents.throw_held = t < spinup;
        WorldInput wi;
        wi.agent_inputs = {in};
        scene.world = stepWorld(scene.world, wi, scene.map);
    }
    ASSERT_TRUE(scene.holds(7)) << "the thrown hook never held the box";

    DeployableState const box = *find(scene.world, 7);
    Vec3<ExactLength> const offset = scene.offsetFrom(7);
    for (int t = 0; t < 10; ++t) scene.step();
    ASSERT_TRUE(scene.holds(7));
    EXPECT_GT(scene.world.agents[0].live.body.velocity.x, 0 * mm / s) << "the rope pulls";
    expectSameVec(offset, scene.offsetFrom(7));
    expectSamePoint(box.live.center, find(scene.world, 7)->live.center);

    NanosecondI64 const cooldown = scene.cooldown();
    scene.shoot(7);
    ASSERT_FALSE(HasFatalFailure());
    scene.step();
    expectIdle(scene.rope());
    EXPECT_LE(scene.cooldown(), cooldown);
}

}  // namespace
}  // namespace unbound
