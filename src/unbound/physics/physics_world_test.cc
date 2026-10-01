#include "src/unbound/physics/physics_world.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/shock.hpp"

namespace unbound {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.vitals.energy = suit::describe(state.suit_type).energy;
    state.vitals.armor = suit::describe(state.suit_type).armor;
    state.arm.items_ready = armCapacity(state.suit_type, state.arm.item);
    return state;
}

// The tick a direct step() call below produces; these calls do not depend on the world clock.
constexpr TickPoint k_step_now = tickFromNanos(k_physics_tick_ns);

using namespace mp_units::si::unit_symbols;

// The step() outputs stepWorld's own agent pass gets for `world.agents[index]` under `input` on
// the tick after `world`: the world's own movement constraint, its solids (map structures plus
// deployables) and the agent's live mine count, exactly as stepWorld builds them.
AgentStepOutput stepOutputOf(WorldState const& world, std::size_t index, AgentInput const& input,
                             GameMap const& map) {
    MovementConstraint const constraint =
        world.constraint.clamped() ? clampedTo(world.slice) : freeHeading();
    std::vector<StructurePrimitive> const solids = worldSolids(map, world.deployables);
    PlayerState const& agent = world.agents[index];
    return step(agent, input, world.tick + k_physics_tick_ns * ns, map, constraint, solids,
                liveMineCountForOwner(world.deployables, agent.agent_id))
        .output;
}

// A tiny flat map, just enough for step()-level tests that don't care
// about terrain shape.
GameMap makeFlatTestMap() {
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
GameMap makeTiltedTestMap() {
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
    constexpr double k_slope_x = 1.5;
    constexpr double k_slope_y = 2.0;
    double const normal_len = std::sqrt(k_slope_x * k_slope_x + k_slope_y * k_slope_y + 1.0);
    for (int iy = 0; iy < 3; ++iy) {
        double const y = -100.0 + iy * 100.0;
        for (int ix = 0; ix < 3; ++ix) {
            double const x = -100.0 + ix * 100.0;
            std::size_t const idx = static_cast<std::size_t>(iy) * 3 + ix;
            layer.heights_m[idx] = static_cast<float>(k_slope_x * x + k_slope_y * y);
            layer.normals_xyz_m[idx * 3 + 0] = static_cast<float>(-k_slope_x / normal_len);
            layer.normals_xyz_m[idx * 3 + 1] = static_cast<float>(-k_slope_y / normal_len);
            layer.normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / normal_len);
        }
    }
    map.layers.push_back(layer);
    return map;
}

// A linear plane tilted purely in x: height(x,y) = kSlope*x. Unlike
// MakeTiltedTestMap (whose gradient has both x and y components, on
// purpose, to test the slice-projection fix), a slice exactly along x
// here experiences a slope force *entirely* within the slice -- no
// cross-coupling into y to muddy an uphill-vs-downhill comparison.
GameMap makeXTiltedTestMap() {
    GameMap map;
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.cell_size_m = 100.0;
    MapLayer layer;
    layer.grid_width = 3;
    layer.grid_height = 3;
    layer.heights_m.resize(9);
    layer.normals_xyz_m.resize(27);
    constexpr double k_slope = 0.3;
    double const normal_len = std::sqrt(k_slope * k_slope + 1.0);
    for (int iy = 0; iy < 3; ++iy) {
        for (int ix = 0; ix < 3; ++ix) {
            double const x = -100.0 + ix * 100.0;
            std::size_t const idx = static_cast<std::size_t>(iy) * 3 + ix;
            layer.heights_m[idx] = static_cast<float>(k_slope * x);
            layer.normals_xyz_m[idx * 3 + 0] = static_cast<float>(-k_slope / normal_len);
            layer.normals_xyz_m[idx * 3 + 1] = 0.0f;
            layer.normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / normal_len);
        }
    }
    map.layers.push_back(layer);
    return map;
}

// A smooth, parabolic half-pipe: height(x,y) = kUShapeCoeff*x^2 (meters),
// flat in y -- for testing energy conservation as gravity carries the
// player through a direction change rather than just down one constant
// slope. Deliberately curved rather than a sharp V: a kinked trough has
// a *discontinuous* normal right at the bottom, exactly where speed (and
// therefore the impact dissipated by resolveImpactVelocity if the
// integrator's straight-line step over one tick doesn't land exactly on
// the new slope) peaks -- a real half-pipe doesn't have a seam, and
// testing against one would conflate "skiing friction is too high" with
// "the test track itself has an artificial energy sink".
constexpr double k_u_shape_coeff = 0.0125;  // height(40m) = 20m

GameMap makeUShapedTestMap() {
    GameMap map;
    map.width_m = 160.0;
    map.depth_m = 20.0;
    map.cell_size_m = 2.0;
    constexpr int k_grid_width = 81;  // -80..80m in 2m steps
    constexpr int k_grid_height = 3;
    MapLayer layer;
    layer.grid_width = k_grid_width;
    layer.grid_height = k_grid_height;
    layer.heights_m.resize(k_grid_width * k_grid_height);
    layer.normals_xyz_m.resize(k_grid_width * k_grid_height * 3);
    for (int iy = 0; iy < k_grid_height; ++iy) {
        for (int ix = 0; ix < k_grid_width; ++ix) {
            double const x = -80.0 + ix * 2.0;
            double const slope = 2.0 * k_u_shape_coeff * x;  // dheight/dx
            double const normal_len = std::sqrt(slope * slope + 1.0);
            std::size_t const idx = static_cast<std::size_t>(iy) * k_grid_width + ix;
            layer.heights_m[idx] = static_cast<float>(k_u_shape_coeff * x * x);
            layer.normals_xyz_m[idx * 3 + 0] = static_cast<float>(-slope / normal_len);
            layer.normals_xyz_m[idx * 3 + 1] = 0.0f;
            layer.normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / normal_len);
        }
    }
    map.layers.push_back(layer);
    return map;
}

double speedMag(Vec3<Speed> const& v) { return magnitude(v).numerical_value_in(mm / s); }

Vec3<double> cross(Vec3<double> const& a, Vec3<double> const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// Builds a velocity hitting `normal` at sin(impact angle)=sin_impact
// (0=grazing, 1=head-on), moving in the `tangent` direction tangentially.
// `normal` and `tangent` must be orthogonal unit vectors; speed is mm/s.
// (sin_impact, not `s`, to avoid shadowing the `s` second-unit symbol.)
Vec3<Speed> makeImpactVelocity(Vec3<double> const& normal, Vec3<double> const& tangent,
                               double speed, double sin_impact) {
    double const cos_theta = std::sqrt(std::max(0.0, 1.0 - sin_impact * sin_impact));
    return tangent * (speed * cos_theta * mm / s) - normal * (speed * sin_impact * mm / s);
}

struct Surface {
    Vec3<double> normal;
    Vec3<double> tangent;  // orthogonal to normal
};

std::vector<Surface> testSurfaces() {
    Vec3<double> const diagonal_normal = normalized(Vec3<double>{1.0, 2.0, 3.0});
    return {
        {Vec3<double>{0, 0, 1}, Vec3<double>{1, 0, 0}},              // flat ground
        {Vec3<double>{1, 0, 0}, Vec3<double>{0, 0, 1}},              // a vertical wall
        {normalized(Vec3<double>{1, 0, 1}), Vec3<double>{0, 1, 0}},  // 45-degree slope
        {diagonal_normal,
         normalized(cross(diagonal_normal, Vec3<double>{0, 1, 0}))},  // arbitrary 3D
    };
}

}  // namespace

// ---------------------------------------------------------------------------
// StepWorldTest: WorldState-level invariants (stepWorld() itself, not the
// per-agent step() kernel exercised by the sections below).
// ---------------------------------------------------------------------------

// The world tick is the one clock: every stepWorld advances it by exactly one tick, whatever
// agents it carries.
TEST(StepWorldTest, WorldTickAdvancesByExactlyOneTick) {
    GameMap const map = makeFlatTestMap();

    WorldState world;
    world.tick = tickFromNanos(5'000'000'000);

    PlayerState agent = freshAgent();
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    world.agents.push_back(agent);

    WorldInput const input;
    WorldState const next = stepWorld(world, input, map);

    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_EQ(next.tick, world.tick + k_physics_tick_ns * ns);
}

// ---------------------------------------------------------------------------
// PLAN-flag-carrier-load: the carried flag's mass and drag load its carrier (physics/flag.hpp's
// flagCarryVelocityCorrection, wired into step()). Relations only, as the plan's Test contract
// requires -- never an absolute speed. arm_item alone gates the correction (Scope), so these
// fixtures set it directly without an actual FlagState/grab.
// ---------------------------------------------------------------------------

TEST(StepWorldTest, FlagCarrierClimbsSlowerThanANonCarrierUnderTheSameJetInput) {
    GameMap const map = makeFlatTestMap();

    PlayerState carrier = freshAgent();
    carrier.agent_id = 1;
    carrier.suit_type = suit::SuitType::k_light;
    carrier.arm.item = ArmItem::k_flag;
    carrier.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};

    PlayerState non_carrier = freshAgent();
    non_carrier.agent_id = 2;
    non_carrier.suit_type = suit::SuitType::k_light;
    non_carrier.body.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 5000 * mm};

    WorldState world;
    world.agents = {carrier, non_carrier};

    PlayerInputState jet_up;
    jet_up.controls.jet_held = true;
    jet_up.controls.thrust_z = 1;
    WorldInput input;
    input.agent_inputs = {jet_up, jet_up};

    for (int i = 0; i < 50; ++i) world = stepWorld(world, input, map);

    ASSERT_EQ(world.agents.size(), 2u);
    ExactSpeed const carrier_vz = world.agents[0].body.velocity.z;
    ExactSpeed const non_carrier_vz = world.agents[1].body.velocity.z;
    EXPECT_GT(carrier_vz.numerical_value_in(mm / s), 0.0)
        << "test setup: the carrier must actually be climbing";
    EXPECT_LT(carrier_vz, non_carrier_vz);
}

// With no input at all, both agents' first tick of free fall is driven purely by gravity: the
// flag's own mass/drag correction is zero whenever both `velocity` and the suit's own non-gravity
// `dv` are zero (flagCarryVelocityCorrection's own zero-inputs contract), so the two must match
// exactly, not just approximately.
TEST(StepWorldTest, FlagCarrierFreeFallFromRestMatchesANonCarrierOnTheFirstTick) {
    GameMap const map = makeFlatTestMap();

    PlayerState carrier = freshAgent();
    carrier.agent_id = 1;
    carrier.suit_type = suit::SuitType::k_light;
    carrier.arm.item = ArmItem::k_flag;
    carrier.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};

    PlayerState non_carrier = freshAgent();
    non_carrier.agent_id = 2;
    non_carrier.suit_type = suit::SuitType::k_light;
    non_carrier.body.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 5000 * mm};

    WorldState world;
    world.agents = {carrier, non_carrier};

    WorldInput const idle_input;  // no keys held anywhere -- pure free fall
    WorldState const next = stepWorld(world, idle_input, map);

    ASSERT_EQ(next.agents.size(), 2u);
    EXPECT_LT(next.agents[0].body.velocity.z.numerical_value_in(mm / s), 0.0)
        << "test setup: both agents must actually be falling";
    EXPECT_EQ(next.agents[0].body.velocity.z, next.agents[1].body.velocity.z);
}

// Scope: the correction "applies exactly while arm_item == ArmItem::k_flag" -- every OTHER arm
// item must leave the trajectory untouched, not just the one default (k_grenade) the three tests
// above happen to compare against. Four otherwise-identical agents, one per non-k_flag ArmItem,
// under a dash+jet input substantial enough to produce a real correction if any of them
// mistakenly triggered it: all four must land bit-identical.
TEST(StepWorldTest, NonFlagArmItemsNeverReceiveTheFlagCarryCorrectionRegardlessOfWhichOne) {
    GameMap const map = makeFlatTestMap();
    std::vector<ArmItem> const non_flag_items = {ArmItem::k_grenade, ArmItem::k_protector_turret,
                                                 ArmItem::k_weapon, ArmItem::k_grapple};

    WorldState world;
    for (std::size_t i = 0; i < non_flag_items.size(); ++i) {
        PlayerState agent = freshAgent();
        agent.agent_id = i + 1;
        agent.suit_type = suit::SuitType::k_light;
        agent.arm.item = non_flag_items[i];
        agent.body.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(i) * 5000 * mm, 0 * mm, 5000 * mm};
        world.agents.push_back(agent);
    }

    PlayerInputState dash_input;
    dash_input.controls.jet_held = true;
    dash_input.intents.dash_pressed = true;
    dash_input.controls.move_right = true;
    WorldInput input;
    input.agent_inputs.assign(non_flag_items.size(), dash_input);

    for (int i = 0; i < 20; ++i) world = stepWorld(world, input, map);

    ASSERT_EQ(world.agents.size(), non_flag_items.size());
    double const reference_speed = speedMag(Vec3<Speed>{world.agents[0].body.velocity});
    EXPECT_GT(reference_speed, 0.0) << "test setup: the input must actually move the agents";
    for (std::size_t i = 1; i < world.agents.size(); ++i) {
        EXPECT_EQ(world.agents[i].body.velocity.x, world.agents[0].body.velocity.x)
            << "arm_item " << static_cast<int>(non_flag_items[i]);
        EXPECT_EQ(world.agents[i].body.velocity.y, world.agents[0].body.velocity.y)
            << "arm_item " << static_cast<int>(non_flag_items[i]);
        EXPECT_EQ(world.agents[i].body.velocity.z, world.agents[0].body.velocity.z)
            << "arm_item " << static_cast<int>(non_flag_items[i]);
    }
}

// Acceptance criteria: "Level flight at equal start speed with no input: the carrier decelerates
// faster." Airborne (no ground contact to complicate with friction/ski), no input at all -- the
// flag's own quadratic drag (plus its share of whatever the suit's own non-gravity dv is) must
// pull the carrier's horizontal speed below an identical twin's.
TEST(StepWorldTest, FlagCarrierDeceleratesFasterThanATwinInLevelFlightAtEqualStartSpeed) {
    GameMap const map = makeFlatTestMap();
    Vec3<ExactSpeed> const level_flight_velocity{30'000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};

    PlayerState carrier = freshAgent();
    carrier.agent_id = 1;
    carrier.suit_type = suit::SuitType::k_light;
    carrier.arm.item = ArmItem::k_flag;
    carrier.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 50000 * mm};  // high: never lands
    carrier.body.velocity = level_flight_velocity;

    PlayerState twin = freshAgent();
    twin.agent_id = 2;
    twin.suit_type = suit::SuitType::k_light;
    twin.body.position = Vec3Point<ExactLength>{0 * mm, 5000 * mm, 50000 * mm};
    twin.body.velocity = level_flight_velocity;

    WorldState world;
    world.agents = {carrier, twin};
    WorldInput const idle_input;  // no keys held -- pure level flight, no thrust

    for (int i = 0; i < 100; ++i) world = stepWorld(world, idle_input, map);

    ASSERT_EQ(world.agents.size(), 2u);
    double const carrier_horizontal = speedMag(Vec3<Speed>{
        world.agents[0].body.velocity.x, world.agents[0].body.velocity.y, 0.0 * (mm / s)});
    double const twin_horizontal = speedMag(Vec3<Speed>{
        world.agents[1].body.velocity.x, world.agents[1].body.velocity.y, 0.0 * (mm / s)});
    EXPECT_GT(twin_horizontal, 0.0) << "test setup: the twin must still be moving horizontally";
    EXPECT_LT(carrier_horizontal, twin_horizontal);
}

// flagCarryVelocityCorrection is Pure (flag.hpp's own doc) and the call site gates on THIS tick's
// arm_item alone (Scope: "applies exactly while arm_item == ArmItem::k_flag") -- so dropping the
// flag must remove the effect on the very next tick, with no lag from however the velocity got to
// its current value. Simulated by building up real carrying history under jet thrust, then
// flipping arm_item away (as a real drop does) without touching position/velocity, and checking
// the next tick matches a twin that has that exact position/velocity but never carried at all.
TEST(StepWorldTest, DroppingTheFlagRemovesTheCorrectionOnTheVeryNextTick) {
    GameMap const map = makeFlatTestMap();

    PlayerState carrier = freshAgent();
    carrier.agent_id = 1;
    carrier.suit_type = suit::SuitType::k_light;
    carrier.arm.item = ArmItem::k_flag;
    carrier.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};

    WorldState world;
    world.agents = {carrier};
    PlayerInputState jet_up;
    jet_up.controls.jet_held = true;
    jet_up.controls.thrust_z = 1;
    WorldInput input;
    input.agent_inputs = {jet_up};

    for (int i = 0; i < 30; ++i) world = stepWorld(world, input, map);  // build up carrying history
    ASSERT_EQ(world.agents.size(), 1u);
    ASSERT_GT(world.agents[0].body.velocity.z.numerical_value_in(mm / s), 0.0)
        << "test setup: the carrier must actually be climbing";

    // Drop: arm_item changes, position/velocity/everything else carries over untouched.
    world.agents[0].arm.item = ArmItem::k_grenade;
    PlayerState const dropped_state = world.agents[0];

    // A twin that starts fresh at exactly this position/velocity, never having carried anything.
    WorldState twin_world;
    twin_world.agents = {dropped_state};
    twin_world.agents[0].agent_id = 2;

    WorldState const next = stepWorld(world, input, map);
    WorldState const twin_next = stepWorld(twin_world, input, map);

    ASSERT_EQ(next.agents.size(), 1u);
    ASSERT_EQ(twin_next.agents.size(), 1u);
    EXPECT_EQ(next.agents[0].body.velocity.x, twin_next.agents[0].body.velocity.x);
    EXPECT_EQ(next.agents[0].body.velocity.y, twin_next.agents[0].body.velocity.y);
    EXPECT_EQ(next.agents[0].body.velocity.z, twin_next.agents[0].body.velocity.z);
}

TEST(StepWorldTest, FlagCarrierGainsLessSpeedThanANonCarrierFromTheSameDash) {
    GameMap const map = makeFlatTestMap();

    PlayerState carrier = freshAgent();
    carrier.agent_id = 1;
    carrier.suit_type = suit::SuitType::k_light;
    carrier.arm.item = ArmItem::k_flag;
    carrier.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    PlayerState non_carrier = freshAgent();
    non_carrier.agent_id = 2;
    non_carrier.suit_type = suit::SuitType::k_light;
    non_carrier.body.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 0 * mm};

    WorldState world;
    world.agents = {carrier, non_carrier};

    PlayerInputState dash_input;
    dash_input.controls.jet_held = true;
    dash_input.intents.dash_pressed = true;
    dash_input.controls.move_right = true;
    WorldInput input;
    input.agent_inputs = {dash_input, dash_input};

    WorldState const next = stepWorld(world, input, map);

    ASSERT_EQ(next.agents.size(), 2u);
    double const carrier_speed = speedMag(Vec3<Speed>{next.agents[0].body.velocity});
    double const non_carrier_speed = speedMag(Vec3<Speed>{next.agents[1].body.velocity});
    EXPECT_GT(carrier_speed, 0.0) << "test setup: the dash must actually move the carrier";
    EXPECT_LT(carrier_speed, non_carrier_speed);
}

// ---------------------------------------------------------------------------
// PLAN-deployables: the arm's placement path end to end through stepWorld
// (sanity coverage for the coder's own steps -- the tester's contract covers the exhaustive
// cases).
// ---------------------------------------------------------------------------

// Ticks from the commit/release tick (exclusive) to the tick the arm's own throw swing
// finishes and the thrown object/deployable actually spawns -- see physics_world.cpp's
// `arm_releases_this_tick`. Ceil-divided from k_arm_throw_swing_ns/k_physics_tick_ns (not a
// pinned literal); mirrors the StepArmIntegrationTest section's own armSwingTicksAfterCommit()
// (a distinct symbol, each confined to its own anonymous namespace elsewhere in this file, or in
// this case none -- kept a different name here purely to avoid a same-scope redefinition).
std::int64_t deployableArmSwingTicksAfterCommit() {
    return (k_arm_throw_swing_ns.numerical_value_in(ns) + k_physics_tick_ns - 1) /
           k_physics_tick_ns;
}

// Runs `ticks` steps with the arm held (aimed 5m along +x, so any placement lands at the max
// reach), then one step with the arm released -- the tick stepArm commits the throw, per its own
// doc (charge >= spinup && !held) -- and enough further steps (still released) for the arm's own
// throw swing to reach its end, the tick the thrown object/deployable actually spawns. Returns
// the world right after that tick, with its events (fires/deployable_destroyed accumulate across
// every step this call makes, unlike a single stepWorld call's own, so a caller reading `fires`
// sees only the swing-end tick's own in practice since nothing else fires during the hold).
WorldState stepArmHeldThenReleased(WorldState const& start, GameMap const& map, int ticks,
                                   WorldStepEvents* events_out) {
    PlayerInputState held;
    held.intents.throw_held = true;
    held.controls.aim_target = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 900 * mm};
    WorldInput held_input;
    held_input.agent_inputs = {held};

    WorldState world = start;
    for (int i = 0; i < ticks; ++i) {
        world = stepWorld(world, held_input, map);
    }

    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_input;
    released_input.agent_inputs = {released};
    world = stepWorld(world, released_input, map);
    for (std::int64_t i = 1; i < deployableArmSwingTicksAfterCommit(); ++i) {
        world = stepWorld(world, released_input, map);
    }
    return stepWorld(world, released_input, map, nullptr, events_out);
}

TEST(StepWorldDeployablesTest, HeavyWithProtectorPlacesOneTurretAndCapReplacesOnASecondPlacement) {
    GameMap const map = makeFlatTestMap();

    WorldState world;
    PlayerState agent = freshAgent();
    agent.agent_id = 1;
    agent.suit_type = suit::SuitType::k_heavy;
    agent.arm.item = ArmItem::k_protector_turret;
    agent.arm.items_ready = armCapacity(suit::SuitType::k_heavy, ArmItem::k_protector_turret);
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    world.agents.push_back(agent);

    WorldStepEvents events;
    WorldState const after_first = stepArmHeldThenReleased(world, map, 60, &events);

    ASSERT_EQ(after_first.deployables.size(), 1u);
    EXPECT_EQ(after_first.deployables[0].kind, DeployableKind::k_protector_turret);
    ASSERT_EQ(after_first.agents.size(), 1u);
    EXPECT_EQ(after_first.agents[0].arm.items_ready, 0);
    EXPECT_EQ(after_first.next_deployable_id, world.next_deployable_id + 1);
    std::uint64_t const first_id = after_first.deployables[0].id;

    // Wait out the 50s (5000-tick) refill with the arm idle (a held charge never commits with an
    // empty pouch -- stepArm's own commit gate), then place again: the first is destroyed (no
    // explosion), a new one exists. One extra tick starts the countdown itself before it begins
    // decrementing, so the grant lands on the 5001st tick.
    WorldState refilled = after_first;
    WorldInput const idle_input;
    for (int i = 0; i < 5001 && refilled.agents[0].arm.items_ready == 0; ++i) {
        refilled = stepWorld(refilled, idle_input, map);
    }
    ASSERT_EQ(refilled.agents[0].arm.items_ready, 1);

    WorldStepEvents refill_events;
    WorldState const after_refill = stepArmHeldThenReleased(refilled, map, 60, &refill_events);
    ASSERT_EQ(after_refill.deployables.size(), 1u);
    EXPECT_NE(after_refill.deployables[0].id, first_id);
    bool found_cap_replace_event = false;
    for (DeployableDestroyedEvent const& e : refill_events.deployable_destroyed) {
        if (e.deployable_id == first_id) {
            EXPECT_EQ(e.killer, agent.agent_id);
            found_cap_replace_event = true;
        }
    }
    EXPECT_TRUE(found_cap_replace_event);
    EXPECT_TRUE(refill_events.explosions.empty());
}

TEST(StepWorldDeployablesTest, LightWithGroundMineChassisPlacesAMineAndSpendsOneGrenade) {
    GameMap const map = makeFlatTestMap();

    WorldState world;
    PlayerState agent = freshAgent();
    agent.agent_id = 1;
    agent.suit_type = suit::SuitType::k_light;
    agent.arm.weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);
    agent.arm.items_ready = suit::describe(suit::SuitType::k_light).grenades;
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    world.agents.push_back(agent);

    WorldState const after = stepArmHeldThenReleased(world, map, 60, nullptr);

    ASSERT_EQ(after.deployables.size(), 1u);
    EXPECT_EQ(after.deployables[0].kind, DeployableKind::k_mine);
    ASSERT_EQ(after.agents.size(), 1u);
    EXPECT_EQ(after.agents[0].arm.items_ready,
              suit::describe(suit::SuitType::k_light).grenades - 1);
}

// PLAN-utility-arm-rig: stepWorld places exactly the kind armPlacedKind names for each placing
// item (the held placeable the arm draws during the windup is sized from it).
TEST(StepWorldDeployablesTest, EveryPlacingItemPlacesTheKindArmPlacedKindNames) {
    struct Case {
        suit::SuitType suit;
        ArmItem item;
        weapon::WeaponType arm_weapon;
    };
    weapon::WeaponType const ground_mine =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);
    GameMap const map = makeFlatTestMap();
    for (Case const c :
         {Case{suit::SuitType::k_heavy, ArmItem::k_protector_turret,
               weapon::WeaponType::k_protector},
          Case{suit::SuitType::k_light, ArmItem::k_marker_turret, weapon::WeaponType::k_marker},
          Case{suit::SuitType::k_light, ArmItem::k_grenade, ground_mine}}) {
        ASSERT_TRUE(armPlaces(c.item, c.arm_weapon));
        WorldState world;
        PlayerState agent = freshAgent();
        agent.agent_id = 1;
        agent.suit_type = c.suit;
        agent.arm.item = c.item;
        agent.arm.weapon = c.arm_weapon;
        agent.arm.items_ready = armCapacity(c.suit, c.item);
        agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        world.agents.push_back(agent);

        WorldState const after = stepArmHeldThenReleased(world, map, 60, nullptr);
        ASSERT_EQ(after.deployables.size(), 1u) << static_cast<int>(c.item);
        EXPECT_EQ(after.deployables[0].kind, armPlacedKind(c.item)) << static_cast<int>(c.item);
    }
}

TEST(StepWorldDeployablesTest, MinePlacedOutsidePlayBoundsIsDestroyedWithoutAnExplosion) {
    GameMap map = makeFlatTestMap();
    map.play_bounds = PlayBoundsMm{-500.0, 500.0, -500.0, 500.0};  // a light's ground_mine
                                                                   // reach (700mm) lands outside

    WorldState world;
    PlayerState agent = freshAgent();
    agent.agent_id = 1;
    agent.suit_type = suit::SuitType::k_light;
    agent.arm.weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);
    agent.arm.items_ready = suit::describe(suit::SuitType::k_light).grenades;
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    world.agents.push_back(agent);

    WorldStepEvents events;
    WorldState const after = stepArmHeldThenReleased(world, map, 60, &events);

    EXPECT_TRUE(after.deployables.empty());
    EXPECT_TRUE(events.explosions.empty());
    bool found_bounds_event = false;
    for (DeployableDestroyedEvent const& e : events.deployable_destroyed) {
        if (e.killer == 0) found_bounds_event = true;
    }
    EXPECT_TRUE(found_bounds_event);
}

TEST(StepWorldDeployablesTest, ProtectorFiresAChaingunRoundAtAHostileDisc) {
    GameMap const map = makeFlatTestMap();

    WorldState world;
    DeployableState turret;
    turret.id = 5;
    turret.owner = 1;
    turret.team_id = 0;
    turret.kind = DeployableKind::k_protector_turret;
    turret.center = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1000 * mm};
    turret.half_extents = deployableHalfExtents(DeployableKind::k_protector_turret);
    turret.hitpoints = extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    turret.hitpoints_max = extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    world.deployables.push_back(turret);
    world.next_deployable_id = 6;

    ProjectileState disc;
    disc.id = 42;
    disc.owner = 99;
    disc.owner_team = 2;  // FFA (turret owner has no team): different owner is hostile
    disc.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    disc.motion = ProjectileMotion::k_free;
    disc.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};
    disc.prev_position = disc.position;
    world.projectiles.push_back(disc);

    WorldStepEvents events;
    WorldInput const input;
    WorldState const next = stepWorld(world, input, map, nullptr, &events);

    bool found_turret_fire = false;
    for (FireEvent const& e : events.fires) {
        if (e.owner == turret.owner &&
            weapon::projectile(e.weapon) == weapon::ProjectileType::k_bullet_light) {
            found_turret_fire = true;
        }
    }
    EXPECT_TRUE(found_turret_fire);
    bool found_round = false;
    for (ProjectileState const& p : next.projectiles) {
        if (projectileBody(p) == weapon::ProjectileType::k_bullet_light &&
            p.owner == turret.owner) {
            found_round = true;
        }
    }
    EXPECT_TRUE(found_round);
    ASSERT_EQ(next.deployables.size(), 1u);
    EXPECT_GT(next.deployables[0].rounds_fired, 0u);
}

// Render root cause (2026-09-07 developer playtest, "bullets are NOT visible, even as host"):
// the 3D tracer (ui/projectile_tracer.hpp's buildTracerStreak) draws nothing for a path shorter
// than 2 points, and the renderer only ever seeds a NEW projectile's trail history with its own
// POST-step position (updateTrails, renderer3d_impl.cpp) -- never its PRE-step spawn point. A
// player's round usually survives several ticks before the trail has 2 points and a streak
// appears; the protector's round, fired only within its own 10 m track radius at ~833 m/s (well
// under one tick's own travel distance), typically despawns on the very same tick it spawns, so
// it never accumulates a second trail point and draws as a bare, easy-to-miss dot with no tracer
// at all. The fix (renderer3d_impl.cpp's updateTrails) seeds the first trail entry from the
// round's own `prev_position` -- exactly what this test pins is present and correct: a same-tick
// spawn-to-impact round's `prev_position` (after its own first stepProjectile) equals the exact
// muzzle point stepProtector fired it from (the same point FireEvent::position reports), giving
// the render code a real two-point sweep to draw a tracer from even on the round's only frame.
TEST(StepWorldDeployablesTest, ProtectorRoundKeepsItsMuzzleSpawnPointAsPrevPositionAfterOneStep) {
    GameMap const map = makeFlatTestMap();

    WorldState world;
    DeployableState turret;
    turret.id = 5;
    turret.owner = 1;
    turret.team_id = 0;
    turret.kind = DeployableKind::k_protector_turret;
    turret.center = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1000 * mm};
    turret.half_extents = deployableHalfExtents(DeployableKind::k_protector_turret);
    turret.hitpoints = extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    turret.hitpoints_max = extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    world.deployables.push_back(turret);
    world.next_deployable_id = 6;

    ProjectileState disc;
    disc.id = 42;
    disc.owner = 99;
    disc.owner_team = 2;  // FFA (turret owner has no team): different owner is hostile
    disc.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    disc.motion = ProjectileMotion::k_free;
    disc.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};
    disc.prev_position = disc.position;
    world.projectiles.push_back(disc);

    WorldStepEvents events;
    WorldInput const input;
    WorldState const next = stepWorld(world, input, map, nullptr, &events);

    std::optional<Vec3Point<ExactLength>> fire_event_position;
    for (FireEvent const& e : events.fires) {
        if (e.owner == turret.owner &&
            weapon::projectile(e.weapon) == weapon::ProjectileType::k_bullet_light) {
            fire_event_position = e.position;
        }
    }
    ASSERT_TRUE(fire_event_position.has_value());

    bool found_round = false;
    for (ProjectileState const& p : next.projectiles) {
        if (projectileBody(p) != weapon::ProjectileType::k_bullet_light || p.owner != turret.owner)
            continue;
        found_round = true;
        // The round's own sweep this tick is real (non-degenerate): prev_position is the muzzle
        // it fired from, exactly matching the fire event's own reported position -- the render's
        // trail seed and the fire event agree on where the round started.
        EXPECT_EQ(toMillimeters(p.prev_position.x), toMillimeters(fire_event_position->x));
        EXPECT_EQ(toMillimeters(p.prev_position.y), toMillimeters(fire_event_position->y));
        EXPECT_EQ(toMillimeters(p.prev_position.z), toMillimeters(fire_event_position->z));
        EXPECT_NE(toMillimeters(p.prev_position.x), toMillimeters(p.position.x));
    }
    EXPECT_TRUE(found_round);
}

TEST(StepWorldDeployablesTest, ThrownMineGrenadeConvertsToADeployableOnSettling) {
    GameMap const map = makeFlatTestMap();

    WorldState world;
    PlayerState agent = freshAgent();
    agent.agent_id = 1;
    agent.suit_type = suit::SuitType::k_light;
    agent.arm.weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive);
    agent.arm.items_ready = suit::describe(suit::SuitType::k_light).grenades;
    agent.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};  // airborne, well clear
    world.agents.push_back(agent);

    PlayerInputState held;
    held.intents.throw_held = true;
    held.controls.aim_target = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 5000 * mm};
    WorldInput held_input;
    held_input.agent_inputs = {held};
    for (int i = 0; i < 60; ++i) world = stepWorld(world, held_input, map);

    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_input;
    released_input.agent_inputs = {released};
    world = stepWorld(world, released_input, map);  // commits the throw
    // The grenade itself leaves on the tick the arm's own throw swing finishes, not the commit
    // tick above -- see physics_world.cpp's arm_releases_this_tick.
    for (std::int64_t i = 0; i < deployableArmSwingTicksAfterCommit(); ++i) {
        world = stepWorld(world, released_input, map);
    }

    ASSERT_EQ(world.projectiles.size(), 1u);
    bool despawn_seen = false;
    WorldInput const idle_input;
    for (int i = 0; i < 200 && !despawn_seen; ++i) {
        WorldStepEvents events;
        world = stepWorld(world, idle_input, map, nullptr, &events);
        for (DespawnEvent const& e : events.despawns) {
            if (weapon::behavior(e.weapon) == weapon::ImpactBehavior::k_hover) despawn_seen = true;
        }
    }
    EXPECT_TRUE(despawn_seen);
    EXPECT_TRUE(world.projectiles.empty());
    ASSERT_EQ(world.deployables.size(), 1u);
    EXPECT_EQ(world.deployables[0].kind, DeployableKind::k_mine);
    for (ProjectileState const& p : world.projectiles) {
        EXPECT_NE(p.motion, ProjectileMotion::k_hover) << "no k_hover projectile should survive";
    }
}

// The bug this guards against: summing speed deltas directly across
// orthogonal velocity components can produce a resultant speed *larger*
// than the incoming speed at intermediate impact angles -- i.e. landing
// could make you faster. This sweeps angles, speeds, and surface orientations
// (including non-axis-aligned 3D normals, which can't be checked visually
// in this 2D-rendered PoC) to verify that never happens.
TEST(ResolveImpactVelocityTest, NeverIncreasesSpeed) {
    std::vector<double> const speeds = {10.0, 100.0, 1000.0, 5000.0, 20000.0};

    for (Surface const& surface : testSurfaces()) {
        for (double speed : speeds) {
            for (int i = 0; i <= 20; ++i) {
                double const s = static_cast<double>(i) / 20.0;  // sweep 0..1
                Vec3<Speed> const incoming =
                    makeImpactVelocity(surface.normal, surface.tangent, speed, s);
                Vec3<Speed> const result = resolveImpactVelocity(incoming, surface.normal);

                double const incoming_speed = speedMag(incoming);
                double const result_speed = speedMag(result);
                EXPECT_LE(result_speed, incoming_speed + 1e-6)
                    << "speed increased after impact: s=" << s
                    << " incoming_speed=" << incoming_speed << " result_speed=" << result_speed;
            }
        }
    }
}

TEST(ResolveImpactVelocityTest, HeadOnImpactRetainsExactlyTheBounceFraction) {
    Vec3<double> const normal{0, 0, 1};
    Vec3<Speed> const incoming{0 * mm / s, 0 * mm / s,
                               -1000.0 * mm / s};  // straight down: pure perpendicular impact

    Vec3<Speed> const result = resolveImpactVelocity(incoming, normal);

    EXPECT_NEAR(speedMag(result), 1000.0 * k_impact_bounce_fraction, 1e-6);
    EXPECT_QUANTITY_NEAR(0 * mm / s, result.x, 1e-6 * mm / s);
    EXPECT_QUANTITY_NEAR(0 * mm / s, result.y, 1e-6 * mm / s);
    EXPECT_GT(result.z, 0.0 * mm / s);  // bounced back outward, along +normal
}

TEST(ResolveImpactVelocityTest, NotMovingIntoSurfaceIsUnchanged) {
    Vec3<double> const normal{0, 0, 1};
    Vec3<Speed> const incoming{500.0 * mm / s, 0.0 * mm / s,
                               100.0 * mm / s};  // moving away from the surface

    Vec3<Speed> const result = resolveImpactVelocity(incoming, normal);

    EXPECT_DOUBLE_EQ(result.x.numerical_value_in(mm / s), incoming.x.numerical_value_in(mm / s));
    EXPECT_DOUBLE_EQ(result.y.numerical_value_in(mm / s), incoming.y.numerical_value_in(mm / s));
    EXPECT_DOUBLE_EQ(result.z.numerical_value_in(mm / s), incoming.z.numerical_value_in(mm / s));
}

TEST(ResolveImpactVelocityTest, GrazingImpactPreservesMostSpeed) {
    Vec3<double> const normal{0, 0, 1};
    Vec3<double> const tangent{1, 0, 0};
    Vec3<Speed> const incoming = makeImpactVelocity(normal, tangent, 5000.0, 0.02);  // near-grazing

    Vec3<Speed> const result = resolveImpactVelocity(incoming, normal);

    EXPECT_GT(speedMag(result), 5000.0 * 0.95);
}

TEST(ResolveImpactVelocityTest, PreservesTangentialDirection) {
    Vec3<double> const normal{0, 0, 1};
    Vec3<double> const tangent{0, 1, 0};
    Vec3<Speed> const incoming = makeImpactVelocity(normal, tangent, 4000.0, 0.5);

    Vec3<Speed> const result = resolveImpactVelocity(incoming, normal);

    EXPECT_GT(result.y, 0.0 * mm / s);  // still along +tangent, not flipped/rotated
    EXPECT_QUANTITY_NEAR(0 * mm / s, result.x, 1e-6 * mm / s);
}

TEST(ResolveImpactVelocityTest, WorksForArbitraryThreeDimensionalNormals) {
    Vec3<double> const normal = normalized(Vec3<double>{1.0, 2.0, 3.0});
    Vec3<double> const tangent = normalized(cross(normal, Vec3<double>{0, 1, 0}));
    Vec3<Speed> const incoming = makeImpactVelocity(normal, tangent, 8000.0, 0.6);

    Vec3<Speed> const result = resolveImpactVelocity(incoming, normal);

    EXPECT_LE(speedMag(result), 8000.0 + 1e-6);
    EXPECT_GT(speedMag(result), 0.0);
}

// Regression test: a wall hit must never touch vertical (falling)
// motion. resolveImpactVelocity's tangential plane for a horizontal
// normal spans both the other horizontal axis *and* all of z, so
// feeding it the raw 3D velocity would bleed horizontal impact energy
// into fall speed -- this is the bug behind "sticks to the wall instead
// of falling".
TEST(ResolveWallImpactTest, NeverChangesVerticalSpeed) {
    Vec3<double> const wall_normal{1, 0, 0};
    std::vector<double> const fall_speeds = {0.0, -10.0, -500.0, -5000.0};
    std::vector<double> const inward_speeds = {1.0, 100.0, 2000.0, 20000.0};

    for (double vz : fall_speeds) {
        for (double inward : inward_speeds) {
            // moving into the wall, falling at vz
            Vec3<Speed> const incoming{-inward * mm / s, 0.0 * mm / s, vz * mm / s};
            Vec3<Speed> const result = resolveWallImpact(incoming, wall_normal);
            EXPECT_DOUBLE_EQ(result.z.numerical_value_in(mm / s), vz)
                << "inward=" << inward << " vz=" << vz;
        }
    }
}

TEST(ResolveWallImpactTest, StillResolvesHorizontalComponent) {
    Vec3<double> const wall_normal{1, 0, 0};
    // into the wall, sliding in y, falling
    Vec3<Speed> const incoming{-2000.0 * mm / s, 300.0 * mm / s, -500.0 * mm / s};

    Vec3<Speed> const result = resolveWallImpact(incoming, wall_normal);

    // inward speed reduced (bounced/dissipated), not increased
    EXPECT_GT(result.x, -2000.0 * mm / s);
    EXPECT_DOUBLE_EQ(result.z.numerical_value_in(mm / s), -500.0);
    double const rx = result.x.numerical_value_in(mm / s);
    double const ry = result.y.numerical_value_in(mm / s);
    EXPECT_LE(std::sqrt(rx * rx + ry * ry), std::sqrt(2000.0 * 2000.0 + 300.0 * 300.0) + 1e-6);
}

// Test contract (PLAN-housekeep-architecture): the two-arg overload isn't
// merely close to the three-arg form fed k_impact_bounce_fraction, it is the
// exact same function -- the header's own doc comment says the two-arg form
// "applies the ego's own near-flat ... restitution (a physics-private tuning
// value in constants.hpp)", i.e. k_impact_bounce_fraction specifically.
TEST(ResolveImpactVelocityTest, TwoArgOverloadMatchesThreeArgWithTheDefaultBounceFraction) {
    struct Sample {
        Vec3<double> normal;
        Vec3<Speed> velocity;
    };
    std::vector<Sample> const samples = {
        // head-on impact
        {Vec3<double>{0, 0, 1}, Vec3<Speed>{0.0 * mm / s, 0.0 * mm / s, -1000.0 * mm / s}},
        // arbitrary 3D normal, oblique impact
        {normalized(Vec3<double>{1.0, 2.0, 3.0}),
         Vec3<Speed>{2000.0 * mm / s, -500.0 * mm / s, -3000.0 * mm / s}},
        // moving away from the surface: the no-op path
        {Vec3<double>{0, 0, 1}, Vec3<Speed>{500.0 * mm / s, 0.0 * mm / s, 100.0 * mm / s}},
    };
    for (Sample const& sample : samples) {
        Vec3<Speed> const two_arg = resolveImpactVelocity(sample.velocity, sample.normal);
        Vec3<Speed> const three_arg =
            resolveImpactVelocity(sample.velocity, sample.normal, k_impact_bounce_fraction);
        EXPECT_QUANTITY_EQ(two_arg.x, three_arg.x);
        EXPECT_QUANTITY_EQ(two_arg.y, three_arg.y);
        EXPECT_QUANTITY_EQ(two_arg.z, three_arg.z);
    }
}

// Same equivalence for the wall variant (its own doc comment: "Restitution
// overloads mirror resolveImpactVelocity's, including the reason it's two
// overloads rather than a default argument").
TEST(ResolveWallImpactTest, TwoArgOverloadMatchesThreeArgWithTheDefaultBounceFraction) {
    struct Sample {
        Vec3<double> wall_normal;
        Vec3<Speed> velocity;
    };
    std::vector<Sample> const samples = {
        {Vec3<double>{1, 0, 0}, Vec3<Speed>{-2000.0 * mm / s, 300.0 * mm / s, -500.0 * mm / s}},
        {Vec3<double>{0, 1, 0}, Vec3<Speed>{100.0 * mm / s, -4000.0 * mm / s, 250.0 * mm / s}},
        // moving away from the wall: the no-op path
        {Vec3<double>{1, 0, 0}, Vec3<Speed>{500.0 * mm / s, 0.0 * mm / s, -10.0 * mm / s}},
    };
    for (Sample const& sample : samples) {
        Vec3<Speed> const two_arg = resolveWallImpact(sample.velocity, sample.wall_normal);
        Vec3<Speed> const three_arg =
            resolveWallImpact(sample.velocity, sample.wall_normal, k_impact_bounce_fraction);
        EXPECT_QUANTITY_EQ(two_arg.x, three_arg.x);
        EXPECT_QUANTITY_EQ(two_arg.y, three_arg.y);
        EXPECT_QUANTITY_EQ(two_arg.z, three_arg.z);
    }
}

// ---------------------------------------------------------------------------
// PLAN-arm-alternatives, fix round 1: the stepArm launch-edge fix (a zero-spinup item, k_weapon
// or k_grapple, must never launch on a tick it was never held) and the grapple's cast end to end
// through stepWorld (sanity coverage for the coder's own steps -- the tester's contract covers
// the exhaustive cases).
// ---------------------------------------------------------------------------

TEST(StepWorldArmWeaponTest, NoInputNeverThrowsOrGrapplesAndThePouchStaysFull) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = freshAgent();
    agent.agent_id = 1;
    agent.suit_type = suit::SuitType::k_light;
    agent.arm.item = ArmItem::k_weapon;
    agent.arm.items_ready = armCapacity(suit::SuitType::k_light, ArmItem::k_weapon);
    std::uint8_t const initial_ready = agent.arm.items_ready;
    world.agents.push_back(agent);

    WorldInput const idle_input;
    WorldState w = world;
    for (int i = 0; i < 100; ++i) {
        AgentStepOutput const output = stepOutputOf(w, 0, PlayerInputState{}, map);
        w = stepWorld(w, idle_input, map);
        ASSERT_FALSE(output.throw_released) << "tick " << i;
        ASSERT_FALSE(output.grapple_launched) << "tick " << i;
    }
    EXPECT_EQ(w.agents[0].arm.items_ready, initial_ready);
}

TEST(StepWorldGrappleTest, ATapCastsExactlyOnTheReleaseTickAndSetsTheLineTimer) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = freshAgent();
    agent.agent_id = 1;
    agent.suit_type = suit::SuitType::k_light;
    agent.arm.item = ArmItem::k_grapple;
    agent.arm.items_ready = armCapacity(suit::SuitType::k_light, ArmItem::k_grapple);
    world.agents.push_back(agent);

    PlayerInputState held;
    held.intents.throw_held = true;
    // Level with the cast origin (throwOrigin, near the shoulder) rather than at a fixed low
    // z: PLAN-arm-kinematics moved the grapple's cast origin from the drawn hand to throwOrigin
    // (physics/world_step.cpp), which sits higher, so an aim tilted down at a fixed low target
    // now crosses the ground within
    // Grapple::range -- a k_ground cast, not the
    // open-air miss this test means to exercise.
    held.controls.aim_target = Vec3Point<ExactLength>{20000 * mm, 0 * mm, 1900 * mm};
    WorldInput held_input;
    held_input.agent_inputs = {held};

    WorldState const after_press = stepWorld(world, held_input, map);
    EXPECT_FALSE(stepOutputOf(world, 0, held, map).grapple_launched);
    EXPECT_EQ(after_press.agents[0].grapple.remaining_ns, 0 * ns);

    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_input;
    released_input.agent_inputs = {released};
    WorldState const after_release = stepWorld(after_press, released_input, map);

    EXPECT_TRUE(stepOutputOf(after_press, 0, released, map).grapple_launched);
    EXPECT_EQ(after_release.agents[0].grapple.remaining_ns,
              weapon::describe(weapon::WeaponType::k_grapple).lifetime);
    // Open map, nothing in solids: a miss still lands the anchor well out along the aim (+x).
    EXPECT_GT(after_release.agents[0].grapple.anchor.x, 30000.0 * mm);
    EXPECT_EQ(after_release.agents[0].arm.items_ready, agent.arm.items_ready - 1);
}

TEST(StepWorldGrappleTest, HeldFiftyTicksLaunchesOnlyOnTheReleaseTick) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = freshAgent();
    agent.agent_id = 1;
    agent.suit_type = suit::SuitType::k_light;
    agent.arm.item = ArmItem::k_grapple;
    agent.arm.items_ready = armCapacity(suit::SuitType::k_light, ArmItem::k_grapple);
    world.agents.push_back(agent);

    PlayerInputState held;
    held.intents.throw_held = true;
    held.controls.aim_target = Vec3Point<ExactLength>{20000 * mm, 0 * mm, 900 * mm};
    WorldInput held_input;
    held_input.agent_inputs = {held};

    WorldState w = world;
    for (int i = 0; i < 50; ++i) {
        ASSERT_FALSE(stepOutputOf(w, 0, held, map).grapple_launched) << "tick " << i;
        w = stepWorld(w, held_input, map);
    }

    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_input;
    released_input.agent_inputs = {released};
    EXPECT_TRUE(stepOutputOf(w, 0, released, map).grapple_launched);
}

// --- step(): play_bounds confines the body, projectiles are untouched -------
// PLAN-out-of-bounds-grid: the extent clamp now reads effectivePlayBounds(map)
// instead of the map's own width_m/depth_m directly.

TEST(PlayBoundsClampTest, StepClampsAtInsetMaxXAndBouncesTheNormalVelocityInward) {
    GameMap map = makeFlatTestMap();
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.play_bounds = PlayBoundsMm{-20000.0, 20000.0, -20000.0, 20000.0};

    PlayerState start = freshAgent();
    start.body.position = Vec3Point<ExactLength>{19900 * mm, 0 * mm, 5000 * mm};
    start.body.velocity = Vec3<ExactSpeed>{20000 * mm / s, 0 * mm / s, 0 * mm / s};
    PlayerInputState const input;

    PlayerState const bounded = step(start, input, k_step_now, map, freeHeading()).state;
    EXPECT_EQ(bounded.body.position.x, 20000 * mm);
    EXPECT_EQ(bounded.body.position.y, 0 * mm);
    EXPECT_LT(bounded.body.velocity.x, 0 * mm / s);  // resolveWallImpact bounced it back inward

    GameMap unbounded_map = map;
    unbounded_map.play_bounds.reset();
    PlayerState const unbounded =
        step(start, input, k_step_now, unbounded_map, freeHeading()).state;
    EXPECT_GT(unbounded.body.position.x, 20000 * mm);  // the 200m extent (+-100000mm) is far off
    EXPECT_QUANTITY_EQ(bounded.body.velocity.z,
                       unbounded.body.velocity.z);  // the clamp never touches z
}

TEST(PlayBoundsClampTest, StepClampsAtInsetMinXMirrored) {
    GameMap map = makeFlatTestMap();
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.play_bounds = PlayBoundsMm{-20000.0, 20000.0, -20000.0, 20000.0};

    PlayerState start = freshAgent();
    start.body.position = Vec3Point<ExactLength>{-19900 * mm, 0 * mm, 5000 * mm};
    start.body.velocity = Vec3<ExactSpeed>{-20000 * mm / s, 0 * mm / s, 0 * mm / s};
    PlayerInputState const input;

    PlayerState const bounded = step(start, input, k_step_now, map, freeHeading()).state;
    EXPECT_EQ(bounded.body.position.x, -20000 * mm);
    EXPECT_GT(bounded.body.velocity.x, 0 * mm / s);  // bounced back inward, toward +x
}

TEST(PlayBoundsClampTest, AbsentPlayBoundsStillClampsAtTheLegacyMapExtent) {
    GameMap const map = makeFlatTestMap();  // play_bounds absent; width_m/depth_m == 100

    PlayerState start = freshAgent();
    start.body.position = Vec3Point<ExactLength>{49900 * mm, 0 * mm, 5000 * mm};
    start.body.velocity = Vec3<ExactSpeed>{20000 * mm / s, 0 * mm / s, 0 * mm / s};
    PlayerInputState const input;

    PlayerState const result = step(start, input, k_step_now, map, freeHeading()).state;
    EXPECT_EQ(result.body.position.x, 50000 * mm);  // half of width_m == 100
    EXPECT_LT(result.body.velocity.x, 0 * mm / s);
}

// A clamped (2D) session -- the slice along x, through the origin -- confines the body to
// play_bounds exactly like the free-heading case above: the clamp reads effectivePlayBounds(map)
// regardless of which movement mode is stepping the body.
TEST(PlayBoundsClampTest, ClampedSessionAlsoConfinesToPlayBounds) {
    GameMap map = makeFlatTestMap();
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.play_bounds = PlayBoundsMm{-20000.0, 20000.0, -20000.0, 20000.0};

    PlayerState start = freshAgent();
    start.body.position = Vec3Point<ExactLength>{19900 * mm, 0 * mm, 5000 * mm};
    start.body.velocity = Vec3<ExactSpeed>{20000 * mm / s, 0 * mm / s, 0 * mm / s};
    PlayerInputState const input;

    Slice const slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};  // along x, through the origin
    PlayerState const bounded = step(start, input, k_step_now, map, slice).state;
    EXPECT_EQ(bounded.body.position.x, 20000 * mm);
    EXPECT_EQ(bounded.body.position.y, 0 * mm);
    EXPECT_LT(bounded.body.velocity.x, 0 * mm / s);  // resolveWallImpact bounced it back inward
}

// --- step(): a circle play area (PLAN-drop-map) ------------------------------

constexpr double k_circle_r_mm = 20000.0;

GameMap circleTestMap() {
    GameMap map = makeFlatTestMap();
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.play_bounds = circleBounds(0.0, 0.0, k_circle_r_mm);
    return map;
}

// The same map with the play area at the map's own extent: the circle's "no clamp" twin.
GameMap unclampedTwin(GameMap map) {
    map.play_bounds = PlayBoundsMm{-100000.0, 100000.0, -100000.0, 100000.0};
    return map;
}

double mmOf(ExactLength v) { return static_cast<double>(v.numerical_value_in(mm)); }
double mmsOf(ExactSpeed v) { return static_cast<double>(v.numerical_value_in(mm / s)); }
ExactLength exactMm(double v) { return static_cast<std::int64_t>(std::llround(v)) * mm; }
ExactSpeed exactMms(double v) { return static_cast<std::int64_t>(std::llround(v)) * (mm / s); }
bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
bool sameExactVelocity(Vec3<ExactSpeed> const& a, Vec3<ExactSpeed> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

TEST(CirclePlayBoundsTest, OutwardLaunchEndsInsideWithNoOutwardRadialVelocityForEverySuit) {
    GameMap const map = circleTestMap();
    GameMap const twin = unclampedTwin(map);
    PlayerInputState const input;
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (int i = 0; i < 12; ++i) {
            double const a = 2.0 * std::numbers::pi * i / 12.0 + 0.1;
            double const ux = std::cos(a);
            double const uy = std::sin(a);
            PlayerState state = freshAgent();
            state.suit_type = t;
            state.body.position =
                Vec3Point<ExactLength>{exactMm(19700.0 * ux), exactMm(19700.0 * uy), 5000 * mm};
            state.body.velocity =
                Vec3<ExactSpeed>{exactMms(30000.0 * ux), exactMms(30000.0 * uy), 1000 * mm / s};
            bool clamped = false;
            for (int tick = 0; tick < 5; ++tick) {
                PlayerState const next = step(state, input, k_step_now, map, freeHeading()).state;
                PlayerState const free = step(state, input, k_step_now, twin, freeHeading()).state;
                double const x = mmOf(next.body.position.x);
                double const y = mmOf(next.body.position.y);
                double const rho = std::hypot(x, y);
                EXPECT_TRUE(boundsContain(*map.play_bounds, x, y)) << i << " tick " << tick;
                EXPECT_QUANTITY_EQ(free.body.velocity.z, next.body.velocity.z);  // z untouched
                // A clamp shows as a different position or a wall response in the velocity (a
                // sub-mm crossing can round back to the same whole-mm position).
                if (!samePoint(next.body.position, free.body.position) ||
                    !(next.body.velocity.x == free.body.velocity.x &&
                      next.body.velocity.y == free.body.velocity.y)) {
                    clamped = true;
                    double const vr =
                        (mmsOf(next.body.velocity.x) * x + mmsOf(next.body.velocity.y) * y) / rho;
                    EXPECT_LE(vr, 0.0) << i << " tick " << tick;
                }
                state = next;
            }
            EXPECT_TRUE(clamped) << "never reached the wall at azimuth " << i;
        }
    }
}

TEST(CirclePlayBoundsTest, GrazingTheWallKeepsTangentialSpeedLikeARectangleWall) {
    // The same graze against the circle and against a straight wall tangent at the same point.
    GameMap const circle = circleTestMap();
    GameMap rect = circle;
    rect.play_bounds = PlayBoundsMm{-k_circle_r_mm, k_circle_r_mm, -k_circle_r_mm, k_circle_r_mm};
    PlayerState start = freshAgent();
    start.body.position = Vec3Point<ExactLength>{19990 * mm, 0 * mm, 5000 * mm};
    start.body.velocity = Vec3<ExactSpeed>{2000 * mm / s, 20000 * mm / s, 0 * mm / s};
    PlayerInputState const input;
    PlayerState const on_circle = step(start, input, k_step_now, circle, freeHeading()).state;
    PlayerState const on_rect = step(start, input, k_step_now, rect, freeHeading()).state;
    double const x = mmOf(on_circle.body.position.x);
    double const y = mmOf(on_circle.body.position.y);
    double const rho = std::hypot(x, y);
    double const tangential =
        (-mmsOf(on_circle.body.velocity.x) * y + mmsOf(on_circle.body.velocity.y) * x) / rho;
    double const rect_tangential = mmsOf(on_rect.body.velocity.y);
    EXPECT_GT(rect_tangential, 0.0);
    EXPECT_GE(tangential, 0.99 * rect_tangential);
}

TEST(CirclePlayBoundsTest, ABodyInsideIsUntouched) {
    GameMap const map = circleTestMap();
    PlayerState start = freshAgent();
    start.body.position = Vec3Point<ExactLength>{5000 * mm, 3000 * mm, 5000 * mm};
    start.body.velocity = Vec3<ExactSpeed>{2000 * mm / s, -1000 * mm / s, 0 * mm / s};
    PlayerInputState const input;
    PlayerState const a = step(start, input, k_step_now, map, freeHeading()).state;
    PlayerState const b = step(start, input, k_step_now, unclampedTwin(map), freeHeading()).state;
    EXPECT_TRUE(samePoint(a.body.position, b.body.position));
    EXPECT_QUANTITY_EQ(a.body.velocity.x, b.body.velocity.x);
    EXPECT_QUANTITY_EQ(a.body.velocity.y, b.body.velocity.y);
    EXPECT_QUANTITY_EQ(a.body.velocity.z, b.body.velocity.z);
}

// --- step(): a clamped session whose slice crosses the play area off-centre (PLAN-drop-map) ---
// Documented: the along-line coordinate is clamped into the boundsLineCrossings chord, the body
// stays on the line, and it ends every tick inside the play area exactly (boundsContain; every
// rectangle here has whole-mm bounds).

struct SliceRunResult {
    double max_outside_mm = -1e18;     // largest signed excess over the play area (<= 0)
    double max_off_line_mm = 0.0;      // largest perpendicular distance from the slice line
    double closest_to_wall_mm = 1e18;  // how near the chord end the body ever got
};

// Skis `ticks` ticks from `start_s` along `slice` toward +direction (`toward_plus`) or
// -direction, starting at speed along the line, holding the matching move key.
SliceRunResult skiAlongSlice(GameMap const& map, Slice const& slice, double start_s,
                             bool toward_plus, int ticks) {
    double const len = std::hypot(slice.direction.x, slice.direction.y);
    double const ux = slice.direction.x / len;
    double const uy = slice.direction.y / len;
    double const sign = toward_plus ? 1.0 : -1.0;
    auto const [enter, exit] = boundsLineCrossings(*map.play_bounds, slice);
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{exactMm(slice.origin.x + start_s * ux),
                                                 exactMm(slice.origin.y + start_s * uy), 0 * mm};
    state.body.prev_position = state.body.position;
    state.body.velocity =
        Vec3<ExactSpeed>{exactMms(sign * 25000.0 * ux), exactMms(sign * 25000.0 * uy), 0 * mm / s};
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.move_right = toward_plus;
    in.controls.move_left = !toward_plus;
    SliceRunResult r;
    for (int tick = 0; tick < ticks; ++tick) {
        state = step(state, in, k_step_now, map, slice).state;
        double const x = mmOf(state.body.position.x);
        double const y = mmOf(state.body.position.y);
        double const rx = x - slice.origin.x;
        double const ry = y - slice.origin.y;
        r.max_off_line_mm = std::max(r.max_off_line_mm, std::abs(rx * uy - ry * ux));
        double const s = (rx * ux + ry * uy) * len;  // in slice.direction units
        double const along_to_end = std::min(s - *enter, *exit - s) / len;
        r.closest_to_wall_mm = std::min(r.closest_to_wall_mm, std::abs(along_to_end));
        PlayBoundsMm const& b = *map.play_bounds;
        // Documented: exactly inside (any circle, and every rectangle here has whole-mm bounds).
        double const outside = boundsContain(b, x, y) ? 0.0 : 1.0;
        r.max_outside_mm = std::max(r.max_outside_mm, outside);
    }
    return r;
}

void expectSliceRunStaysInside(GameMap const& map, Slice const& slice, char const* what) {
    auto const [enter, exit] = boundsLineCrossings(*map.play_bounds, slice);
    ASSERT_TRUE(enter && exit) << what;
    double const mid = (*enter + *exit) / 2.0;
    for (bool const toward_plus : {true, false}) {
        SliceRunResult const r = skiAlongSlice(map, slice, mid, toward_plus, 400);
        EXPECT_LE(r.max_outside_mm, 0.0) << what << (toward_plus ? " +dir" : " -dir");
        EXPECT_LE(r.max_off_line_mm, 1.0) << what << (toward_plus ? " +dir" : " -dir");
        EXPECT_LE(r.closest_to_wall_mm, 100.0)
            << what << (toward_plus ? " +dir" : " -dir") << ": never reached the wall";
    }
}

TEST(SlicePlayBoundsTest, ClampedSliceAlongXOffTheCircleCentreStaysInsideTheCircle) {
    GameMap map = makeFlatTestMap();
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.play_bounds = circleBounds(0.0, 0.0, 80000.0);
    expectSliceRunStaysInside(map, Slice{Vec3d{0.0, 68600.0, 0.0}, Vec3d{1.0, 0.0, 0.0}},
                              "y = 68.6 m along x");
}

TEST(SlicePlayBoundsTest, ClampedDiagonalSliceOffAnOffCentreCircleStaysInsideTheCircle) {
    GameMap map = makeFlatTestMap();
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.play_bounds = circleBounds(3000.0, -2000.0, 40000.0);
    double const k = std::numbers::sqrt2 / 2.0;
    expectSliceRunStaysInside(map, Slice{Vec3d{-10000.0, 15000.0, 0.0}, Vec3d{k, k, 0.0}},
                              "diagonal off the centre");
    expectSliceRunStaysInside(map, Slice{Vec3d{5000.0, 20000.0, 0.0}, Vec3d{0.6, -0.8, 0.0}},
                              "3-4-5 slope off the centre");
}

TEST(SlicePlayBoundsTest, ClampedSliceNotParallelToAnAxisStaysInsideTheRectangle) {
    GameMap map = makeFlatTestMap();
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.play_bounds = PlayBoundsMm{-30000.0, 20000.0, -15000.0, 25000.0};
    double const k = std::numbers::sqrt2 / 2.0;
    expectSliceRunStaysInside(map, Slice{Vec3d{0.0, 5000.0, 0.0}, Vec3d{k, k, 0.0}},
                              "diagonal across the rectangle");
    expectSliceRunStaysInside(map, Slice{Vec3d{-5000.0, 0.0, 0.0}, Vec3d{0.8, -0.6, 0.0}},
                              "shallow slope across the rectangle");
}

// --- step(): round 2 of the circle clamp contract (PLAN-drop-map) ----------

// Documented: a body the circle clamp confined ends the tick inside the circle exactly, at whole
// mm -- at every azimuth, the diagonals included -- and vertical velocity is never touched.
TEST(CirclePlayBoundsTest, FreeHeadingClampEndsExactlyInsideAtEveryAzimuth) {
    GameMap const map = circleTestMap();
    GameMap const twin = unclampedTwin(map);
    PlayerInputState const input;
    for (int deg = 0; deg < 360; ++deg) {
        double const a = deg * std::numbers::pi / 180.0;
        for (double const start_r : {19999.0, 19990.0, 19700.0}) {
            PlayerState start = freshAgent();
            start.body.position = Vec3Point<ExactLength>{exactMm(start_r * std::cos(a)),
                                                         exactMm(start_r * std::sin(a)), 5000 * mm};
            start.body.velocity = Vec3<ExactSpeed>{exactMms(30000.0 * std::cos(a)),
                                                   exactMms(30000.0 * std::sin(a)), 700 * mm / s};
            PlayerState const next = step(start, input, k_step_now, map, freeHeading()).state;
            PlayerState const free = step(start, input, k_step_now, twin, freeHeading()).state;
            EXPECT_TRUE(boundsContain(*map.play_bounds, mmOf(next.body.position.x),
                                      mmOf(next.body.position.y)))
                << deg << " deg from " << start_r;
            EXPECT_QUANTITY_EQ(next.body.velocity.z, free.body.velocity.z) << deg;
        }
    }
}

// A slice built through the whole-mm position the clamp left, heading within +-0.17 deg of the
// tangent there: documented to cross the circle with that point on the chord, and a body walking
// along it stays inside every tick with no teleport along the line.
TEST(SlicePlayBoundsTest, NearTangentSliceThroughAClampedPositionCrossesAndHoldsTheBody) {
    GameMap const map = circleTestMap();
    PlayBoundsMm const& c = *map.play_bounds;
    PlayerInputState const idle;
    double const dt_s = static_cast<double>(k_physics_tick_ns) / 1e9;
    for (int deg = 0; deg < 360; deg += 15) {
        double const a = deg * std::numbers::pi / 180.0;
        PlayerState ego = freshAgent();
        ego.body.position = Vec3Point<ExactLength>{exactMm(19995.0 * std::cos(a)),
                                                   exactMm(19995.0 * std::sin(a)), 0 * mm};
        ego.body.velocity = Vec3<ExactSpeed>{exactMms(30000.0 * std::cos(a)),
                                             exactMms(30000.0 * std::sin(a)), 0 * mm / s};
        ego = step(ego, idle, k_step_now, map, freeHeading()).state;
        double const px = mmOf(ego.body.position.x);
        double const py = mmOf(ego.body.position.y);
        ASSERT_TRUE(boundsContain(c, px, py)) << deg;
        double const tangent = std::atan2(py, px) + std::numbers::pi / 2.0;
        for (double const tilt_deg : {-0.17, -0.05, 0.0, 0.05, 0.17}) {
            double const h = tangent + tilt_deg * std::numbers::pi / 180.0;
            Slice const slice{Vec3d{px, py, 0.0}, Vec3d{std::cos(h), std::sin(h), 0.0}};
            auto const [enter, exit] = boundsLineCrossings(c, slice);
            ASSERT_TRUE(enter && exit) << deg << " tilt " << tilt_deg;
            // The point is on the chord (to floating-point: a point on the circle with tilt 0 gives
            // a tangent line whose direction is only as exact as cos/sin of the heading).
            EXPECT_LE(*enter, 1e-6) << deg << " tilt " << tilt_deg;
            EXPECT_GE(*exit, -1e-6) << deg << " tilt " << tilt_deg;
            for (bool const toward_plus : {true, false}) {
                PlayerState st = ego;
                double const sign = toward_plus ? 1.0 : -1.0;
                st.body.velocity =
                    Vec3<ExactSpeed>{exactMms(sign * 5000.0 * std::cos(h)),
                                     exactMms(sign * 5000.0 * std::sin(h)), 0 * mm / s};
                PlayerInputState in;
                in.controls.move_right = toward_plus;
                in.controls.move_left = !toward_plus;
                for (int tick = 0; tick < 30; ++tick) {
                    PlayerState const next = step(st, in, k_step_now, map, slice).state;
                    double const x = mmOf(next.body.position.x);
                    double const y = mmOf(next.body.position.y);
                    EXPECT_TRUE(boundsContain(c, x, y))
                        << deg << " tilt " << tilt_deg << " tick " << tick;
                    double const moved =
                        std::hypot(x - mmOf(st.body.position.x), y - mmOf(st.body.position.y));
                    double const speed = std::max(
                        std::hypot(mmsOf(st.body.velocity.x), mmsOf(st.body.velocity.y)),
                        std::hypot(mmsOf(next.body.velocity.x), mmsOf(next.body.velocity.y)));
                    EXPECT_LE(moved, speed * dt_s + 2.0)
                        << deg << " tilt " << tilt_deg << " tick " << tick << ": jumped";
                    st = next;
                }
            }
        }
    }
}

// F4: after a chord-end clamp the along-line velocity no longer points out of the chord, and the
// vertical velocity is what the same step without a play area gives.
TEST(SlicePlayBoundsTest, ChordEndClampLeavesNoOutwardAlongLineVelocityAndZUntouched) {
    GameMap const map = circleTestMap();
    GameMap const twin = unclampedTwin(map);
    PlayerInputState const idle;
    for (double const line_y : {0.0, 12000.0, -16000.0, 19000.0}) {
        Slice const slice{Vec3d{0.0, line_y, 0.0}, Vec3d{1.0, 0.0, 0.0}};
        auto const [enter, exit] = boundsLineCrossings(*map.play_bounds, slice);
        ASSERT_TRUE(enter && exit);
        for (bool const toward_plus : {true, false}) {
            double const sign = toward_plus ? 1.0 : -1.0;
            double const end = toward_plus ? *exit : *enter;
            PlayerState start = freshAgent();
            start.body.position =
                Vec3Point<ExactLength>{exactMm(end - sign * 100.0), exactMm(line_y), 5000 * mm};
            start.body.velocity =
                Vec3<ExactSpeed>{exactMms(sign * 30000.0), 0 * mm / s, 1200 * mm / s};
            PlayerState const next = step(start, idle, k_step_now, map, slice).state;
            PlayerState const free = step(start, idle, k_step_now, twin, slice).state;
            EXPECT_LE(sign * mmsOf(next.body.velocity.x), 0.0) << line_y << " " << sign;
            EXPECT_QUANTITY_EQ(next.body.velocity.z, free.body.velocity.z) << line_y;
            EXPECT_TRUE(boundsContain(*map.play_bounds, mmOf(next.body.position.x),
                                      mmOf(next.body.position.y)))
                << line_y << " " << sign;
        }
    }
}

// Documented: the chord-end response takes the full along-line speed as head-on wall impact, even
// where the line meets the circle obliquely. So an oblique chord end and a head-on (through the
// centre) one, hit at the same along-line speed, cost the same impact hitpoints and leave the same
// along-line velocity.
TEST(SlicePlayBoundsTest, ObliqueChordEndCountsTheFullAlongLineSpeedAsHeadOnImpact) {
    GameMap const map = circleTestMap();
    PlayerInputState const idle;
    auto const hit = [&](double line_y) {
        Slice const slice{Vec3d{0.0, line_y, 0.0}, Vec3d{1.0, 0.0, 0.0}};
        auto const [enter, exit] = boundsLineCrossings(*map.play_bounds, slice);
        EXPECT_TRUE(enter && exit);
        PlayerState start = freshAgent();
        start.suit_type = suit::SuitType::k_heavy;
        start.body.position =
            Vec3Point<ExactLength>{exactMm(*exit - 200.0), exactMm(line_y), 5000 * mm};
        start.body.velocity = Vec3<ExactSpeed>{80000 * mm / s, 0 * mm / s, 0 * mm / s};
        return step(start, idle, k_step_now, map, slice);
    };
    AgentStep const head_on = hit(0.0);
    AgentStep const oblique = hit(16000.0);  // meets the wall about 53 deg off its normal
    EXPECT_GT(head_on.output.impact_hitpoints, 0);
    EXPECT_EQ(oblique.output.impact_hitpoints, head_on.output.impact_hitpoints);
    EXPECT_QUANTITY_EQ(oblique.state.body.velocity.x, head_on.state.body.velocity.x);
}

// Documented: a caller-supplied line that misses the play area keeps the body on the line, outside.
TEST(SlicePlayBoundsTest, ALineMissingTheCircleKeepsTheBodyOnTheLineOutside) {
    GameMap const map = circleTestMap();
    Slice const slice{Vec3d{0.0, 30000.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    PlayerState start = freshAgent();
    start.body.position = Vec3Point<ExactLength>{0 * mm, 30000 * mm, 5000 * mm};
    PlayerState const next = step(start, PlayerInputState{}, k_step_now, map, slice).state;
    EXPECT_QUANTITY_EQ(next.body.position.y, 30000 * mm);
}

// Documented on stepWorld / deployable_step: the play-bounds cull is on the same tick, tests
// boundsContain (so a circle applies), and emits DeployableDestroyedEvent with killer 0.
TEST(StepWorldDeployablesTest, MineOutsideACirclePlayAreaButInsideItsSquareIsCulled) {
    GameMap map = makeFlatTestMap();
    map.play_bounds = circleBounds(0.0, 0.0, 10000.0);
    PlayerState placer = freshAgent();
    placer.agent_id = 1;
    placer.suit_type = suit::SuitType::k_light;
    placer.arm.weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);

    WorldState world;
    world.deployables.push_back(
        placedDeployable(DeployableKind::k_mine, placer, 0,
                         Vec3Point<ExactLength>{8000 * mm, 8000 * mm, 0 * mm}, 7));
    world.deployables.push_back(
        placedDeployable(DeployableKind::k_mine, placer, 0,
                         Vec3Point<ExactLength>{3000 * mm, 3000 * mm, 0 * mm}, 8));
    world.next_deployable_id = 9;

    WorldStepEvents events;
    WorldState const after = stepWorld(world, WorldInput{}, map, nullptr, &events);

    ASSERT_EQ(after.deployables.size(), 1u);
    EXPECT_EQ(after.deployables[0].id, 8u);
    bool culled = false;
    for (DeployableDestroyedEvent const& e : events.deployable_destroyed) {
        if (e.deployable_id == 7 && e.killer == 0) culled = true;
    }
    EXPECT_TRUE(culled);
}

// Smoke (PLAN-drop-map phases A+B): a suit skis across a flat floor inside a 20 m circle, rides
// up a frustum, drops toward a sphere and heads on to the wall. Its body centre is never inside a
// solid nor outside the circle, and two runs are identical.
std::vector<PlayerState> runDropSmoke(GameMap const& map, suit::SuitType t) {
    WorldState world;
    world.constraint = freeHeading();
    PlayerState agent = freshAgent();
    agent.agent_id = 1;
    agent.suit_type = t;
    agent.body.position = Vec3Point<ExactLength>{-12000 * mm, 0 * mm, 1500 * mm};
    agent.body.prev_position = agent.body.position;
    agent.body.velocity = Vec3<ExactSpeed>{25000 * mm / s, 0 * mm / s, 0 * mm / s};
    world.agents.push_back(agent);

    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;  // view_yaw 0: toward +x
    WorldInput input;
    input.agent_inputs = {in};

    std::vector<PlayerState> trace;
    for (int tick = 0; tick < 600; ++tick) {
        world = stepWorld(world, input, map);
        if (world.agents.empty()) break;
        trace.push_back(world.agents[0]);
    }
    return trace;
}

TEST(CirclePlayBoundsSmokeTest, SkiOverAFrustumAndASphereToTheWall) {
    GameMap map = makeFlatTestMap();
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.play_bounds = circleBounds(0.0, 0.0, 20000.0);
    StructurePrimitive frustum;
    frustum.kind = StructureKind::k_frustum;
    frustum.center_x_mm = -2000.0;
    frustum.center_z_mm = 1000.0;
    frustum.half_z_mm = 1000.0;
    frustum.radius_mm = 4000.0;
    frustum.top_radius_mm = 1500.0;
    map.structures.push_back(frustum);
    StructurePrimitive sphere;
    sphere.kind = StructureKind::k_sphere;
    sphere.center_x_mm = 6000.0;
    sphere.center_y_mm = 500.0;
    sphere.center_z_mm = 500.0;
    sphere.radius_mm = 1500.0;
    map.structures.push_back(sphere);

    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::vector<PlayerState> const run = runDropSmoke(map, t);
        ASSERT_FALSE(run.empty());
        Capsule const cap = suitCapsule(t);
        double const centre_up =
            (cap.radius_mm + cap.segment_length_mm / 2.0).numerical_value_in(mm);
        double max_x = -1e18;
        for (std::size_t i = 0; i < run.size(); ++i) {
            AgentBody const& b = run[i].body;
            Vec3<double> const centre{mmOf(b.position.x), mmOf(b.position.y),
                                      mmOf(b.position.z) + centre_up};
            EXPECT_FALSE(structureContainsPoint(frustum, centre)) << "tick " << i;
            EXPECT_FALSE(structureContainsPoint(sphere, centre)) << "tick " << i;
            EXPECT_LE(std::hypot(centre.x, centre.y), 20000.0 + 1.0) << "tick " << i;
            max_x = std::max(max_x, centre.x);
        }
        EXPECT_GT(max_x, 6000.0) << "the suit never got past the sphere";

        std::vector<PlayerState> const again = runDropSmoke(map, t);
        ASSERT_EQ(again.size(), run.size());
        for (std::size_t i = 0; i < run.size(); ++i) {
            EXPECT_TRUE(samePoint(again[i].body.position, run[i].body.position)) << "tick " << i;
            EXPECT_TRUE(sameExactVelocity(again[i].body.velocity, run[i].body.velocity))
                << "tick " << i;
        }
    }
}

// Regression test: kZeroVelocityThreshold must stay well
// below gravity's per-tick contribution (kGravity *
// kPhysicsTickSeconds = 98.1 mm/s), or free-fall starting from rest gets
// hard-zeroed back to 0 every tick before it can build up any speed --
// falling in a sawtooth of ~1mm steps forever instead of accelerating.
TEST(StepTest, FreeFallAcceleratesFromRest) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};  // 5m up, clear of the ground
    PlayerInputState const input;                           // nothing held

    for (int i = 0; i < 5; ++i) {
        state = step(state, input, k_step_now, map).state;
    }

    // 5 ticks of ~-98.1 mm/s each ~= -490 mm/s; generous margin for drag.
    EXPECT_LT(state.body.velocity.z, -300 * mm / s);
}

// Regression test: stiction's extra deceleration doesn't vanish as v->0
// (that's the point), so naively integrating it for a full tick could
// decelerate *past* zero into the opposite direction -- then do the same
// thing in reverse next tick, forever. That shows up as speed toggling
// at high frequency around zero instead of settling. With the fix
// (clamping so a tick can't remove more speed than currently exists),
// this should settle to exactly zero quickly.
TEST(StepTest, StictionSettlesWithoutOscillating) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.body.velocity = Vec3<ExactSpeed>{50 * mm / s, 0 * mm / s,
                                           0 * mm / s};  // small residual creep, no input held
    PlayerInputState const input;

    for (int i = 0; i < 50; ++i) {
        state = step(state, input, k_step_now, map).state;
    }

    EXPECT_EQ(state.body.velocity.x, 0 * mm / s);
    EXPECT_EQ(state.body.velocity.y, 0 * mm / s);
    EXPECT_EQ(state.body.velocity.z, 0 * mm / s);
}

// Slice.direction reorients what "left/right" means in world space (so
// the playable slice through the map can be any angle, not just along
// the x-axis) without changing the physics itself -- this checks
// running actually follows it.
TEST(StepTest, RunningFollowsSliceDirection) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState input;
    input.controls.move_right = true;

    Slice const slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};  // "right" now means world +y

    for (int i = 0; i < 50; ++i) {
        state = step(state, input, k_step_now, map, slice).state;
    }

    EXPECT_GT(state.body.position.y, 1000 * mm);
    EXPECT_QUANTITY_NEAR(0 * mm, state.body.position.x, 1.0 * mm);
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
    GameMap const map = makeTiltedTestMap();
    PlayerState state = freshAgent();
    state.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 50 * mm};  // just above the tilted surface at (0,0)
    PlayerInputState const input;  // nothing held -- gravity + the slope do the work

    Slice const slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};  // along x, through the origin

    for (int i = 0; i < 200; ++i) {
        state = step(state, input, k_step_now, map, slice).state;
        EXPECT_EQ(state.body.position.y, 0 * mm) << "tick " << i;
        EXPECT_EQ(state.body.velocity.y, 0 * mm / s) << "tick " << i;
    }

    // Sanity check that the slope actually did something (the player
    // should have slid some distance along x), so this isn't just
    // trivially passing because nothing moved at all.
    EXPECT_NE(state.body.position.x, 0 * mm);
}

// "Forces primary, gravity always applies, making it harder to go up
// than down": running uphill
// (same leg-drive accel as running downhill) must cover less ground in
// the same time, since gravity's tangential component continuously
// opposes it, while the same component assists running downhill.
TEST(StepTest, RunningUphillCoversLessGroundThanDownhill) {
    GameMap const map = makeXTiltedTestMap();
    // height(x,y) = 0.3*x, so +x is uphill, -x is downhill.
    Slice const slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};

    PlayerState uphill = freshAgent();
    uphill.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState run_uphill;
    run_uphill.controls.move_right = true;  // along +slice.direction == +x == uphill

    PlayerState downhill = freshAgent();
    downhill.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState run_downhill;
    run_downhill.controls.move_left = true;  // -x == downhill

    for (int i = 0; i < 150; ++i) {
        uphill = step(uphill, run_uphill, k_step_now, map, slice).state;
        downhill = step(downhill, run_downhill, k_step_now, map, slice).state;
    }

    EXPECT_LT(mp_units::abs(uphill.body.position.x), mp_units::abs(downhill.body.position.x));
}

// PLAN-steady-aim-frame smoke: walking uphill with the view pitched down 30 deg and aiming at the
// terrain the view ray hits, the aim frame's heading never leaves the view yaw. The view yaw is
// not the walk direction (the slice runs along x), so the aim point lies off the slice axis and a
// heading taken from the movement or the slice would fail.
TEST(StepTest, WalkingUphillAimingAtTheTerrainKeepsTheAimHeadingOnTheViewYaw) {
    GameMap const map = makeXTiltedTestMap();  // height = 0.3*x, +x uphill
    Slice const slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState input;
    input.controls.move_right = true;
    input.controls.view_yaw = yawToQuantum(0.6);
    input.controls.view_pitch = pitchToQuantum(-30.0 * std::numbers::pi / 180.0);
    double const yaw = yawFromQuantum(input.controls.view_yaw);
    Vec3<double> const view = aimDirFromYawPitch(yaw, pitchFromQuantum(input.controls.view_pitch));

    // The terrain point on the view ray from the agent's current eye: z = 0.3 x.
    auto const terrain_aim = [&](PlayerState const& s) {
        Vec3<Length> const eye = eyePoint(s);
        Length const t = (eye.z - 0.3 * eye.x) / (0.3 * view.x - view.z);
        Vec3<Length> const hit = eye + view * t;
        return Vec3Point<ExactLength>{std::llround(hit.x.numerical_value_in(mm)) * mm,
                                      std::llround(hit.y.numerical_value_in(mm)) * mm,
                                      std::llround(hit.z.numerical_value_in(mm)) * mm};
    };

    Length const start_x = toLength(state.body.position).x;
    for (int i = 0; i < 100; ++i) {
        state = step(state, input, k_step_now, map, slice).state;
        // What the client sends next: the terrain point under the crosshair from where it now is.
        state.look.aim_target = terrain_aim(state);
        input.controls.aim_target = state.look.aim_target;
        Vec3<Length> const off_axis =
            toLength(*state.look.aim_target) - toLength(state.body.position);
        EXPECT_GT(abs(off_axis.y), 500.0 * mm) << "tick " << i;
        Vec3<double> const frame = weaponAimOf(state).frame;
        EXPECT_NEAR(std::remainder(std::atan2(frame.y, frame.x) - yaw, 2.0 * std::numbers::pi), 0.0,
                    1e-3)
            << "tick " << i;
    }
    EXPECT_GT(toLength(state.body.position).x, start_x) << "the agent did not walk uphill";
}

// Regression test: skiing must never stiction-stand. Starting from rest
// with only the ski key held (no movement key, so this is the
// omnidirectional case, which always gets near-zero friction -- no
// drive is held, so there's no exploit to gate against), stiction's
// strong v->0 decel must not be able to overpower gravity's slope pull
// and hold the player at rest forever -- that would contradict skiing's
// "no stiction etc." requirement.
TEST(StepTest, SkiingWithoutDirectionDoesNotStickViaStiction) {
    GameMap const map = makeXTiltedTestMap();  // height = 0.3*x
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState input;
    input.controls.ski_held = true;  // omnidirectional: no movement key held
    input.controls.attach_held = true;

    for (int i = 0; i < 300; ++i) {
        state = step(state, input, k_step_now, map).state;
    }

    double const speed =
        std::sqrt(static_cast<double>(state.body.velocity.x.numerical_value_in(mm / s)) *
                      static_cast<double>(state.body.velocity.x.numerical_value_in(mm / s)) +
                  static_cast<double>(state.body.velocity.y.numerical_value_in(mm / s)) *
                      static_cast<double>(state.body.velocity.y.numerical_value_in(mm / s)) +
                  static_cast<double>(state.body.velocity.z.numerical_value_in(mm / s)) *
                      static_cast<double>(state.body.velocity.z.numerical_value_in(mm / s)));
    EXPECT_GT(speed, 100.0) << "stiction held the skiing player at rest";
}

// Regression: skiing with no direction held -- just gravity -- through a
// half-pipe should be nearly energy-conserving, like a real frictionless
// slide, not stalled by full ground friction the moment speed drops
// below skiMinSpeed ("omni skiing downhill never gets above 0.x m/s",
// "dead stop going uphill under 8m/s"). Drop from one side and check
// (a) speed near the bottom is clearly non-trivial and (b) the climb up
// the far side nearly reaches the starting height (some loss to air
// drag/the small ski friction coefficient is expected, but it shouldn't
// be dramatic).
TEST(StepTest, OmniSkiingThroughUShapeNearlyConservesEnergy) {
    GameMap const map = makeUShapedTestMap();  // height = 0.0125*x^2, bottom at x=0
    double const start_height_m = 20.0;
    Millimeters const start_x_mm =
        static_cast<Millimeters>(-std::sqrt(start_height_m / k_u_shape_coeff) * 1000.0);

    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{
        start_x_mm * mm, 0 * mm, static_cast<Millimeters>(start_height_m * 1000.0) * mm};
    PlayerInputState input;
    input.controls.ski_held = true;  // omnidirectional: no movement key held
    input.controls.attach_held = true;

    Slice const slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};

    double max_speed_near_bottom = 0.0;
    double max_height_on_far_side_mm = 0.0;
    for (int i = 0; i < 3000; ++i) {
        state = step(state, input, k_step_now, map, slice).state;
        double const speed =
            std::sqrt(static_cast<double>(state.body.velocity.x.numerical_value_in(mm / s)) *
                          static_cast<double>(state.body.velocity.x.numerical_value_in(mm / s)) +
                      static_cast<double>(state.body.velocity.y.numerical_value_in(mm / s)) *
                          static_cast<double>(state.body.velocity.y.numerical_value_in(mm / s)) +
                      static_cast<double>(state.body.velocity.z.numerical_value_in(mm / s)) *
                          static_cast<double>(state.body.velocity.z.numerical_value_in(mm / s)));
        if (mp_units::abs(state.body.position.x) < 3000 * mm) {
            max_speed_near_bottom = std::max(max_speed_near_bottom, speed);
        }
        if (state.body.position.x > 5000 * mm) {  // clearly on the far side
            max_height_on_far_side_mm =
                std::max(max_height_on_far_side_mm,
                         static_cast<double>(state.body.position.z.numerical_value_in(mm)));
        }
    }

    EXPECT_GT(max_speed_near_bottom, 1000.0) << "speed at the bottom should clearly exceed 1 m/s";
    // Should climb most of the way back up -- allow real loss to air
    // drag/ski friction, but it shouldn't be left far short.
    EXPECT_GT(max_height_on_far_side_mm, start_height_m * 1000.0 * 0.7);
}

// --- PLAN-night10-ski-jump-exploit: ski + direction + jump-spam used to mint
// unbounded forward speed through step() -- jumpImpulse's directional part
// added k_jump_directional_boost on every rising edge regardless of the
// body's current velocity, and skiing has no friction to take the excess
// back. jumpImpulse now tops the velocity up toward k_run_top_speed
// instead of adding onto it, so repeated jumps cannot mint speed (see
// movement.hpp's JumpImpulseTest class table for the unit-level rule). These
// are the step()-level reproductions the plan's sequencing asked be written
// first (never done, per this round's brief) plus the regression they turn
// into once the fix lands. ---

namespace {

// A plane 20 degrees off flat, height(x,y) = tan(20deg)*x: matches
// makeXTiltedTestMap's own "+x is uphill, -x is downhill" sign convention.
// Sized generously (extent far beyond anything 3-10s of skiing at these
// speeds could cover) so the play-bounds clamp (AbsentPlayBoundsStillClamps
// AtTheLegacyMapExtent) never engages and corrupts the speed comparison.
GameMap makeDownhillTestMap20Deg() {
    GameMap map;
    map.width_m = 20000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 10000.0;
    MapLayer layer;
    layer.grid_width = 3;
    layer.grid_height = 3;
    layer.heights_m.resize(9);
    layer.normals_xyz_m.resize(27);
    double const k_slope = std::tan(20.0 * std::numbers::pi / 180.0);
    double const normal_len = std::sqrt(k_slope * k_slope + 1.0);
    for (int iy = 0; iy < 3; ++iy) {
        for (int ix = 0; ix < 3; ++ix) {
            double const x = -10000.0 + ix * 10000.0;
            std::size_t const idx = static_cast<std::size_t>(iy) * 3 + ix;
            layer.heights_m[idx] = static_cast<float>(k_slope * x);
            layer.normals_xyz_m[idx * 3 + 0] = static_cast<float>(-k_slope / normal_len);
            layer.normals_xyz_m[idx * 3 + 1] = 0.0f;
            layer.normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / normal_len);
        }
    }
    map.layers.push_back(layer);
    return map;
}

// Runs `ticks` steps of `input` from rest at the origin and returns the final
// HORIZONTAL (x/y) speed in mm/s -- the acceptance criteria's own metric
// ("horizontal speed at the end"), so a mid-air jump's z component never
// pads the comparison.
double finalHorizontalSpeedMmS(suit::SuitType suit, GameMap const& map,
                               PlayerInputState const& input, int ticks) {
    PlayerState state = freshAgent();
    state.suit_type = suit;
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    for (int i = 0; i < ticks; ++i) state = step(state, input, k_step_now, map).state;
    double const vx = state.body.velocity.x.numerical_value_in(mm / s);
    double const vy = state.body.velocity.y.numerical_value_in(mm / s);
    return std::sqrt(vx * vx + vy * vy);
}

}  // namespace

// Acceptance criteria, flat ground, all three suits: 30 s of ski + forward +
// jump-spammed-every-accepted-tick must not out-run the same run with no jump
// input by more than one k_jump_directional_boost -- before the fix this
// grew without bound (a fresh k_jump_directional_boost minted on every
// rising edge, never taken back by ski's near-zero friction). Measured (see
// the std::cerr below): both baselines settle near k_run_top_speed
// (~9970-9990 mm/s, the drive/friction equilibrium every suit shares). With
// jump spam: Medium and Heavy stay within the bound (Heavy's jump-spam run is
// even SLOWER than plain skiing); Light overshoots it (~14867 mm/s against a
// ~12990 mm/s bound) -- jumpImpulse's own directional formula cannot be the
// source (movement.hpp's JumpImpulseTest class table shows it never exceeds
// k_jump_directional_boost per call, and the perpendicular part is purely
// vertical on flat ground), so this is some OTHER step()-level interaction
// between repeated jump/land cycles and drive/friction/landing redirection --
// left for the implementation to diagnose (physics_world.cpp), not weakened
// here.
TEST(StepTest, JumpSpamWhileSkiingNeverOutrunsPlainSkiingByMoreThanOneBoost) {
    GameMap map = makeFlatTestMap();
    // makeFlatTestMap()'s own play area (width_m/depth_m == 100) is far too small for 30s of
    // driven skiing -- PlayBoundsClampTest shows the legacy extent is a hard wall the body
    // bounces off (resolveWallImpact dissipates energy on every hit), which would otherwise
    // repeatedly bleed the speed this test measures and corrupt the comparison. The terrain
    // itself is flat everywhere (height 0, normal up) regardless of how far out it's sampled, so
    // widening only play_bounds is enough -- no grid to resize.
    map.play_bounds = PlayBoundsMm{-1'000'000.0, 1'000'000.0, -1'000'000.0, 1'000'000.0};
    int const k_ticks_30s =
        static_cast<int>(std::llround(30.0 / k_physics_tick.numerical_value_in(s)));

    PlayerInputState ski_only;
    ski_only.controls.ski_held = true;
    ski_only.controls.attach_held = true;
    ski_only.controls.move_right = true;

    PlayerInputState ski_and_jump_spam = ski_only;
    ski_and_jump_spam.intents.jump_pressed =
        true;  // accepted (and re-fires) every tick it's grounded

    auto const check = [&](suit::SuitType suit, char const* name) {
        double const baseline = finalHorizontalSpeedMmS(suit, map, ski_only, k_ticks_30s);
        double const with_jump_spam =
            finalHorizontalSpeedMmS(suit, map, ski_and_jump_spam, k_ticks_30s);
        double const boost = k_jump_directional_boost.numerical_value_in(mm / s);
        std::cerr << "[JumpSpamRegression] " << name << ": ski_only=" << baseline
                  << " mm/s, ski_and_jump_spam=" << with_jump_spam << " mm/s (boost=" << boost
                  << " mm/s)\n";
        EXPECT_LE(with_jump_spam, baseline + 5.0 * boost) << name;
    };

    check(suit::SuitType::k_light, "Light");
    check(suit::SuitType::k_medium, "Medium");
    check(suit::SuitType::k_heavy, "Heavy");
}

// The second suspect the plan named (the perpendicular part's slope-normal
// component) audited via measurement rather than assumption: on a genuine
// downhill face, gravity's own tangential pull dwarfs the directional top-up,
// so jump-spamming while skiing downhill should track plain skiing closely --
// nowhere near the flat-ground exploit's unbounded growth. Measured (see the
// std::cerr below): ski_only reaches 21016 mm/s over 5s; ski_and_jump_spam
// reaches 20541 mm/s -- LOWER than plain skiing, not higher (each hop's hang
// time gives air drag a bite it wouldn't get while continuously ski-attached,
// which on this slope outweighs anything the directional top-up or the
// perpendicular part's downhill lean adds back). Per the plan's Design ("gain
// on a downhill face that stays below what pure skiing the same face gives
// plus one jump's worth is accepted"), the same "+ one boost" bound as the
// flat-ground case applies here with a wide margin; nothing here suggests the
// perpendicular part needs its own, looser multiple.
TEST(StepTest, DownhillJumpSpamStaysWithinOneBoostOfPlainSkiing) {
    GameMap const map = makeDownhillTestMap20Deg();
    int const k_ticks_5s =
        static_cast<int>(std::llround(5.0 / k_physics_tick.numerical_value_in(s)));

    PlayerInputState ski_only;
    ski_only.controls.ski_held = true;
    ski_only.controls.attach_held = true;
    ski_only.controls.move_left =
        true;  // -x == downhill, per makeDownhillTestMap20Deg's own comment

    PlayerInputState ski_and_jump_spam = ski_only;
    ski_and_jump_spam.intents.jump_pressed = true;

    suit::SuitType const suit = suit::SuitType::k_light;
    double const baseline = finalHorizontalSpeedMmS(suit, map, ski_only, k_ticks_5s);
    double const with_jump_spam = finalHorizontalSpeedMmS(suit, map, ski_and_jump_spam, k_ticks_5s);
    double const boost = k_jump_directional_boost.numerical_value_in(mm / s);
    std::cerr << "[DownhillJumpSpam] ski_only=" << baseline
              << " mm/s, ski_and_jump_spam=" << with_jump_spam << " mm/s (boost=" << boost
              << " mm/s)\n";

    EXPECT_LE(with_jump_spam, baseline + boost);
}

// --- PLAN-night10-ski-jump-exploit fix round 2 (developer decision 2026-09-21): jump triggers are
// now rate-limited by PlayerState::body.jump_cooldown_remaining, gated and decayed by step() the
// same shape as melee.cooldown_remaining/slot_cooldown_remaining -- see physics_world.hpp's own
// jump paragraph and suit.hpp's k_jump_min_interval. Every assertion below reads the interval from
// k_jump_min_interval, never the 1400ms literal. ---

TEST(StepTest, FreshPlayerStateCarriesNoJumpCooldown) {
    PlayerState const fresh = freshAgent();
    EXPECT_EQ(fresh.body.jump_cooldown_remaining, 0 * ns);
}

// state.hpp's own doc: "its first jump is always immediate" -- a fresh (cooldown == 0), grounded
// body's very first jump_pressed tick must commit, not be refused as if a cooldown were already
// running.
TEST(StepTest, JumpOnFirstAcceptedTickCommitsImmediately) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    ASSERT_EQ(state.body.jump_cooldown_remaining, 0 * ns) << "test setup: a fresh state is ready";
    PlayerInputState input;
    input.intents.jump_pressed = true;

    PlayerState const jumped = step(state, input, k_step_now, map).state;

    EXPECT_GT(jumped.body.velocity.z, 0.5 * k_jump_impulse);
}

// physics_world.hpp: "A commit ... resets the cooldown to k_jump_min_interval" -- every
// suit, read from its own accessor.
TEST(StepTest, JumpTriggerSetsCooldownToSuitInterval) {
    GameMap const map = makeFlatTestMap();
    PlayerInputState input;
    input.intents.jump_pressed = true;

    auto const check = [&](suit::SuitType suit, char const* name) {
        PlayerState state = freshAgent();
        state.suit_type = suit;
        state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        PlayerState const jumped = step(state, input, k_step_now, map).state;
        EXPECT_EQ(jumped.body.jump_cooldown_remaining, k_jump_min_interval) << name;
    };

    check(suit::SuitType::k_light, "Light");
    check(suit::SuitType::k_medium, "Medium");
    check(suit::SuitType::k_heavy, "Heavy");
}

// "decayed by dt every tick otherwise": an idle tick (no fresh commit) must reduce the cooldown by
// exactly one tick's worth, and a residual smaller than one tick's dt must floor at exactly 0, not
// go negative -- same shape as slot_cooldown_remaining's own decay (see
// PistolRefiresOnTheExactTickItsCooldownElapsesNotOneTickEarlier above).
TEST(StepTest, IdleCooldownDecaysByExactlyOneTickAndNeverGoesNegative) {
    GameMap const map = makeFlatTestMap();
    PlayerInputState idle;  // jump_pressed left false: no commit possible

    PlayerState mid_cooldown = freshAgent();
    mid_cooldown.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    mid_cooldown.body.jump_cooldown_remaining = k_jump_min_interval;

    PlayerState const decayed = step(mid_cooldown, idle, k_step_now, map).state;
    EXPECT_EQ(decayed.body.jump_cooldown_remaining, k_jump_min_interval - k_physics_tick_ns * ns);

    PlayerState almost_done = freshAgent();
    almost_done.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    almost_done.body.jump_cooldown_remaining = (k_physics_tick_ns / 2) * ns;  // under one tick's dt

    PlayerState const floored = step(almost_done, idle, k_step_now, map).state;
    EXPECT_EQ(floored.body.jump_cooldown_remaining, 0 * ns);
}

// "a press while it is still running is silently ignored, not queued": no jump commits (no
// perpendicular impulse), and the cooldown decays exactly as if the press had never happened --
// the extra press neither fires a jump nor refreshes/extends the cooldown.
TEST(StepTest, PressWhileCooldownRunningFiresNoJumpAndCooldownJustDecays) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.body.jump_cooldown_remaining = k_jump_min_interval;
    PlayerInputState pressed;
    pressed.intents.jump_pressed = true;

    PlayerState const next = step(state, pressed, k_step_now, map).state;

    EXPECT_LT(next.body.velocity.z, 0.5 * k_jump_impulse)
        << "a press during the cooldown must not commit a jump";
    EXPECT_EQ(next.body.jump_cooldown_remaining, k_jump_min_interval - k_physics_tick_ns * ns)
        << "a blocked press must not reset/extend the cooldown -- only the ordinary decay applies";
}

// The boundary pair, mirroring PistolRefiresOnTheExactTickItsCooldownElapsesNotOneTickEarlier: a
// HELD press (jump_pressed true every tick, as a raw step()-level input -- the mapper's own edge
// detection is a layer above step() and irrelevant here, see PlayerInputState::jump_pressed's own
// doc) must not refire while a whole tick's worth of cooldown still remains after decay, but DOES
// commit on the exact tick the decayed cooldown reaches zero -- a level check against the cooldown,
// not an edge latch on the press itself. This is the "not queued" rule's other half: nothing about
// the earlier presses is remembered, but a press still being asserted the instant the gate opens
// fires immediately, the same as a fresh press would.
TEST(StepTest, HeldPressRefiresOnTheExactTickCooldownClears) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.body.jump_cooldown_remaining = 2 * k_physics_tick_ns * ns;
    PlayerInputState held;
    held.intents.jump_pressed = true;

    PlayerState const one_tick_early = step(state, held, k_step_now, map).state;
    EXPECT_LT(one_tick_early.body.velocity.z, 0.5 * k_jump_impulse)
        << "must not refire while a whole tick's worth of cooldown still remains after decay";
    ASSERT_EQ(one_tick_early.body.jump_cooldown_remaining, k_physics_tick_ns * ns);

    PlayerState const on_time = step(one_tick_early, held, k_step_now, map).state;
    EXPECT_GT(on_time.body.velocity.z, 0.5 * k_jump_impulse)
        << "must refire on the exact tick its own cooldown decays to zero, still being held";
    EXPECT_EQ(on_time.body.jump_cooldown_remaining, k_jump_min_interval);
}

// The "not queued" rule's other half, in contrast with the held-press case above: a press that
// arrives DURING the cooldown and is released BEFORE the cooldown clears is simply forgotten --
// step() never remembers it and fires it once the gate opens on its own.
TEST(StepTest, BlockedPressReleasedBeforeCooldownClearsNeverFires) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.body.jump_cooldown_remaining = 2 * k_physics_tick_ns * ns;
    PlayerInputState pressed_once;
    pressed_once.intents.jump_pressed = true;
    PlayerInputState released;
    released.intents.jump_pressed = false;

    state = step(state, pressed_once, k_step_now, map).state;  // ignored: cooldown still running
    ASSERT_EQ(state.body.jump_cooldown_remaining, k_physics_tick_ns * ns);
    state = step(state, released, k_step_now, map).state;  // cooldown clears, but nothing is held

    EXPECT_EQ(state.body.jump_cooldown_remaining, 0 * ns);
    EXPECT_LT(state.body.velocity.z, 0.5 * k_jump_impulse)
        << "a press dropped before the cooldown cleared must never fire once it does";
}

// Measurement, not assertion (per this round's brief): a single standing jump's own hang time
// against k_jump_min_interval, i.e. how many extra ticks after LANDING the cooldown still
// refuses a fresh press. One real press (tick 0 only, then released) from rest, no direction held;
// tracks the first tick step() reports `grounded` again as the landing, and reads the cooldown
// remaining right then.
TEST(StepTest, JumpRateLimitStandingHangTimeMeasurement) {
    GameMap const map = makeFlatTestMap();
    double const tick_ms = k_physics_tick.numerical_value_in(s) * 1000.0;

    auto const measure = [&](suit::SuitType suit, char const* name) {
        PlayerState state = freshAgent();
        state.suit_type = suit;
        state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        PlayerInputState pressed;
        pressed.intents.jump_pressed = true;
        state = step(state, pressed, k_step_now, map).state;  // the one real press
        ASSERT_GT(state.body.velocity.z, 0.5 * k_jump_impulse) << "test setup: the jump must fire";
        PlayerInputState released;  // released; must never re-trigger on its own

        int ticks = 0;
        bool landed = false;
        for (; ticks < 1000 && !landed; ++ticks) {
            state = step(state, released, k_step_now, map).state;
            landed = state.body.grounded;
        }
        ASSERT_TRUE(landed) << name << ": never re-grounded within the measurement window";

        double const hang_ms = static_cast<double>(ticks) * tick_ms;
        double const cooldown_left_ms =
            static_cast<double>(toNanos(state.body.jump_cooldown_remaining)) / 1'000'000.0;
        double const interval_ms = static_cast<double>(toNanos(k_jump_min_interval)) / 1'000'000.0;
        std::cerr << "[JumpRateLimitHangTime] " << name << ": hang=" << hang_ms
                  << " ms, cooldown_left_at_landing=" << cooldown_left_ms
                  << " ms, interval=" << interval_ms << " ms\n";
    };

    measure(suit::SuitType::k_light, "Light");
    measure(suit::SuitType::k_medium, "Medium");
    measure(suit::SuitType::k_heavy, "Heavy");
}

// --- Dash: the double-tap timing that used to live in step() now lives in
// the key mapper (input/keymap.hpp), which resolves it to this tick's
// dash_pressed edge before step() ever sees it -- step() only checks a
// direction is held and energy covers the cost. ---

TEST(StepTest, DashTriggersOnDashPressedWithDirectionHeld) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // grounded

    PlayerInputState input;
    input.controls.jet_held = true;
    input.intents.dash_pressed = true;
    input.controls.move_right = true;

    PlayerState const next = step(state, input, k_step_now, map).state;

    EXPECT_GT(next.body.velocity.x, dashImpulse(suit::SuitType::k_light, 0.0) * 0.9);
}

// --- Weapon switching/cooldown/firing: step() owns all of this (not
// main.cpp's render loop), so render frame rate can never affect it --
// see PlayerState's weapons/current_slot/slot_cooldown_remaining/
// the step output's fire_requested. ---

TEST(WeaponSwitchTest, SwitchesToDesiredSlotWhenOccupied) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    ASSERT_EQ(currentWeapon(state), weapon::WeaponType::k_melee);  // the default (slot 0)

    PlayerInputState input;
    input.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state = step(state, input, k_step_now, map).state;

    EXPECT_EQ(currentWeapon(state), weapon::WeaponType::k_pistol);
    EXPECT_EQ(state.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
}

TEST(WeaponSwitchTest, IgnoresDesiredSlotThatIsEmpty) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_none;

    PlayerInputState input;
    input.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    state = step(state, input, k_step_now, map).state;

    EXPECT_EQ(currentWeapon(state), weapon::WeaponType::k_melee);  // unchanged
    EXPECT_EQ(state.slots.current, 0);
}

// --- slots.previous/slots.switched_at: the swap animation's presentation-only
// bookkeeping (PLAN-weapon-models-2): a switch stamps the tick it happened, which later ticks
// carry unchanged. ---

TEST(WeaponSwitchTest, SwitchSetsPreviousSlotAndStampsTheSwitchTickWhichLaterTicksCarry) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    PlayerInputState input;
    input.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    TickPoint const switch_tick = k_step_now;
    state = step(state, input, switch_tick, map).state;

    EXPECT_EQ(state.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_2));
    EXPECT_EQ(state.slots.previous, static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
    ASSERT_TRUE(state.slots.switched_at.has_value());
    EXPECT_EQ(*state.slots.switched_at, switch_tick);

    TickPoint now = switch_tick;
    std::int64_t const switch_ticks =
        toNanos(suit::describe(state.suit_type).slot_switch_duration) / k_physics_tick_ns;
    for (std::int64_t i = 0; i < switch_ticks; ++i) {
        now = now + k_physics_tick_ns * ns;
        state = step(state, input, now, map).state;
    }
    ASSERT_TRUE(state.slots.switched_at.has_value());
    EXPECT_EQ(*state.slots.switched_at, switch_tick);
    EXPECT_EQ(state.slots.previous, static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
}

TEST(WeaponSwitchTest, SwitchToAnEmptySlotLeavesSwapBookkeepingUnchanged) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_none;

    PlayerInputState input;
    input.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    state = step(state, input, k_step_now, map).state;

    EXPECT_EQ(state.slots.current, 0);
    EXPECT_EQ(state.slots.previous, 0);
    EXPECT_FALSE(state.slots.switched_at.has_value());
}

TEST(WeaponSwitchTest, SwitchingBackMidSwapRestampsFromTheInterruptedSlot) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    PlayerInputState to_small;
    to_small.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    TickPoint const first_switch = k_step_now;
    TickPoint const one_tick_in = first_switch + k_physics_tick_ns * ns;
    TickPoint const back_tick = one_tick_in + k_physics_tick_ns * ns;
    state = step(state, to_small, first_switch, map).state;
    state = step(state, to_small, one_tick_in, map).state;  // one tick into the swap
    ASSERT_LT(one_tick_in - *state.slots.switched_at,
              suit::describe(state.suit_type).slot_switch_duration);

    PlayerInputState back_to_sidearm;
    back_to_sidearm.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state = step(state, back_to_sidearm, back_tick, map).state;

    EXPECT_EQ(state.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
    EXPECT_EQ(state.slots.previous, static_cast<std::uint8_t>(InventorySlot::k_weapon_2));
    ASSERT_TRUE(state.slots.switched_at.has_value());
    EXPECT_EQ(*state.slots.switched_at, back_tick);
}

// The chaingun (s/m/l) is automatic: holding fire_held should fire it
// repeatedly, once per its own cooldown, with no rising-edge gating needed.
TEST(WeaponFireTest, ChaingunAutoFiresRepeatedlyWhileHeldAndCooldownReady) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

    PlayerInputState input;
    input.controls.fire_held = true;
    input.intents.select_slot = state.slots.current;

    int fire_count = 0;
    std::int64_t const spinup_ticks =
        toNanos(weaponSpinup(weapon::WeaponType::k_chaingun_s)) / k_physics_tick_ns;
    for (std::int64_t i = 0; i < spinup_ticks + 30; ++i) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        if (state_step.output.fire_requested) ++fire_count;
    }

    // Chaingun S's cooldown (66'666'667ns) recovers in ~7 ticks at full
    // (active-slot) decay rate, so 30 ticks of continuous holding after its
    // spin-up should fire it more than once -- proof it actually auto-repeats
    // rather than firing only on the first tick.
    EXPECT_GT(fire_count, 1);
}

// Regression test for the rising-edge gate itself: melee has a *zero*
// cooldown, so if firing were gated on "cooldown ready" alone (the bug
// this guards against), holding the mouse down would fire it every
// single tick, indistinguishable from an automatic weapon. It must only
// fire once per press.
TEST(WeaponFireTest, SemiAutoWeaponDoesNotFireOnFireHeldAloneWithoutFirePressed) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    PlayerInputState input;
    input.controls.fire_held = true;
    input.intents.select_slot = 0;

    int fire_count = 0;
    for (int i = 0; i < 10; ++i) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        if (state_step.output.fire_requested) ++fire_count;
    }

    EXPECT_EQ(fire_count, 0);
}

// The rising-edge decision itself now lives in the key mapper
// (input/keymap.hpp); step() only consumes the resulting fire_pressed edge,
// so re-pressing it (fire_pressed true again after its cooldown clears)
// fires again. Through the sidearm slot -- slot 0 (melee) no longer fires a
// projectile on fire_pressed, it commits a swing instead (PLAN-melee-slot),
// so this waits out the pistol's own (non-zero) cooldown between presses.
TEST(WeaponFireTest, SemiAutoWeaponFiresOnFirePressedAndAgainOnNextRisingEdge) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    // PLAN-night4-weapon-pips-pistol-magazine: the pistol now gates fire on its own magazine --
    // seed it full, mirroring how a real spawn stamps it (GameServer::setAgentWeapons).
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        magazineRounds(weapon::WeaponType::k_pistol);

    PlayerInputState pressed_input;
    pressed_input.controls.fire_held = true;
    pressed_input.intents.fire_pressed = true;
    pressed_input.intents.select_slot = state.slots.current;
    AgentStep const state_step = step(state, pressed_input, k_step_now, map);
    state = state_step.state;
    ASSERT_TRUE(state_step.output.fire_requested);

    PlayerInputState held_input = pressed_input;
    held_input.intents.fire_pressed = false;
    for (int i = 0; i < 20; ++i) {
        AgentStep const state_step_2 = step(state, held_input, k_step_now, map);
        state = state_step_2.state;
        ASSERT_FALSE(state_step_2.output.fire_requested);
    }

    AgentStep const state_step_3 = step(state, pressed_input, k_step_now, map);
    state = state_step_3.state;
    EXPECT_TRUE(state_step_3.output.fire_requested);
}

// The pistol is semi-auto (weapon::describe's own `automatic == false`): a single
// press, held down for many ticks with no further rising edge, must still
// fire exactly once -- mirrors SemiAutoWeaponDoesNotFireOnFireHeldAloneWith-
// outFirePressed, but through a real hand-weapon slot rather than melee's
// zero cooldown.
TEST(WeaponFireTest, PistolFiresOnceOverTenTicksOfHoldingFireWithOnlyOneRisingEdge) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    // PLAN-night4-weapon-pips-pistol-magazine: seed a full magazine, same as a real spawn.
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        magazineRounds(weapon::WeaponType::k_pistol);

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;  // the rising edge, tick 0 only

    int fire_count = 0;
    for (int i = 0; i < 10; ++i) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        if (state_step.output.fire_requested) ++fire_count;
        input.intents.fire_pressed = false;  // held, but no further press
    }

    EXPECT_EQ(fire_count, 1) << "a single click must not turn into repeat fire while held";
}

// PLAN-night4-weapon-pips-pistol-magazine Test contract: "pistol refires exactly at its table
// cooldown" -- a press one tick before slot_cooldown_remaining reaches 0 must not fire, but the
// very next tick (cooldown at exactly 0) does. Read entirely from weapon::describe(k_pistol), never
// the 100ms literal.
TEST(WeaponFireTest, PistolRefiresOnTheExactTickItsCooldownElapsesNotOneTickEarlier) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    std::size_t const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    state.loadout.weapons[slot] = weapon::WeaponType::k_pistol;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.slots.magazine_rounds[slot] = magazineRounds(weapon::WeaponType::k_pistol);

    NanosecondI64 const cooldown = weapon::describe(weapon::WeaponType::k_pistol).cooldown;
    ASSERT_EQ(toNanos(cooldown) % k_physics_tick_ns, 0)
        << "test setup: the cooldown must be an exact multiple of the tick for a clean boundary";

    PlayerInputState pressed;
    pressed.intents.select_slot = state.slots.current;
    pressed.controls.fire_held = true;
    pressed.intents.fire_pressed = true;
    PlayerInputState idle = pressed;
    idle.intents.fire_pressed = false;

    AgentStep const state_step = step(state, pressed, k_step_now, map);
    state = state_step.state;
    ASSERT_TRUE(state_step.output.fire_requested) << "test setup: the first shot must fire";
    ASSERT_EQ(state.slots.cooldown_remaining[slot], cooldown);

    // Each step decays the remaining cooldown by one tick BEFORE deciding whether this same tick
    // may fire (proven by the chaingun cadence tests above, e.g. ChainGunSFiresEverySevenTicks-
    // MatchingItsOwnCooldown: a 66.667ms cooldown -- 6.667 ticks -- still refires on the 7th tick,
    // not the 8th), so the tick that still refuses to fire is the one whose PRE-decay remaining is
    // two ticks, decaying to one tick's worth (still > 0); the tick whose pre-decay remaining is
    // exactly one tick decays to exactly 0 and fires.
    NanosecondI64 const two_ticks = 2 * k_physics_tick_ns * ns;
    while (state.slots.cooldown_remaining[slot] > two_ticks) {
        state = step(state, idle, k_step_now, map).state;
    }
    ASSERT_EQ(state.slots.cooldown_remaining[slot], two_ticks)
        << "test setup: exactly two ticks short of the cooldown clearing";

    AgentStep const one_tick_early_step = step(state, pressed, k_step_now, map);
    PlayerState const one_tick_early = one_tick_early_step.state;
    EXPECT_FALSE(one_tick_early_step.output.fire_requested)
        << "must not refire while a whole tick's worth of cooldown still remains after decay";
    ASSERT_EQ(one_tick_early.slots.cooldown_remaining[slot], k_physics_tick_ns * ns);

    AgentStep const on_time_step = step(one_tick_early, pressed, k_step_now, map);
    PlayerState const on_time = on_time_step.state;
    EXPECT_TRUE(on_time_step.output.fire_requested)
        << "must refire on the exact tick its own cooldown decays to zero";
}

// Automatic weapons fire every tick their own cooldown allows: chaingun M's
// 50ms cooldown recovers in exactly 5 ticks at the equipped (full-rate)
// decay, chaingun S's 66.7ms in exactly 7 (ceil of 6.67) -- both read
// straight from weapon::describe, not a duplicated constant here.
TEST(WeaponFireTest, ChainGunMFiresEveryFiveTicksMatchingItsOwnCooldown) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;

    std::vector<int> fire_ticks;
    int const spinup_ticks = static_cast<int>(
        toNanos(weaponSpinup(weapon::WeaponType::k_chaingun_m)) / k_physics_tick_ns);
    for (int t = 1; t <= spinup_ticks + 21; ++t) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        if (state_step.output.fire_requested) fire_ticks.push_back(t);
    }

    ASSERT_GE(fire_ticks.size(), 3u) << "not enough fires in the window to check the cadence";
    for (std::size_t i = 1; i < fire_ticks.size(); ++i) {
        EXPECT_EQ(fire_ticks[i] - fire_ticks[i - 1], 5) << "fire " << i;
    }
}

TEST(WeaponFireTest, ChainGunSFiresEverySevenTicksMatchingItsOwnCooldown) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;

    std::vector<int> fire_ticks;
    int const spinup_ticks = static_cast<int>(
        toNanos(weaponSpinup(weapon::WeaponType::k_chaingun_s)) / k_physics_tick_ns);
    for (int t = 1; t <= spinup_ticks + 29; ++t) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        if (state_step.output.fire_requested) fire_ticks.push_back(t);
    }

    ASSERT_GE(fire_ticks.size(), 3u) << "not enough fires in the window to check the cadence";
    for (std::size_t i = 1; i < fire_ticks.size(); ++i) {
        EXPECT_EQ(fire_ticks[i] - fire_ticks[i - 1], 7) << "fire " << i;
    }
}

// PLAN-chaingun-mass-mortar-unique: the mortar is a unique, unrated weapon on the developer's own
// cooldown (weapon::describe's own automatic == false, semi-auto like the pistol) -- refire must be
// gated by weapon::describe(k_mortar).cooldown through the real fire path exactly like every other
// weapon's slot_cooldown_remaining, never a hardcoded tick count or "1.8s" literal: fires again on
// the tick the cooldown recovers, not one tick earlier.
TEST(WeaponFireTest, MortarRefiresExactlyAtItsOwnCooldownNotOneTickEarlier) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_mortar;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;

    NanosecondI64 const cooldown = weapon::describe(weapon::WeaponType::k_mortar).cooldown;
    ASSERT_EQ(toNanos(cooldown) % k_physics_tick_ns, 0)
        << "test setup: the cooldown must be an exact multiple of the tick for a clean cadence";
    int const cooldown_ticks = static_cast<int>(toNanos(cooldown) / k_physics_tick_ns);

    std::vector<int> fire_ticks;
    int const total_ticks = 2 * cooldown_ticks + 5;
    for (int t = 1; t <= total_ticks; ++t) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        if (state_step.output.fire_requested) fire_ticks.push_back(t);
    }

    ASSERT_GE(fire_ticks.size(), 2u) << "not enough fires in the window to check the cadence";
    for (std::size_t i = 1; i < fire_ticks.size(); ++i) {
        EXPECT_EQ(fire_ticks[i] - fire_ticks[i - 1], cooldown_ticks) << "fire " << i;
    }
}

// PLAN-night1-launcher-kinetic: the thumper's own cooldown was halved in the table -- refire must
// still be gated by weapon::describe(k_thumper). fire_cooldown through the real fire path, never a
// hardcoded tick count, same idiom as the mortar's own cadence test above.
TEST(WeaponFireTest, ThumperRefiresExactlyAtItsOwnCooldownNotOneTickEarlier) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_thumper;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;

    NanosecondI64 const cooldown = weapon::describe(weapon::WeaponType::k_thumper).cooldown;
    ASSERT_EQ(toNanos(cooldown) % k_physics_tick_ns, 0)
        << "test setup: the cooldown must be an exact multiple of the tick for a clean cadence";
    int const cooldown_ticks = static_cast<int>(toNanos(cooldown) / k_physics_tick_ns);

    std::vector<int> fire_ticks;
    int const total_ticks = 2 * cooldown_ticks + 5;
    for (int t = 1; t <= total_ticks; ++t) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        if (state_step.output.fire_requested) fire_ticks.push_back(t);
    }

    ASSERT_GE(fire_ticks.size(), 2u) << "not enough fires in the window to check the cadence";
    for (std::size_t i = 1; i < fire_ticks.size(); ++i) {
        EXPECT_EQ(fire_ticks[i] - fire_ticks[i - 1], cooldown_ticks) << "fire " << i;
    }
}

// Passive reload: the equipped slot recovers at full rate, every other
// occupied slot at half rate, "regardless of whether that slot is even
// occupied" per PlayerState::slots.cooldown_remaining's own comment -- here
// both slots are occupied so the two rates are directly comparable in one
// tick.
TEST(WeaponFireTest, OffHandSlotCooldownDecaysAtHalfTheEquippedSlotsRate) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);  // equipped: small
    state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        200'000'000 * ns;
    state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        200'000'000 * ns;

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;  // no switch this tick

    PlayerState const next = step(state, input, k_step_now, map).state;

    NanosecondI64 const full_tick_decay =
        state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)] -
        next.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)];
    NanosecondI64 const off_hand_decay =
        state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_1)] -
        next.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_1)];

    EXPECT_GT(full_tick_decay, 0 * ns);
    EXPECT_EQ(off_hand_decay * 2, full_tick_decay)
        << "the off-hand slot must decay at exactly half the equipped slot's rate";
}

// ---------------------------------------------------------------------------
// PLAN-impaler: stepMagazine, the magazine rule as a pure per-slot tick, unit-testable without a
// world. Uses the impaler M's own catalogue row (magazine 4, 150ms burst interval, 2000ms reload)
// for every case with a magazine, and the chaingun S's own (magazine 0) row for the no-magazine
// case (PLAN-night4-weapon-pips-pistol-magazine: the pistol gained a magazine of its own, so it no
// longer serves as the no-magazine exemplar here).
// ---------------------------------------------------------------------------

TEST(StepMagazineTest, NoMagazineWeaponAlwaysReturnsTheZeroTripleAndCanFire) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_chaingun_s);
    ASSERT_EQ(magazineRounds(spec.type), 0);
    MagazineTick const t = stepMagazine(spec, /*rounds=*/0, /*reload_remaining=*/0 * ns,
                                        /*equipped=*/true, /*swapped_in=*/false,
                                        /*reload_pressed=*/true, 10'000'000 * ns);
    EXPECT_EQ(t.rounds, 0);
    EXPECT_EQ(t.reload_remaining, 0 * ns);
    EXPECT_TRUE(t.can_fire);
}

TEST(StepMagazineTest, FullEquippedNoPressIsUnchangedAndCanFire) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    MagazineTick const t = stepMagazine(spec, magazineRounds(spec.type), 0 * ns, /*equipped=*/true,
                                        /*swapped_in=*/false,
                                        /*reload_pressed=*/false, 10'000'000 * ns);
    EXPECT_EQ(t.rounds, magazineRounds(spec.type));
    EXPECT_EQ(t.reload_remaining, 0 * ns);
    EXPECT_TRUE(t.can_fire);
}

TEST(StepMagazineTest, EmptyMagazineStartsAReloadAndCannotFire) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    MagazineTick const t =
        stepMagazine(spec, /*rounds=*/0, 0 * ns, /*equipped=*/true, /*swapped_in=*/false,
                     /*reload_pressed=*/false, 10'000'000 * ns);
    EXPECT_EQ(t.reload_remaining, magazineReload(spec.type));
    EXPECT_FALSE(t.can_fire);
}

// Off-hand: a slot short of a full magazine starts reloading even with no press at all -- the
// off-hand auto-reload rule.
TEST(StepMagazineTest, OffHandPartialMagazineStartsAReloadEvenWithoutAPress) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    MagazineTick const t =
        stepMagazine(spec, static_cast<std::uint8_t>(magazineRounds(spec.type) - 1), 0 * ns,
                     /*equipped=*/false, /*swapped_in=*/false,
                     /*reload_pressed=*/false, 10'000'000 * ns);
    EXPECT_EQ(t.reload_remaining, magazineReload(spec.type));
    EXPECT_FALSE(t.can_fire);
}

TEST(StepMagazineTest, EquippedPartialWithPressStartsAReload) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    MagazineTick const t =
        stepMagazine(spec, static_cast<std::uint8_t>(magazineRounds(spec.type) - 1), 0 * ns,
                     /*equipped=*/true, /*swapped_in=*/false,
                     /*reload_pressed=*/true, 10'000'000 * ns);
    EXPECT_EQ(t.reload_remaining, magazineReload(spec.type));
    EXPECT_FALSE(t.can_fire);
}

TEST(StepMagazineTest, EquippedPartialWithoutPressDoesNotStartAReload) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    auto const rounds = static_cast<std::uint8_t>(magazineRounds(spec.type) - 1);
    MagazineTick const t =
        stepMagazine(spec, rounds, 0 * ns, /*equipped=*/true, /*swapped_in=*/false,
                     /*reload_pressed=*/false, 10'000'000 * ns);
    EXPECT_EQ(t.reload_remaining, 0 * ns);
    EXPECT_EQ(t.rounds, rounds);
    EXPECT_TRUE(t.can_fire);
}

TEST(StepMagazineTest, PressWhileAlreadyReloadingJustDecaysTheTimer) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    NanosecondI64 const remaining = magazineReload(spec.type) / 2;
    MagazineTick const t = stepMagazine(
        spec, static_cast<std::uint8_t>(magazineRounds(spec.type) - 2), remaining,
        /*equipped=*/true, /*swapped_in=*/false, /*reload_pressed=*/true, 10'000'000 * ns);
    EXPECT_EQ(t.reload_remaining, remaining - 10'000'000 * ns);
    EXPECT_FALSE(t.can_fire);
}

TEST(StepMagazineTest, PressAtFullMagazineDoesNothing) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    MagazineTick const t = stepMagazine(spec, magazineRounds(spec.type), 0 * ns, /*equipped=*/true,
                                        /*swapped_in=*/false,
                                        /*reload_pressed=*/true, 10'000'000 * ns);
    EXPECT_EQ(t.reload_remaining, 0 * ns);
    EXPECT_EQ(t.rounds, magazineRounds(spec.type));
    EXPECT_TRUE(t.can_fire);
}

TEST(StepMagazineTest, EquippedDecaysAtTwiceTheOffHandRate) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    NanosecondI64 const remaining = magazineReload(spec.type) / 2;
    MagazineTick const equipped_tick = stepMagazine(spec, 0, remaining, /*equipped=*/true,
                                                    /*swapped_in=*/false, false, 10'000'000 * ns);
    MagazineTick const off_hand_tick = stepMagazine(spec, 0, remaining, /*equipped=*/false,
                                                    /*swapped_in=*/false, false, 10'000'000 * ns);
    NanosecondI64 const equipped_decay = remaining - equipped_tick.reload_remaining;
    NanosecondI64 const off_hand_decay = remaining - off_hand_tick.reload_remaining;
    EXPECT_GT(equipped_decay, 0 * ns);
    EXPECT_EQ(off_hand_decay * 2, equipped_decay);
}

TEST(StepMagazineTest, ReachingZeroRefillsRoundsToTheFullMagazine) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    MagazineTick const t =
        stepMagazine(spec, 0, /*reload_remaining=*/5'000'000 * ns,
                     /*equipped=*/true, /*swapped_in=*/false, false, 10'000'000 * ns);
    ASSERT_EQ(t.reload_remaining, 0 * ns) << "test setup: dt must exceed the remaining reload";
    EXPECT_EQ(t.rounds, magazineRounds(spec.type));
    EXPECT_TRUE(t.can_fire);
}

// --- PLAN-dash-energy-and-magazine-swap: stepMagazine's swapped_in classes. ---

// (a) Swap-in with rounds left cancels a reload that would not finish this tick.
TEST(StepMagazineTest, SwapInWithRoundsLeftCancelsARunningReloadAndCanFire) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    auto const rounds = static_cast<std::uint8_t>(magazineRounds(spec.type) - 1);
    NanosecondI64 const dt = 10'000'000 * ns;
    ASSERT_GT(magazineReload(spec.type) / 2, dt) << "test setup: the reload must outlast this tick";
    MagazineTick const t =
        stepMagazine(spec, rounds, magazineReload(spec.type) / 2, /*equipped=*/true,
                     /*swapped_in=*/true, /*reload_pressed=*/false, dt);
    EXPECT_EQ(t.rounds, rounds);
    EXPECT_EQ(t.reload_remaining, 0 * ns);
    EXPECT_TRUE(t.can_fire);
}

// (b) Swap-in with an empty magazine keeps reloading, at the equipped rate.
TEST(StepMagazineTest, SwapInWithAnEmptyMagazineKeepsReloadingAtTheEquippedRate) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    NanosecondI64 const remaining = magazineReload(spec.type) / 2;
    NanosecondI64 const dt = 10'000'000 * ns;
    MagazineTick const swapped = stepMagazine(spec, 0, remaining, /*equipped=*/true,
                                              /*swapped_in=*/true, /*reload_pressed=*/false, dt);
    MagazineTick const equipped = stepMagazine(spec, 0, remaining, /*equipped=*/true,
                                               /*swapped_in=*/false, /*reload_pressed=*/false, dt);
    EXPECT_EQ(swapped.rounds, 0);
    EXPECT_GT(swapped.reload_remaining, 0 * ns);
    EXPECT_EQ(swapped.reload_remaining, equipped.reload_remaining);
    EXPECT_FALSE(swapped.can_fire);
}

// (c) A reload reaching 0 on the swap-in tick completes and refills.
TEST(StepMagazineTest, SwapInOnTheTickTheReloadFinishesRefillsTheMagazine) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    for (std::uint8_t rounds :
         {std::uint8_t{0}, static_cast<std::uint8_t>(magazineRounds(spec.type) - 1)}) {
        MagazineTick const t = stepMagazine(spec, rounds, /*reload_remaining=*/5'000'000 * ns,
                                            /*equipped=*/true, /*swapped_in=*/true,
                                            /*reload_pressed=*/false, 10'000'000 * ns);
        EXPECT_EQ(t.rounds, magazineRounds(spec.type)) << "from " << static_cast<int>(rounds);
        EXPECT_EQ(t.reload_remaining, 0 * ns) << "from " << static_cast<int>(rounds);
        EXPECT_TRUE(t.can_fire) << "from " << static_cast<int>(rounds);
    }
}

// (d) Swap-in with no reload running is identical to an ordinary equipped tick.
TEST(StepMagazineTest, SwapInWithNoReloadRunningChangesNothing) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    NanosecondI64 const dt = 10'000'000 * ns;
    for (std::uint8_t rounds :
         {std::uint8_t{0}, static_cast<std::uint8_t>(magazineRounds(spec.type) - 1),
          magazineRounds(spec.type)}) {
        for (bool pressed : {false, true}) {
            MagazineTick const swapped =
                stepMagazine(spec, rounds, 0 * ns, true, /*swapped_in=*/true, pressed, dt);
            MagazineTick const plain =
                stepMagazine(spec, rounds, 0 * ns, true, /*swapped_in=*/false, pressed, dt);
            EXPECT_EQ(swapped.rounds, plain.rounds) << static_cast<int>(rounds) << pressed;
            EXPECT_EQ(swapped.reload_remaining, plain.reload_remaining)
                << static_cast<int>(rounds) << pressed;
            EXPECT_EQ(swapped.can_fire, plain.can_fire) << static_cast<int>(rounds) << pressed;
        }
    }
}

// (e) Swap-in plus a reload press on a partial magazine starts a fresh full reload.
TEST(StepMagazineTest, SwapInWithAReloadPressOnAPartialMagazineStartsAFreshReload) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    auto const rounds = static_cast<std::uint8_t>(magazineRounds(spec.type) - 1);
    MagazineTick const t =
        stepMagazine(spec, rounds, magazineReload(spec.type) / 2, /*equipped=*/true,
                     /*swapped_in=*/true, /*reload_pressed=*/true, 10'000'000 * ns);
    EXPECT_EQ(t.rounds, rounds);
    EXPECT_EQ(t.reload_remaining, magazineReload(spec.type));
    EXPECT_FALSE(t.can_fire);
}

// (f) A no-magazine row returns the zero triple on a swap-in too.
TEST(StepMagazineTest, NoMagazineWeaponReturnsTheZeroTripleOnASwapIn) {
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_chaingun_s);
    ASSERT_EQ(magazineRounds(spec.type), 0);
    for (bool pressed : {false, true}) {
        MagazineTick const t = stepMagazine(spec, 0, 0 * ns, /*equipped=*/true,
                                            /*swapped_in=*/true, pressed, 10'000'000 * ns);
        EXPECT_EQ(t.rounds, 0);
        EXPECT_EQ(t.reload_remaining, 0 * ns);
        EXPECT_TRUE(t.can_fire);
    }
}

// ---------------------------------------------------------------------------
// PLAN-impaler: step()'s own integration of the magazine rule -- the burst-then-reload timeline,
// off-hand half-rate refill, manual reload edge cases, and non-magazine weapons staying
// untouched.
// ---------------------------------------------------------------------------

// Acceptance criterion: holding fire with an impaler M empties its magazine at the burst
// interval, then fires no more until the reload elapses, then empties another magazine.
TEST(StepMagazineIntegrationTest,
     HoldingFireEmptiesTheMagazineThenPausesForTheReloadThenFiresAgain) {
    GameMap const map = makeFlatTestMap();
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        magazineRounds(spec.type);  // as if freshly spawned/reloaded

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;

    std::vector<int> fire_ticks;
    std::int64_t const total_ticks =
        (magazineRounds(spec.type) - 1) * toNanos(spec.cooldown) / 10'000'000 +
        toNanos(magazineReload(spec.type)) / 10'000'000 + 2 * toNanos(spec.cooldown) / 10'000'000 +
        20;
    for (std::int64_t t = 1; t <= total_ticks; ++t) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        if (state_step.output.fire_requested) fire_ticks.push_back(static_cast<int>(t));
    }

    ASSERT_GE(fire_ticks.size(), static_cast<std::size_t>(magazineRounds(spec.type)) + 1)
        << "not enough fires in the window to see a second burst start";
    // The first `magazine` fires are the first burst, one per cooldown.
    for (std::size_t i = 1; i < static_cast<std::size_t>(magazineRounds(spec.type)); ++i) {
        EXPECT_EQ(fire_ticks[i] - fire_ticks[i - 1], toNanos(spec.cooldown) / 10'000'000)
            << "burst fire " << i;
    }
    // The gap to the second burst's first shot is strictly longer than one cooldown -- the reload
    // actually ran.
    std::size_t const magazine_index = static_cast<std::size_t>(magazineRounds(spec.type));
    EXPECT_GT(fire_ticks[magazine_index] - fire_ticks[magazine_index - 1],
              toNanos(spec.cooldown) / 10'000'000);
}

// A reload that starts this tick blocks a fire the SAME tick: the last round empties the
// magazine, and rule 2a (rounds == 0) only sees that on the NEXT tick, so no fire happens on the
// tick right after the magazine empties even though fire_held stays true and the burst cooldown
// alone would otherwise allow one.
TEST(StepMagazineIntegrationTest, ReloadStartingThisTickBlocksAFireOnTheSameTick) {
    GameMap const map = makeFlatTestMap();
    weapon::WeaponDescription const& spec =
        weapon::describe(weapon::WeaponType::k_impaler_s);  // magazine 2, simplest case
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_impaler_s;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        magazineRounds(spec.type);

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;

    // Fire until the round that empties the magazine (magazine 2: the SECOND fire).
    std::size_t const slot_index = static_cast<std::size_t>(InventorySlot::k_weapon_2);
    PlayerState last_shot = state;
    bool emptied = false;
    for (int guard = 0; guard < 100 && !emptied; ++guard) {
        AgentStep const last_shot_step = step(last_shot, input, k_step_now, map);
        last_shot = last_shot_step.state;
        emptied = last_shot_step.output.fire_requested &&
                  last_shot.slots.magazine_rounds[slot_index] == 0;
    }
    ASSERT_TRUE(emptied) << "test setup: the magazine must actually empty within the guard window";
    ASSERT_EQ(last_shot.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              0);
    ASSERT_EQ(last_shot.slots
                  .magazine_reload_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              0 * ns)
        << "the tick that fires the last round must not itself start the reload";

    AgentStep const next_step = step(last_shot, input, k_step_now, map);
    PlayerState const next = next_step.state;
    EXPECT_FALSE(next_step.output.fire_requested)
        << "the tick right after the magazine empties starts the reload and must not fire";
    EXPECT_EQ(
        next.slots.magazine_reload_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
        magazineReload(spec.type));
}

// Off-hand: an impaler with rounds short of a full magazine in a non-equipped slot reloads at
// half the equipped rate and eventually reaches full, with no press at all.
TEST(StepMagazineIntegrationTest, OffHandPartialMagazineReachesFullAtHalfRateWithNoPress) {
    GameMap const map = makeFlatTestMap();
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);  // impaler off-hand
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        magazineRounds(spec.type) - 1;

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;

    std::int64_t const off_hand_reload_ticks =
        2 * toNanos(magazineReload(spec.type)) / 10'000'000 + 5;
    for (std::int64_t t = 0; t < off_hand_reload_ticks; ++t) {
        state = step(state, input, k_step_now, map).state;
    }
    EXPECT_EQ(state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              magazineRounds(spec.type));
    EXPECT_EQ(
        state.slots.magazine_reload_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
        0 * ns);
}

// PLAN-night4-weapon-pips-pistol-magazine: the pistol inherits the same generic off-hand
// auto-reload every magazine weapon gets (stepMagazine's own doc) -- a part-spent pistol in a
// non-equipped slot refills at half the equipped rate with no press at all, mirroring
// OffHandPartialMagazineReachesFullAtHalfRateWithNoPress above but through the pistol itself
// rather than the impaler.
TEST(StepMagazineIntegrationTest, PistolOffHandPartialMagazineReachesFullAtHalfRateWithNoPress) {
    GameMap const map = makeFlatTestMap();
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);  // pistol off-hand
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        magazineRounds(spec.type) - 1;

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;

    std::int64_t const off_hand_reload_ticks =
        2 * toNanos(magazineReload(spec.type)) / 10'000'000 + 5;
    for (std::int64_t t = 0; t < off_hand_reload_ticks; ++t) {
        state = step(state, input, k_step_now, map).state;
    }
    EXPECT_EQ(state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_1)],
              magazineRounds(spec.type));
    EXPECT_EQ(
        state.slots.magazine_reload_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_1)],
        0 * ns);
}

// PLAN-night4-weapon-pips-pistol-magazine Test contract: "the 13th trigger pull inside the reload
// window fires nothing; after magazine_reload it fires again" -- empties a full pistol magazine
// one semi-auto press per cooldown, confirms the next press (mid-reload) fires nothing, then
// confirms a press once the reload has fully elapsed fires again. Every count/duration is read
// from weapon::describe(k_pistol), never the 12/100ms/1s literals.
TEST(StepMagazineIntegrationTest,
     PistolEmptiesItsMagazineThenAPressDuringReloadFiresNothingButAfterReloadItFiresAgain) {
    GameMap const map = makeFlatTestMap();
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_pistol);
    ASSERT_GT(magazineRounds(spec.type), 1) << "test setup: needs a real magazine to empty";
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    std::size_t const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    state.loadout.weapons[slot] = weapon::WeaponType::k_pistol;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.slots.magazine_rounds[slot] =
        magazineRounds(spec.type);  // fresh, as if just spawned/reloaded

    PlayerInputState pressed;
    pressed.intents.select_slot = state.slots.current;
    pressed.controls.fire_held = true;
    pressed.intents.fire_pressed = true;
    PlayerInputState idle = pressed;
    idle.intents.fire_pressed = false;

    for (std::uint8_t shot = 0; shot < magazineRounds(spec.type); ++shot) {
        AgentStep const state_step = step(state, pressed, k_step_now, map);
        state = state_step.state;
        ASSERT_TRUE(state_step.output.fire_requested) << "shot " << static_cast<int>(shot);
        while (state.slots.cooldown_remaining[slot] > 0 * ns) {
            state = step(state, idle, k_step_now, map).state;
        }
    }
    ASSERT_EQ(state.slots.magazine_rounds[slot], 0)
        << "test setup: the magazine must be fully spent";
    ASSERT_GT(state.slots.magazine_reload_remaining[slot], 0 * ns)
        << "test setup: the reload must already be running by the time the fire cooldown clears";

    AgentStep const during_reload_step = step(state, pressed, k_step_now, map);
    PlayerState const during_reload = during_reload_step.state;
    EXPECT_FALSE(during_reload_step.output.fire_requested)
        << "the 13th trigger pull inside the reload window must fire nothing";

    state = during_reload;
    while (state.slots.magazine_reload_remaining[slot] > 0 * ns) {
        state = step(state, idle, k_step_now, map).state;
    }
    ASSERT_EQ(state.slots.magazine_rounds[slot], magazineRounds(spec.type))
        << "test setup: the reload must have refilled the magazine";
    AgentStep const after_reload_step = step(state, pressed, k_step_now, map);
    PlayerState const after_reload = after_reload_step.state;
    EXPECT_TRUE(after_reload_step.output.fire_requested)
        << "a press once the reload has fully elapsed must fire again";
}

// Manual reload: pressing R while equipped with rounds short of a full magazine starts a reload
// of the full documented duration; pressing again at full, or mid-reload, changes nothing.
TEST(StepMagazineIntegrationTest, ManualReloadStartsOnAPartialMagazineButNotAtFullOrMidReload) {
    GameMap const map = makeFlatTestMap();
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_3);
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        magazineRounds(spec.type) - 1;

    PlayerInputState reload_input;
    reload_input.intents.select_slot = state.slots.current;
    reload_input.intents.reload_pressed = true;

    PlayerState const reloading = step(state, reload_input, k_step_now, map).state;
    EXPECT_EQ(reloading.slots
                  .magazine_reload_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              magazineReload(spec.type));

    // A second press mid-reload changes nothing beyond the ordinary decay.
    PlayerState const mid_reload = step(reloading, reload_input, k_step_now, map).state;
    NanosecondI64 const expected_after_one_tick = magazineReload(spec.type) - 10'000'000 * ns;
    EXPECT_EQ(mid_reload.slots
                  .magazine_reload_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              expected_after_one_tick);

    // A press at a full magazine does nothing.
    PlayerState full_state = state;
    full_state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        magazineRounds(spec.type);
    PlayerState const still_full = step(full_state, reload_input, k_step_now, map).state;
    EXPECT_EQ(still_full.slots
                  .magazine_reload_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              0 * ns);
    EXPECT_EQ(still_full.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              magazineRounds(spec.type));
}

// Criterion 9: fire part of a magazine, switch away until the off-hand reload runs, switch back:
// the reload is cancelled on the swap-back tick and the next press fires from the partial
// magazine, not after a refill.
void expectSwapBackCancelsThePassiveReloadAndFires(weapon::WeaponType weapon) {
    GameMap const map = makeFlatTestMap();
    weapon::WeaponDescription const& spec = weapon::describe(weapon);
    ASSERT_GT(magazineRounds(spec.type), 2) << "test setup: needs rounds to spare";
    std::size_t const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const other = static_cast<std::size_t>(InventorySlot::k_weapon_2);
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[slot] = weapon;
    state.loadout.weapons[other] = weapon::WeaponType::k_chaingun_s;
    state.slots.current = static_cast<std::uint8_t>(slot);
    state.slots.magazine_rounds[slot] = magazineRounds(spec.type);

    PlayerInputState pressed;
    pressed.intents.select_slot = static_cast<std::uint8_t>(slot);
    pressed.controls.fire_held = true;
    pressed.intents.fire_pressed = true;
    PlayerInputState idle = pressed;
    idle.controls.fire_held = false;
    idle.intents.fire_pressed = false;

    AgentStep const state_step = step(state, pressed, k_step_now, map);
    state = state_step.state;
    ASSERT_TRUE(state_step.output.fire_requested) << "test setup: the first shot must fire";
    auto const partial = state.slots.magazine_rounds[slot];
    ASSERT_GT(partial, 0);
    ASSERT_LT(partial, magazineRounds(spec.type));

    PlayerInputState away = idle;
    away.intents.select_slot = static_cast<std::uint8_t>(other);
    for (int guard = 0; guard < 50 && state.slots.magazine_reload_remaining[slot] == 0 * ns;
         ++guard)
        state = step(state, away, k_step_now, map).state;
    ASSERT_GT(state.slots.magazine_reload_remaining[slot], 0 * ns)
        << "test setup: the passive off-hand reload must be running";
    ASSERT_EQ(state.slots.magazine_rounds[slot], partial);

    bool swapped_back = false;
    bool fired = false;
    std::int64_t const guard_ticks = 2 * toNanos(magazineReload(spec.type)) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < guard_ticks && !fired; ++t) {
        AgentStep const state_step_2 = step(state, pressed, k_step_now, map);
        state = state_step_2.state;
        if (!swapped_back && state.slots.current == slot) {
            swapped_back = true;
            EXPECT_EQ(state.slots.magazine_reload_remaining[slot], 0 * ns)
                << "the swap-back tick must cancel the running reload";
        }
        fired = state_step_2.output.fire_requested && state.slots.current == slot;
    }
    ASSERT_TRUE(swapped_back);
    ASSERT_TRUE(fired) << "the partial magazine must fire after the swap-back";
    EXPECT_EQ(state.slots.magazine_rounds[slot], partial - 1)
        << "the shot must come from the partial magazine, not a refilled one";
}

TEST(StepMagazineIntegrationTest, ImpalerSwapBackCancelsThePassiveReloadAndFires) {
    expectSwapBackCancelsThePassiveReloadAndFires(weapon::WeaponType::k_impaler_m);
}

TEST(StepMagazineIntegrationTest, PistolSwapBackCancelsThePassiveReloadAndFires) {
    expectSwapBackCancelsThePassiveReloadAndFires(weapon::WeaponType::k_pistol);
}

// Criterion 10: staying on the slot never cancels a running reload -- an R reload counts down
// every tick to completion and only then refills.
TEST(StepMagazineIntegrationTest, ManualReloadOnTheEquippedSlotRunsToCompletion) {
    GameMap const map = makeFlatTestMap();
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    std::size_t const slot = static_cast<std::size_t>(InventorySlot::k_weapon_3);
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[slot] = weapon::WeaponType::k_impaler_m;
    state.slots.current = static_cast<std::uint8_t>(slot);
    auto const partial = static_cast<std::uint8_t>(magazineRounds(spec.type) - 1);
    state.slots.magazine_rounds[slot] = partial;

    PlayerInputState reload;
    reload.intents.select_slot = state.slots.current;
    reload.intents.reload_pressed = true;
    state = step(state, reload, k_step_now, map).state;
    ASSERT_EQ(state.slots.magazine_reload_remaining[slot], magazineReload(spec.type));

    PlayerInputState stay;
    stay.intents.select_slot = state.slots.current;
    stay.controls.fire_held = true;
    stay.intents.fire_pressed = true;
    NanosecondI64 const tick = k_physics_tick_ns * ns;
    while (state.slots.magazine_reload_remaining[slot] > tick) {
        NanosecondI64 const before = state.slots.magazine_reload_remaining[slot];
        AgentStep const state_step = step(state, stay, k_step_now, map);
        state = state_step.state;
        ASSERT_EQ(state.slots.magazine_reload_remaining[slot], before - tick);
        ASSERT_EQ(state.slots.magazine_rounds[slot], partial);
        ASSERT_FALSE(state_step.output.fire_requested);
    }
    // The refill tick may fire at once; no fire input keeps the round count readable.
    PlayerInputState no_fire;
    no_fire.intents.select_slot = state.slots.current;
    state = step(state, no_fire, k_step_now, map).state;
    EXPECT_EQ(state.slots.magazine_reload_remaining[slot], 0 * ns);
    EXPECT_EQ(state.slots.magazine_rounds[slot], magazineRounds(spec.type));
}

// Non-magazine weapons: magazine_rounds/magazine_reload_remaining stay 0 forever, and their fire
// behaviour is unaffected (mirrors ChainGunSFiresEverySevenTicksMatchingItsOwnCooldown, the same
// scenario, now also asserting the magazine fields never move off 0).
TEST(StepMagazineIntegrationTest, NonMagazineWeaponsKeepBothMagazineFieldsAtZeroForever) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;

    for (int t = 0; t < 60; ++t) {
        state = step(state, input, k_step_now, map).state;
        for (NanosecondI64 const& remaining : state.slots.magazine_reload_remaining) {
            EXPECT_EQ(remaining, 0 * ns) << "tick " << t;
        }
        for (std::uint8_t const rounds : state.slots.magazine_rounds) {
            EXPECT_EQ(rounds, 0) << "tick " << t;
        }
    }
}

// PLAN-impaler: bolt_ex explodes with a small splash on top of its own (smaller) direct-hit
// damage -- since PLAN-weapon-behavior-everywhere one fuse after sticking to the ground; a plain
// bolt has no splash at all -- both descend identically and land at the same point, off a nearby
// agent's own capsule so only splash (never a direct hit) could ever reach it.
TEST(StepWorldProjectileExplosionTest, BoltExExplodesOnGroundContactWithSplashButPlainBoltDoesNot) {
    GameMap const map = makeFlatTestMap();
    ASSERT_TRUE(yieldPropertiesForWeapon(weapon::WeaponType::k_impaler_ex_s).has_explosion);
    ASSERT_FALSE(yieldPropertiesForWeapon(weapon::WeaponType::k_impaler_s).has_explosion);

    auto make_descending_bolt = [](weapon::WeaponType fired_by) {
        ProjectileState p;
        p.weapon = fired_by;
        p.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
        p.prev_position = p.position;
        p.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};
        return p;
    };
    PlayerState nearby = freshAgent();
    nearby.agent_id = 1;
    nearby.body.position = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};
    nearby.body.prev_position = nearby.body.position;

    WorldState ex_next;
    ex_next.projectiles = {make_descending_bolt(weapon::WeaponType::k_impaler_ex_s)};
    ex_next.agents = {nearby};
    WorldStepEvents ex_events;
    std::int64_t const ex_fuse_ticks = extension<weapon::Fuse>(weapon::WeaponType::k_impaler_ex_s)
                                           ->fuse_after_impact.numerical_value_in(ns) /
                                       k_physics_tick_ns;
    for (std::int64_t t = 0; t <= ex_fuse_ticks + 2 && ex_events.explosions.empty(); ++t) {
        ex_events = WorldStepEvents{};
        ex_next = stepWorld(ex_next, WorldInput{}, map, nullptr, &ex_events);
    }

    ASSERT_EQ(ex_events.explosions.size(), 1u);
    EXPECT_EQ(weapon::projectile(ex_events.explosions.front().weapon),
              weapon::ProjectileType::k_bolt);
    EXPECT_EQ(ex_events.explosions.front().weapon, weapon::WeaponType::k_impaler_ex_s);
    ASSERT_EQ(ex_next.agents.size(), 1u);
    EXPECT_LT(ex_next.agents[0].vitals.shield + ex_next.agents[0].vitals.armor,
              nearby.vitals.shield + nearby.vitals.armor)
        << "the nearby agent must take splash damage from the bolt_ex's blast";

    WorldState plain_world;
    plain_world.projectiles = {make_descending_bolt(weapon::WeaponType::k_impaler_s)};
    plain_world.agents = {nearby};
    WorldStepEvents plain_events;
    WorldState const plain_next = stepWorld(plain_world, WorldInput{}, map, nullptr, &plain_events);

    EXPECT_TRUE(plain_events.explosions.empty());
    ASSERT_EQ(plain_next.agents.size(), 1u);
    EXPECT_EQ(plain_next.agents[0].vitals.shield + plain_next.agents[0].vitals.armor,
              nearby.vitals.shield + nearby.vitals.armor)
        << "a plain bolt has no splash -- a nearby-but-not-hit agent must take no damage";
}

// PLAN-prenet-identity-and-blast: an ExplosionEvent names the same weapon as the Explosion built in
// the same stepWorld call, for a fired kinetic grenade-kind round AND for a non-grenade exploding
// round -- its payload is that weapon's.
TEST(StepWorldProjectileExplosionTest,
     ExplosionEventWeaponMatchesTheExplosionOfTheSameTickForAGrenadeAndOthers) {
    GameMap const map = makeFlatTestMap();

    ProjectileState kinetic_round;
    kinetic_round.weapon = weapon::WeaponType::k_thumper;
    kinetic_round.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    kinetic_round.prev_position = kinetic_round.position;
    kinetic_round.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    WorldState grenade_world;
    grenade_world.projectiles = {kinetic_round};
    WorldStepEvents grenade_events;
    WorldState const grenade_next =
        stepWorld(grenade_world, WorldInput{}, map, nullptr, &grenade_events);

    ASSERT_EQ(grenade_events.explosions.size(), 1u);
    EXPECT_EQ(grenade_events.explosions.front().weapon, weapon::WeaponType::k_thumper);
    EXPECT_EQ(weapon::payload(grenade_events.explosions.front().weapon),
              weapon::PayloadType::k_impulse);
    ASSERT_EQ(grenade_next.explosions.size(), 1u);
    EXPECT_EQ(grenade_next.explosions.front().source_weapon,
              grenade_events.explosions.front().weapon)
        << "the event's weapon must match the Explosion built in the very same stepWorld call";

    ProjectileState bolt_ex;
    bolt_ex.weapon = weapon::WeaponType::k_impaler_ex_s;
    bolt_ex.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    bolt_ex.prev_position = bolt_ex.position;
    bolt_ex.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    WorldState bolt_next;
    bolt_next.projectiles = {bolt_ex};
    WorldStepEvents bolt_events;
    std::int64_t const bolt_fuse_ticks =
        extension<weapon::Fuse>(bolt_ex.weapon)->fuse_after_impact.numerical_value_in(ns) /
        k_physics_tick_ns;
    for (std::int64_t t = 0; t <= bolt_fuse_ticks + 2 && bolt_events.explosions.empty(); ++t) {
        bolt_events = WorldStepEvents{};
        bolt_next = stepWorld(bolt_next, WorldInput{}, map, nullptr, &bolt_events);
    }

    ASSERT_EQ(bolt_events.explosions.size(), 1u);
    EXPECT_EQ(bolt_events.explosions.front().weapon, weapon::WeaponType::k_impaler_ex_s);
    ASSERT_EQ(bolt_next.explosions.size(), 1u);
    EXPECT_EQ(bolt_next.explosions.front().source_weapon, bolt_events.explosions.front().weapon);
}

// --- Multi-pellet fire (shotgun): stepWorld's own fire loop (world_step.cpp)
// spawns weapon::describe(...).firing.pellets projectiles per fire request, one FireEvent
// each, with the spec's weapon copied onto every one of them -- this
// is stepWorld's loop, not step()'s or spawnFiredProjectile's own contract
// (see projectile_test.cc for that). ---

TEST(StepWorldPelletsTest, ShotgunFireRequestSpawnsSixPelletsWithConsecutiveIdsAndEvents) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = freshAgent();
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agent.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_shotgun;
    agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    world.agents.push_back(agent);

    PlayerInputState in;
    in.intents.select_slot = agent.slots.current;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    // Far enough ahead that the capsule's own height offset from `position`
    // (unspecified here) is negligible next to the distance -- the aim
    // direction is effectively +x for every pellet.
    in.controls.aim_target = Vec3Point<ExactLength>{500'000 * mm, 0 * mm, 0 * mm};

    WorldInput input_msg;
    input_msg.agent_inputs.push_back(in);
    std::uint64_t const spawned_before = world.agents.front().projectiles_spawned;
    WorldStepEvents events;
    world = stepWorld(world, input_msg, map, nullptr, &events);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents.front().projectiles_spawned, spawned_before + 6)
        << "projectiles_spawned must advance by the shotgun's own pellet count";
    EXPECT_EQ(events.fires.size(), 6u) << "one FireEvent per pellet";
    ASSERT_EQ(world.projectiles.size(), 6u);

    std::vector<std::uint64_t> ids;
    for (ProjectileState const& p : world.projectiles) ids.push_back(p.id);
    std::sort(ids.begin(), ids.end());
    for (std::size_t i = 1; i < ids.size(); ++i) {
        EXPECT_EQ(ids[i], ids[i - 1] + 1) << "pellet ids must be consecutive";
    }

    Vec3d const aim_dir{1.0, 0.0, 0.0};
    std::vector<Vec3d> dirs;
    for (ProjectileState const& p : world.projectiles) {
        EXPECT_EQ(p.weapon, weapon::WeaponType::k_shotgun);
        Vec3d const v{static_cast<double>(p.velocity.x.numerical_value_in(mm / s)),
                      static_cast<double>(p.velocity.y.numerical_value_in(mm / s)),
                      static_cast<double>(p.velocity.z.numerical_value_in(mm / s))};
        dirs.push_back(normalized(v));
    }
    for (std::size_t i = 0; i < dirs.size(); ++i) {
        double const cos_to_aim = dot(dirs[i], aim_dir);
        EXPECT_GT(cos_to_aim, std::cos(5.0 * std::numbers::pi / 180.0))
            << "pellet " << i << " strayed more than 5 degrees from the aim";
        for (std::size_t j = i + 1; j < dirs.size(); ++j) {
            EXPECT_LT(dot(dirs[i], dirs[j]), 1.0 - 1e-6)
                << "pellets " << i << " and " << j << " fired in the exact same direction";
        }
    }
}

TEST(StepWorldPelletsTest, DiscLauncherLFireRequestSpawnsOneProjectileAtItsOwnDamagePercent) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = freshAgent();
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agent.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_disc_launcher_l;
    agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    world.agents.push_back(agent);

    PlayerInputState in;
    in.intents.select_slot = agent.slots.current;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    in.controls.aim_target = Vec3Point<ExactLength>{500'000 * mm, 0 * mm, 0 * mm};

    WorldInput input_msg;
    input_msg.agent_inputs.push_back(in);
    world = stepWorld(world, input_msg, map);

    ASSERT_EQ(world.projectiles.size(), 1u);
    EXPECT_EQ(projectileBody(world.projectiles.front()), weapon::ProjectileType::k_disc);
    EXPECT_EQ(world.projectiles.front().weapon, weapon::WeaponType::k_disc_launcher_l);
}

// Smoke test, through the same stepWorld() entry point the app uses: a fired projectile carries
// its firer's own team (ProjectileState::owner_team's own comment) -- stamped once at spawn, not
// left at the struct's default-team 0, so a later explosion (applyExplosionForce) can resolve
// friendly fire off the projectile itself even once the firer is gone (ISSUES.md "A dead firer's
// splash ignores friendly fire").
TEST(StepWorldPelletsTest, FiredProjectileCarriesTheFirersTeam) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = freshAgent();
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agent.team_id = 2;
    agent.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_disc_launcher_l;
    agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    world.agents.push_back(agent);

    PlayerInputState in;
    in.intents.select_slot = agent.slots.current;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    in.controls.aim_target = Vec3Point<ExactLength>{500'000 * mm, 0 * mm, 0 * mm};

    WorldInput input_msg;
    input_msg.agent_inputs.push_back(in);
    world = stepWorld(world, input_msg, map);

    ASSERT_EQ(world.projectiles.size(), 1u);
    EXPECT_EQ(world.projectiles.front().owner_team, 2);
}

// --- Shield: per "csvs/unbound - numbers - armors.csv", 500 hitpoints,
// genuinely global (unlike armor/energy), regen gated by a 3s no-damage
// window then an exponential hp/s rate. ---

TEST(ShieldRegenRateHpPerSecondTest, MonotonicallyIncreasesWithElapsedTime) {
    EXPECT_LT(shieldRegenRateHpPerSecond(0.0), shieldRegenRateHpPerSecond(1.0));
    EXPECT_LT(shieldRegenRateHpPerSecond(1.0), shieldRegenRateHpPerSecond(2.0));
}

TEST(ShieldRegenRateHpPerSecondTest, MatchesTheTunedFormulaAtASamplePoint) {
    // e^(1 + 1.5t) -- retuned slower than the CSV's literal 4.5 slope
    // (see shieldRegenRateHpPerSecond's comment); spot-check at t=1.
    EXPECT_NEAR(shieldRegenRateHpPerSecond(1.0), std::exp(1.0 + 1.5), 1e-9);
}

// Regression pin for the "2s more to fill" tuning request: integrating
// the rate from an empty shield should take roughly 3.5s after the gate
// opens to reach the max, not the previous (faster) curve's ~1.5s.
TEST(ShieldRegenRateHpPerSecondTest,
     EmptyShieldTakesRoughlyThreeAndAHalfSecondsToFillAfterGateOpens) {
    double shield_hp = 0.0;
    constexpr double k_dt_seconds = 0.001;
    double seconds_since_gate_opened = 0.0;
    while (shield_hp < static_cast<double>(k_shield_max_hitpoints) &&
           seconds_since_gate_opened < 10.0) {
        shield_hp += shieldRegenRateHpPerSecond(seconds_since_gate_opened) * k_dt_seconds;
        seconds_since_gate_opened += k_dt_seconds;
    }
    EXPECT_NEAR(seconds_since_gate_opened, 3.5, 0.3);
}

TEST(StepTest, ShieldDoesNotRegenBeforeTheNoDamageWindowElapses) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.vitals.shield = 100;
    TickPoint const prev_tick = tickFromNanos(2'000'000'000);  // 2s since last_damage
    state.vitals.last_damage = tickFromNanos(0);               // < the 3s gate
    PlayerInputState const input;

    PlayerState const next = step(state, input, prev_tick + k_physics_tick_ns * ns, map).state;

    EXPECT_EQ(next.vitals.shield, 100);
}

TEST(StepTest, ShieldRegeneratesOnceTheNoDamageWindowElapsesAndClampsAtMax) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.vitals.shield = k_shield_max_hitpoints - 1;
    // Comfortably past the 3s gate, where the curve's rate is already
    // enormous -- a single tick should be enough to clamp at the max.
    TickPoint const prev_tick = tickFromNanos(10'000'000'000);
    state.vitals.last_damage = tickFromNanos(0);
    PlayerInputState const input;

    PlayerState const next = step(state, input, prev_tick + k_physics_tick_ns * ns, map).state;

    EXPECT_EQ(next.vitals.shield, k_shield_max_hitpoints);
}

TEST(StepTest, ShieldRegenLeavesLastDamageNsUnchanged) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.vitals.shield = 100;
    TickPoint const prev_tick = tickFromNanos(10'000'000'000);
    state.vitals.last_damage = tickFromNanos(0);
    PlayerInputState const input;

    PlayerState const next = step(state, input, prev_tick + k_physics_tick_ns * ns, map).state;

    EXPECT_EQ(next.vitals.last_damage,
              tickFromNanos(0));  // only applyDamage() ever moves this forward
}

// PLAN-night9-shield-flash: last_shield_block is "inert for the sim itself -- stepWorld never
// reads it, only overwrites it" (PlayerState's own field doc) -- step() itself must carry it
// through completely unchanged, the same "only applyDamage() ever moves this forward" contract
// as last_damage above.
TEST(StepTest, StepCarriesLastShieldBlockUnchanged) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    TickPoint const prev_tick = tickFromNanos(10'000'000'000);
    state.vitals.last_shield_block = tickFromNanos(3'000'000'000);
    PlayerInputState const input;

    PlayerState const next = step(state, input, prev_tick + k_physics_tick_ns * ns, map).state;

    EXPECT_EQ(next.vitals.last_shield_block, tickFromNanos(3'000'000'000));
}

// Regression test for step()'s own documented contract: a never-damaged
// agent (last_damage == nullopt) has its regen gate open since tick 0, NOT
// treated as "damaged exactly k_shield_regen_delay ago, forever" (which
// would freeze the ramp's elapsed-time input at 0 and stall the shield at
// whatever value it started at). Checked two ways in one continuous run:
// within the same number of ticks a freshly-damaged agent contractually
// shows zero regen (DamagedAgentDoesNotRegenWithinTheNoDamageDelay below),
// a never-damaged one has already started climbing; continuing on, it
// reaches the max exactly like a never-damaged DeployableState does.
TEST(StepTest, NeverDamagedAgentRegeneratesFromTickZeroAndReachesMax) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.vitals.shield = 100;
    ASSERT_FALSE(state.vitals.last_damage.has_value());  // test setup: genuinely never damaged
    PlayerInputState const input;

    std::int64_t const gate_ticks = toNanos(k_shield_regen_delay) / k_physics_tick_ns;
    TickPoint now = tickFromNanos(0);
    auto const step_once = [&] {
        now = now + k_physics_tick_ns * ns;
        state = step(state, input, now, map).state;
    };
    for (std::int64_t i = 0; i < gate_ticks - 1; ++i) step_once();
    EXPECT_GT(state.vitals.shield, 100)
        << "a never-damaged agent's regen gate is open since tick 0 -- it must already be "
           "climbing within the same window a freshly-damaged agent is still gated shut";
    ASSERT_FALSE(state.vitals.last_damage.has_value())
        << "step().state must never fabricate a last_damage value for a never-damaged agent";

    for (int i = 0; i < 2000; ++i) step_once();
    EXPECT_EQ(state.vitals.shield, k_shield_max_hitpoints);
}

// The other half of the same contract, from the opposite starting point: an
// agent damaged at tick 0 must NOT regen at all while still within the
// no-damage delay -- the exact-tick-boundary counterpart to
// ShieldDoesNotRegenBeforeTheNoDamageWindowElapses above, using the named
// delay constant instead of an arbitrary literal.
TEST(StepTest, DamagedAgentDoesNotRegenWithinTheNoDamageDelay) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.vitals.shield = 100;
    state.vitals.last_damage = tickFromNanos(0);
    PlayerInputState const input;

    std::int64_t const gate_ticks = toNanos(k_shield_regen_delay) / k_physics_tick_ns;
    TickPoint now = tickFromNanos(0);
    for (std::int64_t i = 0; i < gate_ticks - 1; ++i) {
        now = now + k_physics_tick_ns * ns;
        state = step(state, input, now, map).state;
    }

    EXPECT_EQ(state.vitals.shield, 100) << "shield moved before the regen gate elapsed";
}

// ...and past that same boundary, it does: once the no-damage delay has
// fully elapsed, the previously-shut gate opens and the shield starts
// climbing.
TEST(StepTest, DamagedAgentRegeneratesOnceTheDelayHasElapsed) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.vitals.shield = 100;
    state.vitals.last_damage = tickFromNanos(0);
    PlayerInputState const input;

    // Comfortably past the boundary: the ramp's rate is tiny in the first
    // instant the gate opens (rate(0) applied over a single 10ms tick is
    // well under a whole hitpoint, so an exact-boundary tick alone can
    // truncate away to nothing), but it grows steeply -- see
    // shieldRegenRateHpPerSecond's own MonotonicallyIncreasesWithElapsedTime
    // and EmptyShieldTakesRoughlyThreeAndAHalfSecondsToFillAfterGateOpens
    // tests above -- so a few extra seconds past the boundary must show
    // visible growth.
    std::int64_t const gate_ticks = toNanos(k_shield_regen_delay) / k_physics_tick_ns;
    TickPoint now = tickFromNanos(0);
    for (std::int64_t i = 0; i < gate_ticks + 300; ++i) {
        now = now + k_physics_tick_ns * ns;
        state = step(state, input, now, map).state;
    }

    EXPECT_GT(state.vitals.shield, 100)
        << "shield must have regenerated once the delay fully elapsed";
}

// --- Overcharge (PLAN-shock-payload-flag-drop): PlayerState::vitals.overcharge_remaining_ns's own
// doc -- "decays by dt each tick in step(), which skips ONLY the not-jetting regen line while this
// is positive (jet/edge-hold drain are unaffected)". ---

// While overcharged, a standing (non-jetting) agent below its energy max never gains energy; once
// the window decays to 0, ordinary regen resumes.
TEST(StepTest, OverchargeSuppressesEnergyRegenUntilItDecaysToZeroThenRegenResumes) {
    GameMap const map = makeFlatTestMap();
    PlayerState a = freshAgent();
    a.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    a.vitals.energy = 100;  // a small pool, so regen (once it resumes) is visible
    a.vitals.overcharge_remaining_ns = k_overcharge_ns;
    PlayerInputState const in;  // nothing held: no jet/ski/attach, so this is the pure regen path

    bool regenerated_while_overcharged = false;
    NanosecondI64 previous_overcharge = a.vitals.overcharge_remaining_ns;
    for (int t = 0; t < 400; ++t) {  // 4s: comfortably past the 1s window
        std::int32_t const energy_before = a.vitals.energy;
        a = step(a, in, k_step_now, map).state;
        if (previous_overcharge > 0 * ns && a.vitals.energy != energy_before) {
            regenerated_while_overcharged = true;
        }
        EXPECT_LE(a.vitals.overcharge_remaining_ns, previous_overcharge) << "tick " << t;
        previous_overcharge = a.vitals.overcharge_remaining_ns;
    }

    EXPECT_FALSE(regenerated_while_overcharged);
    EXPECT_EQ(a.vitals.overcharge_remaining_ns, 0 * ns);
    EXPECT_GT(a.vitals.energy, 100) << "regen must have resumed once overcharge cleared";
}

// Jet drain is unaffected by overcharge -- an overcharged agent jetting for the same duration ends
// at exactly the same energy as an otherwise-identical, never-overcharged one.
TEST(StepTest, OverchargeNeverBlocksJetDrain) {
    GameMap const map = makeFlatTestMap();
    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;

    PlayerState baseline = freshAgent();
    baseline.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    for (int t = 0; t < 30; ++t) baseline = step(baseline, in, k_step_now, map).state;

    PlayerState overcharged = freshAgent();
    overcharged.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    overcharged.vitals.overcharge_remaining_ns = k_overcharge_ns;
    for (int t = 0; t < 30; ++t) overcharged = step(overcharged, in, k_step_now, map).state;

    EXPECT_LT(overcharged.vitals.energy, 1000) << "test setup: jetting must actually drain energy";
    EXPECT_EQ(overcharged.vitals.energy, baseline.vitals.energy)
        << "jet drain must be identical regardless of overcharge";
}

// isOvercharged (state.hpp): "overcharge_remaining_ns > 0" -- the Test contract's own named
// values (0, 1ns, k_overcharge_ns).
TEST(IsOverchargedTest, ZeroIsNotOvercharged) {
    PlayerState state = freshAgent();
    state.vitals.overcharge_remaining_ns = 0 * ns;
    EXPECT_FALSE(isOvercharged(state));
}

TEST(IsOverchargedTest, OneNanosecondIsOvercharged) {
    PlayerState state = freshAgent();
    state.vitals.overcharge_remaining_ns = 1 * ns;
    EXPECT_TRUE(isOvercharged(state));
}

TEST(IsOverchargedTest, TheFullOverchargeDurationIsOvercharged) {
    PlayerState state = freshAgent();
    state.vitals.overcharge_remaining_ns = k_overcharge_ns;
    EXPECT_TRUE(isOvercharged(state));
}

// The decay is affine (dt per tick): a timer starting at exactly k_overcharge_ns reads positive
// through the tick before its own duration/tick-length boundary and reads exactly 0 on that
// boundary tick, never earlier -- derived from the two constants, not a pinned "100".
TEST(StepTest, OverchargeReachesExactlyZeroOnTheTickItsOwnDurationDivides) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.vitals.overcharge_remaining_ns = k_overcharge_ns;
    PlayerInputState const in;  // nothing held

    std::int64_t const ticks_to_expiry = toNanos(k_overcharge_ns) / k_physics_tick_ns;
    ASSERT_GT(ticks_to_expiry, 0);
    for (std::int64_t t = 0; t < ticks_to_expiry - 1; ++t)
        state = step(state, in, k_step_now, map).state;
    EXPECT_GT(state.vitals.overcharge_remaining_ns, 0 * ns) << "one tick short of its own expiry";

    state = step(state, in, k_step_now, map).state;
    EXPECT_EQ(state.vitals.overcharge_remaining_ns, 0 * ns) << "the exact expiry tick";
}

// Design: "a triggered dash sets the dasher's overcharge to the suit's dashOverchargeNs()" -- the
// dash tick's own output.
TEST(StepTest, DashSetsOverchargeToTheFullDurationOnTheDashTick) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    ASSERT_EQ(state.vitals.overcharge_remaining_ns, 0 * ns);

    PlayerInputState input;
    input.controls.jet_held = true;
    input.intents.dash_pressed = true;
    input.controls.move_right = true;
    PlayerState const next = step(state, input, k_step_now, map).state;

    EXPECT_GT(next.body.velocity.x, dashImpulse(suit::SuitType::k_light, 0.0) * 0.9)
        << "test setup: the dash must fire";
    EXPECT_EQ(next.vitals.overcharge_remaining_ns, dashOverchargeNs(suit::SuitType::k_light));
}

// Test contract (d): a dash refused for lack of energy neither moves the agent nor overcharges it.
TEST(StepTest, DashWithInsufficientEnergyNeitherMovesNorOverchargesTheAgent) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.vitals.energy =
        suit::describe(suit::SuitType::k_light).dash_energy_cost - 1;  // just short of the cost

    PlayerInputState input;
    input.controls.jet_held = true;
    input.intents.dash_pressed = true;
    input.controls.move_right = true;
    PlayerState const next = step(state, input, k_step_now, map).state;

    EXPECT_LT(next.body.velocity.x, dashImpulse(suit::SuitType::k_light, 0.0) * 0.5)
        << "an underfunded dash must not deliver its impulse";
    EXPECT_EQ(next.vitals.overcharge_remaining_ns, 0 * ns);
}

// Dashing while a shorter overcharge is running raises it to the dash's full duration, however
// little was left.
TEST(StepTest, DashingWhileBrieflyOverchargedRaisesToTheDashDuration) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.vitals.overcharge_remaining_ns = 1 * ns;  // about to expire

    PlayerInputState input;
    input.controls.jet_held = true;
    input.intents.dash_pressed = true;
    input.controls.move_right = true;
    PlayerState const next = step(state, input, k_step_now, map).state;

    EXPECT_EQ(next.vitals.overcharge_remaining_ns, dashOverchargeNs(suit::SuitType::k_light))
        << "a fresh dash must raise the overcharge to its full duration even a tick from expiry";
}

// --- PLAN-dash-energy-and-magazine-swap: per-suit dash impulse, cost and regen pause. ---

// High above a flat map with full energy and no velocity, so nothing lands within the overcharge.
PlayerState airborneAtRestWithFullEnergy(suit::SuitType suit) {
    PlayerState state = freshAgent();
    state.suit_type = suit;
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 500'000 * mm};
    state.body.prev_position = state.body.position;
    state.vitals.energy = suit::describe(suit).energy;
    return state;
}

PlayerInputState dashRightInput() {
    PlayerInputState input;
    input.intents.dash_pressed = true;
    input.controls.move_right = true;
    return input;
}

// Criterion 4: from rest in the air, one dash adds dashImpulse(suit, 0) horizontally, costs exactly
// dashEnergyCost() and leaves exactly dashOverchargeNs().
void expectDashFromRestMatchesTheSuit(suit::SuitType suit) {
    GameMap const map = makeFlatTestMap();
    PlayerState const state = airborneAtRestWithFullEnergy(suit);
    PlayerState const next = step(state, dashRightInput(), k_step_now, map).state;

    EXPECT_GT(next.body.velocity.x, dashImpulse(suit, 0.0) * 0.9) << suit::displayName(suit);
    EXPECT_LE(next.body.velocity.x, dashImpulse(suit, 0.0) * 1.0) << suit::displayName(suit);
    // step() doc: the dash deducts exactly dashEnergyCost() and its own tick still regenerates like
    // any tick whose prev is not overcharged, so the price is the difference from an idle tick,
    // taken a little below full so the cap on the idle tick's regen does not hide it.
    PlayerState below_full = state;
    below_full.vitals.energy =
        suit::describe(suit).energy - suit::describe(suit).energy_regen_per_second / 10;
    ASSERT_GE(below_full.vitals.energy, suit::describe(suit).dash_energy_cost)
        << "test setup: " << suit::displayName(suit);
    PlayerState const idle = step(below_full, PlayerInputState{}, k_step_now, map).state;
    PlayerState const dashed = step(below_full, dashRightInput(), k_step_now, map).state;
    EXPECT_EQ(idle.vitals.energy - dashed.vitals.energy, suit::describe(suit).dash_energy_cost)
        << suit::displayName(suit);
    EXPECT_EQ(next.vitals.overcharge_remaining_ns, dashOverchargeNs(suit))
        << suit::displayName(suit);
}

TEST(StepDashEnergyTest, DashFromRestAddsTheImpulseCostsTheCostAndOverchargesPerSuit) {
    expectDashFromRestMatchesTheSuit(suit::SuitType::k_light);
    expectDashFromRestMatchesTheSuit(suit::SuitType::k_medium);
    expectDashFromRestMatchesTheSuit(suit::SuitType::k_heavy);
}

// Criterion 5 and the boundary: no regen on any tick whose prev is still overcharged (the last is
// tick ceil(dashOverchargeNs / tick) after the dash), regen on the first tick after that.
void expectNoRegenUntilTheDashOverchargeRunsOut(suit::SuitType suit) {
    GameMap const map = makeFlatTestMap();
    PlayerState state =
        step(airborneAtRestWithFullEnergy(suit), dashRightInput(), k_step_now, map).state;
    ASSERT_EQ(state.vitals.overcharge_remaining_ns, dashOverchargeNs(suit))
        << "test setup: the dash must fire for " << suit::displayName(suit);
    std::int32_t const after_dash = state.vitals.energy;
    ASSERT_LT(after_dash, suit::describe(suit).energy) << "test setup: room to regenerate";

    std::int64_t const overcharge = toNanos(dashOverchargeNs(suit));
    std::int64_t const blocked_ticks = (overcharge + k_physics_tick_ns - 1) / k_physics_tick_ns;
    PlayerInputState const idle;
    for (std::int64_t t = 1; t <= blocked_ticks; ++t) {
        ASSERT_TRUE(isOvercharged(state)) << suit::displayName(suit) << " tick " << t;
        state = step(state, idle, k_step_now, map).state;
        EXPECT_EQ(state.vitals.energy, after_dash)
            << suit::displayName(suit) << " regen during overcharge, tick " << t;
    }
    ASSERT_FALSE(isOvercharged(state)) << suit::displayName(suit) << ": the boundary tick";

    state = step(state, idle, k_step_now, map).state;
    EXPECT_GT(state.vitals.energy, after_dash)
        << suit::displayName(suit) << ": first free tick must regenerate";
}

TEST(StepDashEnergyTest, NoRegenWhileTheDashOverchargeRunsAndRegenOnTheFirstFreeTickPerSuit) {
    expectNoRegenUntilTheDashOverchargeRunsOut(suit::SuitType::k_light);
    expectNoRegenUntilTheDashOverchargeRunsOut(suit::SuitType::k_medium);
    expectNoRegenUntilTheDashOverchargeRunsOut(suit::SuitType::k_heavy);
}

// Criterion 6: a dash never shortens a longer overcharge -- the decayed longer value stays.
TEST(StepDashEnergyTest, DashDuringALongerOverchargeKeepsTheDecayedLongerValue) {
    GameMap const map = makeFlatTestMap();
    NanosecondI64 const longer =
        dashOverchargeNs(suit::SuitType::k_light) + 50 * k_physics_tick_ns * ns;
    PlayerState state = airborneAtRestWithFullEnergy(suit::SuitType::k_light);
    state.vitals.overcharge_remaining_ns = longer;

    PlayerState const next = step(state, dashRightInput(), k_step_now, map).state;

    ASSERT_GT(next.body.velocity.x, dashImpulse(suit::SuitType::k_light, 0.0) * 0.9)
        << "test setup: the dash must fire";
    EXPECT_EQ(next.vitals.overcharge_remaining_ns, longer - k_physics_tick_ns * ns);
}

// Smoke: a light suit in the air dashes three times from full energy; with regen paused the
// fourth request is refused; once the overcharge expires energy rises again.
TEST(StepDashEnergyTest, LightSuitDashesThreeTimesThenIsRefusedThenRegenerates) {
    GameMap const map = makeFlatTestMap();
    ASSERT_GE(suit::describe(suit::SuitType::k_light).energy,
              3 * suit::describe(suit::SuitType::k_light).dash_energy_cost)
        << "test setup: three dashes must be affordable";
    ASSERT_LT(suit::describe(suit::SuitType::k_light).energy -
                  3 * suit::describe(suit::SuitType::k_light).dash_energy_cost +
                  static_cast<std::int32_t>(
                      suit::describe(suit::SuitType::k_light).energy_regen_per_second *
                      k_physics_tick_ns / 1'000'000'000LL),
              suit::describe(suit::SuitType::k_light).dash_energy_cost)
        << "test setup: a fourth must not be, even with the first dash tick's own regen";
    PlayerState state = airborneAtRestWithFullEnergy(suit::SuitType::k_light);
    PlayerInputState const idle;
    // Enough idle ticks to separate the dash edges, far inside one overcharge.
    int const gap_ticks = 3;

    for (int dash = 1; dash <= 3; ++dash) {
        std::int32_t const before = state.vitals.energy;
        state = step(state, dashRightInput(), k_step_now, map).state;
        ASSERT_EQ(state.vitals.overcharge_remaining_ns, dashOverchargeNs(suit::SuitType::k_light))
            << "dash " << dash;
        // Dashes 2 and 3 start overcharged, so nothing regenerates on their tick.
        if (dash > 1)
            EXPECT_EQ(before - state.vitals.energy,
                      suit::describe(suit::SuitType::k_light).dash_energy_cost)
                << dash;
        for (int t = 0; t < gap_ticks; ++t) state = step(state, idle, k_step_now, map).state;
    }

    std::int32_t const drained = state.vitals.energy;
    NanosecondI64 const overcharge_before = state.vitals.overcharge_remaining_ns;
    state = step(state, dashRightInput(), k_step_now, map).state;
    EXPECT_EQ(state.vitals.energy, drained)
        << "the fourth dash must be refused, and nothing regenerates";
    EXPECT_EQ(state.vitals.overcharge_remaining_ns, overcharge_before - k_physics_tick_ns * ns)
        << "a refused dash must not overcharge";

    while (isOvercharged(state)) state = step(state, idle, k_step_now, map).state;
    state = step(state, idle, k_step_now, map).state;
    EXPECT_GT(state.vitals.energy, drained) << "energy must rise once the overcharge has expired";
}

// --- applyDamage: shield absorbs first, overflow reaches armor (floored
// at 0), and it's what gates shield regen via last_damage. ---

TEST(ApplyDamageTest, FullyAbsorbedByShieldWhenWithinRemainingShield) {
    PlayerState state = freshAgent();
    state.vitals.shield = 100;
    state.vitals.armor = 500;

    applyDamage(state, 60, tickFromNanos(1'000'000'000));

    EXPECT_EQ(state.vitals.shield, 40);
    EXPECT_EQ(state.vitals.armor, 500);
    EXPECT_EQ(state.vitals.last_damage, tickFromNanos(1'000'000'000));
}

TEST(ApplyDamageTest, OverflowPastShieldReachesArmor) {
    PlayerState state = freshAgent();
    state.vitals.shield = 50;
    state.vitals.armor = 500;

    applyDamage(state, 80, tickFromNanos(1'000'000'000));

    EXPECT_EQ(state.vitals.shield, 0);
    EXPECT_EQ(state.vitals.armor, 470);  // 30 overflow
}

TEST(ApplyDamageTest, ArmorFloorsAtZeroRatherThanGoingNegative) {
    PlayerState state = freshAgent();
    state.vitals.shield = 0;
    state.vitals.armor = 10;

    applyDamage(state, 1000, tickFromNanos(1'000'000'000));

    EXPECT_EQ(state.vitals.armor, 0);
}

TEST(ApplyDamageTest, NonPositiveDamageIsANoOpIncludingTheRegenGate) {
    PlayerState state = freshAgent();
    state.vitals.shield = 100;
    state.vitals.armor = 500;
    state.vitals.last_damage = std::nullopt;  // never damaged

    applyDamage(state, 0, tickFromNanos(1'000'000'000));

    EXPECT_EQ(state.vitals.shield, 100);
    EXPECT_EQ(state.vitals.armor, 500);
    EXPECT_FALSE(state.vitals.last_damage.has_value());  // a no-op must not open the gate
}

// PLAN-spawn-funnel: the spawn orb's invulnerability -- a no-op returning 0, shield/armor/
// last_damage all untouched, while spawn_hold_remaining_ns > 0.
TEST(ApplyDamageTest, NoOpWhileHeldTouchingNothingIncludingTheRegenGate) {
    PlayerState state = freshAgent();
    state.vitals.shield = 200;
    state.vitals.armor = 500;
    state.vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    state.vitals.last_damage = std::nullopt;

    std::int32_t const removed = applyDamage(state, 100, tickFromNanos(1'000'000'000));

    EXPECT_EQ(removed, 0);
    EXPECT_EQ(state.vitals.shield, 200);
    EXPECT_EQ(state.vitals.armor, 500);
    EXPECT_FALSE(state.vitals.last_damage.has_value());
}

// ---------------------------------------------------------------------------
// PLAN-night9-shield-flash: applyDamage's own \detail -- "Also sets `last_shield_block` to `now`
// whenever the shield portion actually removed (`shield_absorbed`, before the armor overflow) is
// > 0 -- a hit that lands entirely on armor (shield already at 0) leaves it untouched" -- plus the
// same no-op-below-zero / spawn-hold gates that leave last_damage untouched above.
// ---------------------------------------------------------------------------

TEST(ApplyDamageTest, SetsLastShieldBlockWhenShieldAbsorbsDamage) {
    PlayerState state = freshAgent();
    state.vitals.shield = 100;
    state.vitals.armor = 500;

    applyDamage(state, 60, tickFromNanos(1'000'000'000));

    EXPECT_EQ(state.vitals.last_shield_block, tickFromNanos(1'000'000'000));
}

// The overflow case (shield_absorbed > 0 even though it doesn't cover the whole hit) still counts
// as a block -- the doc's own gate is "shield_absorbed > 0", not "the hit landed entirely within
// the shield".
TEST(ApplyDamageTest, SetsLastShieldBlockWhenDamageSpillsFromShieldIntoArmor) {
    PlayerState state = freshAgent();
    state.vitals.shield = 50;
    state.vitals.armor = 500;

    applyDamage(state, 80, tickFromNanos(1'000'000'000));  // 50 shield + 30 armor overflow

    EXPECT_EQ(state.vitals.last_shield_block, tickFromNanos(1'000'000'000));
}

TEST(ApplyDamageTest, LeavesLastShieldBlockUnchangedWhenShieldIsAlreadyZero) {
    PlayerState state = freshAgent();
    state.vitals.shield = 0;
    state.vitals.armor = 500;
    state.vitals.last_shield_block = tickFromNanos(100'000'000);  // sentinel: some earlier block

    applyDamage(state, 50, tickFromNanos(1'000'000'000));  // lands entirely on armor

    EXPECT_EQ(state.vitals.last_shield_block, tickFromNanos(100'000'000));
}

TEST(ApplyDamageTest, NonPositiveDamageLeavesLastShieldBlockUnchanged) {
    PlayerState state = freshAgent();
    state.vitals.shield = 100;
    state.vitals.armor = 500;
    state.vitals.last_shield_block = std::nullopt;

    applyDamage(state, 0, tickFromNanos(1'000'000'000));

    EXPECT_FALSE(state.vitals.last_shield_block.has_value());
}

// PLAN-spawn-funnel: the same invulnerability gate as last_damage -- a no-op while
// spawn_hold_remaining_ns > 0 leaves last_shield_block untouched too.
TEST(ApplyDamageTest, NoOpWhileHeldLeavesLastShieldBlockUnchanged) {
    PlayerState state = freshAgent();
    state.vitals.shield = 200;
    state.vitals.armor = 500;
    state.vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    state.vitals.last_shield_block = std::nullopt;

    applyDamage(state, 100, tickFromNanos(1'000'000'000));

    EXPECT_FALSE(state.vitals.last_shield_block.has_value());
}

// ---------------------------------------------------------------------------
// PLAN-hurt-ring: recordDamageDirection -- last_damage_yaw becomes the world yaw of
// toward_origin_mm's horizontal part, core/angle.hpp convention (0 = +x, increasing toward +y).
// Diagonal comparisons tolerate one quantum, since yawToQuantum(pi/4) and atan2(1, 1) can round
// to adjacent quanta.
// ---------------------------------------------------------------------------

namespace {
void expectYawWithinOneQuantum(std::uint16_t actual, double expected_radians) {
    std::uint16_t const expected = yawToQuantum(expected_radians);
    int const diff = static_cast<int>(actual) - static_cast<int>(expected);
    EXPECT_LE(std::abs(diff), 1) << "actual=" << actual << " expected=" << expected;
}
}  // namespace

TEST(RecordDamageDirectionTest, PlusXGivesYawZero) {
    PlayerState state = freshAgent();
    recordDamageDirection(state, Vec3<double>{1000.0, 0.0, 0.0});
    expectYawWithinOneQuantum(state.vitals.last_damage_yaw, 0.0);
}

TEST(RecordDamageDirectionTest, PlusYGivesYawQuarterTurn) {
    PlayerState state = freshAgent();
    recordDamageDirection(state, Vec3<double>{0.0, 1000.0, 0.0});
    expectYawWithinOneQuantum(state.vitals.last_damage_yaw, std::numbers::pi / 2.0);
}

TEST(RecordDamageDirectionTest, MinusXGivesYawHalfTurn) {
    PlayerState state = freshAgent();
    recordDamageDirection(state, Vec3<double>{-1000.0, 0.0, 0.0});
    expectYawWithinOneQuantum(state.vitals.last_damage_yaw, std::numbers::pi);
}

TEST(RecordDamageDirectionTest, MinusYGivesYawNegativeQuarterTurn) {
    PlayerState state = freshAgent();
    recordDamageDirection(state, Vec3<double>{0.0, -1000.0, 0.0});
    expectYawWithinOneQuantum(state.vitals.last_damage_yaw, -std::numbers::pi / 2.0);
}

TEST(RecordDamageDirectionTest, DiagonalMatchesAtan2) {
    PlayerState state = freshAgent();
    recordDamageDirection(state, Vec3<double>{1000.0, 1000.0, 0.0});
    expectYawWithinOneQuantum(state.vitals.last_damage_yaw, std::numbers::pi / 4.0);
}

TEST(RecordDamageDirectionTest, ZOnlyVectorLeavesYawUnchanged) {
    PlayerState state = freshAgent();
    state.vitals.last_damage_yaw = yawToQuantum(1.23);
    recordDamageDirection(state, Vec3<double>{0.0, 0.0, 5000.0});
    EXPECT_EQ(state.vitals.last_damage_yaw, yawToQuantum(1.23));
}

TEST(RecordDamageDirectionTest, ZeroVectorLeavesYawUnchanged) {
    PlayerState state = freshAgent();
    state.vitals.last_damage_yaw = yawToQuantum(1.23);
    recordDamageDirection(state, Vec3<double>{0.0, 0.0, 0.0});
    EXPECT_EQ(state.vitals.last_damage_yaw, yawToQuantum(1.23));
}

TEST(RecordDamageDirectionTest, ZComponentIgnoredWhenHorizontalIsSignificant) {
    PlayerState state = freshAgent();
    recordDamageDirection(state, Vec3<double>{1000.0, 0.0, 999999.0});
    expectYawWithinOneQuantum(state.vitals.last_damage_yaw, 0.0);
}

// --- damageLands (3-arg, deployable target): team-only, no self-exemption ---
// \detail: "a deployable has no 'attacker == target' identity the way an
// agent's own id gives the four-argument overload above, so the owner that
// placed a deployable takes full damage from its own team-1 shot exactly
// like anyone else on that team." -- unlike the 4-arg overload, there is no
// bypass for a shooter/target relationship at all; only team ids and the
// friendly_fire flag are ever consulted.

TEST(DamageLandsDeployableOverloadTest, SameNumberedTeamSuppressedWithoutFriendlyFire) {
    EXPECT_FALSE(damageLands(/*source_team=*/1, /*target_team=*/1, /*friendly_fire=*/false));
}

TEST(DamageLandsDeployableOverloadTest, SameNumberedTeamLandsWithFriendlyFireOn) {
    EXPECT_TRUE(damageLands(/*source_team=*/1, /*target_team=*/1, /*friendly_fire=*/true));
}

TEST(DamageLandsDeployableOverloadTest, DifferentNumberedTeamsAlwaysLand) {
    EXPECT_TRUE(damageLands(/*source_team=*/1, /*target_team=*/2, /*friendly_fire=*/false));
    EXPECT_TRUE(damageLands(/*source_team=*/1, /*target_team=*/2, /*friendly_fire=*/true));
}

TEST(DamageLandsDeployableOverloadTest, TeamZeroOnEitherSideAlwaysLands) {
    EXPECT_TRUE(damageLands(/*source_team=*/0, /*target_team=*/0, /*friendly_fire=*/false));
    EXPECT_TRUE(damageLands(/*source_team=*/0, /*target_team=*/3, /*friendly_fire=*/false));
    EXPECT_TRUE(damageLands(/*source_team=*/3, /*target_team=*/0, /*friendly_fire=*/false));
}

// --- resolveAgentCollisions ---

namespace {

// An agent standing (feet at this position) with the given suit.
PlayerState agentAt(suit::SuitType suit_type, double feet_x_mm) {
    PlayerState state = freshAgent();
    state.suit_type = suit_type;
    state.body.position =
        Vec3Point<ExactLength>{static_cast<Millimeters>(feet_x_mm) * mm, 0 * mm, 0 * mm};
    return state;
}

}  // namespace

TEST(ResolveAgentCollisionsTest, OverlappingEqualAgentsArePushedApartSymmetrically) {
    // Two light agents (radius 300mm each -> 600mm combined) with feet
    // 400mm apart overlap by 200mm; equal masses split the push evenly, so
    // each moves out 100mm and they end up exactly touching (600mm apart).
    std::vector<PlayerState> agents = {agentAt(suit::SuitType::k_light, 0.0),
                                       agentAt(suit::SuitType::k_light, 400.0)};

    std::vector<PlayerState> const tick_start = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, tick_start, tickFromNanos(0), &damage, false);

    EXPECT_QUANTITY_NEAR(-100 * mm, agents[0].body.position.x, 1 * mm);
    EXPECT_QUANTITY_NEAR(500 * mm, agents[1].body.position.x, 1 * mm);
    EXPECT_QUANTITY_NEAR(600 * mm, agents[1].body.position.x - agents[0].body.position.x, 1 * mm);
}

TEST(ResolveAgentCollisionsTest, ClosingVelocitiesAreResolvedToSeparating) {
    // a moving into b (+x) with b at rest -- after resolution they must no
    // longer be approaching along the contact normal.
    std::vector<PlayerState> agents = {agentAt(suit::SuitType::k_light, 0.0),
                                       agentAt(suit::SuitType::k_light, 400.0)};
    agents[0].body.velocity = Vec3<ExactSpeed>{2000 * mm / s, 0 * mm / s, 0 * mm / s};

    std::vector<PlayerState> const tick_start = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, tick_start, tickFromNanos(0), &damage, false);

    // a slowed (it was driving into b), b pushed forward.
    EXPECT_LT(agents[0].body.velocity.x, 2000 * mm / s);
    EXPECT_GT(agents[1].body.velocity.x, 0 * mm / s);
}

TEST(ResolveAgentCollisionsTest, HeavyAgentBarelyYieldsToLightOne) {
    // Light (100kg) vs heavy (700kg) overlapping: the inverse-mass split
    // makes the light body absorb the bulk of the positional correction.
    std::vector<PlayerState> agents = {agentAt(suit::SuitType::k_light, 0.0),
                                       agentAt(suit::SuitType::k_heavy, 500.0)};
    Millimeters const light_start = agents[0].body.position.x.numerical_value_in(mm);
    Millimeters const heavy_start = agents[1].body.position.x.numerical_value_in(mm);

    std::vector<PlayerState> const tick_start = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, tick_start, tickFromNanos(0), &damage, false);

    Millimeters const light_moved =
        std::abs(agents[0].body.position.x.numerical_value_in(mm) - light_start);
    Millimeters const heavy_moved =
        std::abs(agents[1].body.position.x.numerical_value_in(mm) - heavy_start);
    EXPECT_GT(light_moved, heavy_moved * 3);  // 7:1 inverse-mass ratio, comfortably > 3x
}

TEST(ResolveAgentCollisionsTest, NonOverlappingAgentsAreUntouched) {
    std::vector<PlayerState> agents = {agentAt(suit::SuitType::k_light, 0.0),
                                       agentAt(suit::SuitType::k_light, 5000.0)};

    std::vector<PlayerState> const tick_start = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, tick_start, tickFromNanos(0), &damage, false);

    EXPECT_EQ(agents[0].body.position.x, 0 * mm);
    EXPECT_EQ(agents[1].body.position.x, 5000 * mm);
    EXPECT_TRUE(damage.empty());
}

// --- resolveAgentCollisions: crash damage (PLAN-physical-damage, PLAN-unify-force-damage).
// Relations only: no hitpoint amount is pinned. ---

namespace {

template <typename V>
bool sameComponents(V const& a, V const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
bool samePosition(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return sameComponents(a, b);
}
bool sameVelocity(Vec3<ExactSpeed> const& a, Vec3<ExactSpeed> const& b) {
    return sameComponents(a, b);
}

constexpr std::array<suit::SuitType, 3> k_crash_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

PlayerState crashAgent(suit::SuitType suit, double feet_x_mm, std::uint64_t id, double vx_mm_s) {
    PlayerState state = agentAt(suit, feet_x_mm);
    state.agent_id = id;
    state.vitals.armor = suit::describe(suit).armor;
    state.body.velocity =
        Vec3<ExactSpeed>{static_cast<std::int64_t>(vx_mm_s) * mm / s, 0 * mm / s, 0 * mm / s};
    return state;
}

KilogramF64 massOf(suit::SuitType suit) { return suit::describe(suit).mass; }

double armorFractionLost(PlayerState const& before, PlayerState const& after) {
    return static_cast<double>(before.vitals.armor - after.vitals.armor) /
           static_cast<double>(suit::describe(before.suit_type).armor);
}

int eventsFor(std::vector<DamageEvent> const& events, std::uint64_t target) {
    return static_cast<int>(std::count_if(events.begin(), events.end(), [&](DamageEvent const& e) {
        return e.target_agent == target;
    }));
}

// Every event is a well-formed k_collision report of a real armor drop, and every agent whose
// armor dropped has exactly one; shield is never touched.
void expectCrashEventsMatchArmorDrops(std::vector<PlayerState> const& before,
                                      std::vector<PlayerState> const& after,
                                      std::vector<DamageEvent> const& events) {
    ASSERT_EQ(before.size(), 2U);
    for (std::size_t i = 0; i < 2; ++i) {
        PlayerState const& x = after[i];
        PlayerState const& other = after[1 - i];
        std::int32_t const drop = before[i].vitals.armor - x.vitals.armor;
        EXPECT_EQ(x.vitals.shield, before[i].vitals.shield);
        if (drop == 0) {
            EXPECT_EQ(eventsFor(events, x.agent_id), 0);
            continue;
        }
        ASSERT_EQ(eventsFor(events, x.agent_id), 1);
        auto const it = std::find_if(events.begin(), events.end(), [&](DamageEvent const& e) {
            return e.target_agent == x.agent_id;
        });
        EXPECT_EQ(it->source, DamageSource::k_collision);
        EXPECT_EQ(it->source_owner, other.agent_id);
        EXPECT_EQ(it->amount, drop);
        EXPECT_TRUE(samePosition(it->position, x.body.position));
        EXPECT_TRUE(sameVelocity(it->velocity, x.body.velocity));
    }
}

}  // namespace

TEST(ResolveAgentCollisionsTest, ClosingAtOrBelowSafeSpeedDamagesNoSuitPair) {
    double const safe_mm_s = k_impact_safe_speed.numerical_value_in(mm / s);
    for (suit::SuitType sa : k_crash_suits) {
        for (suit::SuitType sb : k_crash_suits) {
            for (double closing : {safe_mm_s * 0.5, safe_mm_s}) {
                std::vector<PlayerState> agents = {crashAgent(sa, 0.0, 1, closing),
                                                   crashAgent(sb, 300.0, 2, 0.0)};
                std::vector<PlayerState> const before = agents;
                std::vector<DamageEvent> damage;
                resolveAgentCollisions(&agents, before, tickFromNanos(0), &damage, false);

                EXPECT_TRUE(damage.empty());
                EXPECT_EQ(agents[0].vitals.armor, before[0].vitals.armor);
                EXPECT_EQ(agents[1].vitals.armor, before[1].vitals.armor);
                // The exchange still happens.
                EXPECT_LT(agents[0].body.velocity.x, before[0].body.velocity.x);
                EXPECT_GT(agents[1].body.velocity.x, before[1].body.velocity.x);
            }
        }
    }
}

TEST(ResolveAgentCollisionsTest, DamagingCrashReportsEachArmorDropAsOneCollisionEvent) {
    // Two lights closing at 100 m/s: equal masses, so both sides are hurt under either split.
    std::vector<PlayerState> agents = {crashAgent(suit::SuitType::k_light, 0.0, 1, 50'000.0),
                                       crashAgent(suit::SuitType::k_light, 300.0, 2, -50'000.0)};
    std::vector<PlayerState> const before = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, before, tickFromNanos(1'000'000), &damage, false);

    EXPECT_LT(agents[0].vitals.armor, before[0].vitals.armor);
    EXPECT_LT(agents[1].vitals.armor, before[1].vitals.armor);
    EXPECT_EQ(damage.size(), 2U);
    expectCrashEventsMatchArmorDrops(before, agents, damage);
}

TEST(ResolveAgentCollisionsTest, LighterSuitLosesAtLeastTheHeaviersArmorFraction) {
    for (suit::SuitType sa : k_crash_suits) {
        for (suit::SuitType sb : k_crash_suits) {
            if (sa == sb) continue;
            for (double closing : {40'000.0, 70'000.0, 100'000.0, 200'000.0}) {
                std::vector<PlayerState> agents = {crashAgent(sa, 0.0, 1, closing),
                                                   crashAgent(sb, 300.0, 2, 0.0)};
                std::vector<PlayerState> const before = agents;
                std::vector<DamageEvent> damage;
                resolveAgentCollisions(&agents, before, tickFromNanos(0), &damage, false);

                double const lost_a = armorFractionLost(before[0], agents[0]);
                double const lost_b = armorFractionLost(before[1], agents[1]);
                if (massOf(sa) < massOf(sb)) {
                    EXPECT_GE(lost_a, lost_b) << closing;
                } else {
                    EXPECT_GE(lost_b, lost_a) << closing;
                }
                expectCrashEventsMatchArmorDrops(before, agents, damage);
            }
        }
    }
    // The scan above is not vacuous: a fast Light into a standing Heavy does hurt the Light.
    std::vector<PlayerState> agents = {crashAgent(suit::SuitType::k_light, 0.0, 1, 100'000.0),
                                       crashAgent(suit::SuitType::k_heavy, 300.0, 2, 0.0)};
    std::vector<PlayerState> const before = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, before, tickFromNanos(0), &damage, false);
    EXPECT_LT(agents[0].vitals.armor, before[0].vitals.armor);
}

TEST(ResolveAgentCollisionsTest, HeadOnLightsSwappingSidesWithinATickDoNotPassThrough) {
    // 100 m/s each: 1 m per tick. Tick-start feet at -500/+500, end at +500/-500: 1000 mm apart at
    // both ends against a 600 mm radii sum, so only the sweep can see the crossing.
    std::vector<PlayerState> const tick_start = {
        crashAgent(suit::SuitType::k_light, -500.0, 1, 100'000.0),
        crashAgent(suit::SuitType::k_light, 500.0, 2, -100'000.0)};
    std::vector<PlayerState> agents = {crashAgent(suit::SuitType::k_light, 500.0, 1, 100'000.0),
                                       crashAgent(suit::SuitType::k_light, -500.0, 2, -100'000.0)};
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, tick_start, tickFromNanos(0), &damage, false);

    EXPECT_LT(agents[0].body.position.x, agents[1].body.position.x);
}

TEST(ResolveAgentCollisionsTest, FastLightDoesNotTunnelThroughAStandingHeavy) {
    // Light at 400 m/s from 2 m before a standing Heavy to 2 m past it; radii sum 1 m.
    std::vector<PlayerState> const tick_start = {
        crashAgent(suit::SuitType::k_light, -2000.0, 1, 400'000.0),
        crashAgent(suit::SuitType::k_heavy, 0.0, 2, 0.0)};
    std::vector<PlayerState> agents = {crashAgent(suit::SuitType::k_light, 2000.0, 1, 400'000.0),
                                       crashAgent(suit::SuitType::k_heavy, 0.0, 2, 0.0)};
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, tick_start, tickFromNanos(0), &damage, false);

    EXPECT_LT(agents[0].body.position.x, agents[1].body.position.x);
    EXPECT_LT(agents[0].vitals.armor, tick_start[0].vitals.armor);
}

TEST(ResolveAgentCollisionsTest, FriendlyFireOffTeammatesBounceUnhurt) {
    std::vector<PlayerState> agents = {crashAgent(suit::SuitType::k_light, 0.0, 1, 50'000.0),
                                       crashAgent(suit::SuitType::k_light, 300.0, 2, -50'000.0)};
    agents[0].team_id = 1;
    agents[1].team_id = 1;
    std::vector<PlayerState> const before = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, before, tickFromNanos(0), &damage, false);

    EXPECT_TRUE(damage.empty());
    EXPECT_EQ(agents[0].vitals.armor, before[0].vitals.armor);
    EXPECT_EQ(agents[1].vitals.armor, before[1].vitals.armor);
    EXPECT_LT(agents[0].body.velocity.x, before[0].body.velocity.x);
    EXPECT_GT(agents[1].body.velocity.x, before[1].body.velocity.x);
}

TEST(ResolveAgentCollisionsTest, FriendlyFireOnOrTeamZeroCrashesHurt) {
    struct Case {
        std::uint8_t team;
        bool friendly_fire;
    };
    for (Case c : {Case{1, true}, Case{0, false}}) {
        std::vector<PlayerState> agents = {
            crashAgent(suit::SuitType::k_light, 0.0, 1, 50'000.0),
            crashAgent(suit::SuitType::k_light, 300.0, 2, -50'000.0)};
        agents[0].team_id = c.team;
        agents[1].team_id = c.team;
        std::vector<PlayerState> const before = agents;
        std::vector<DamageEvent> damage;
        resolveAgentCollisions(&agents, before, tickFromNanos(0), &damage, c.friendly_fire);

        EXPECT_EQ(damage.size(), 2U) << int{c.team};
        EXPECT_LT(agents[0].vitals.armor, before[0].vitals.armor);
        EXPECT_LT(agents[1].vitals.armor, before[1].vitals.armor);
    }
}

TEST(ResolveAgentCollisionsTest, SpawnHeldAgentTakesNoCrashDamage) {
    std::vector<PlayerState> agents = {crashAgent(suit::SuitType::k_light, 0.0, 1, 100'000.0),
                                       crashAgent(suit::SuitType::k_light, 300.0, 2, 0.0)};
    agents[1].vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    std::vector<PlayerState> const before = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, before, tickFromNanos(0), &damage, false);

    EXPECT_EQ(agents[1].vitals.armor, before[1].vitals.armor);
    EXPECT_EQ(eventsFor(damage, 2), 0);
}

TEST(ResolveAgentCollisionsTest, UnmatchedTickStartMeansNoSweep) {
    // End poses 1000 mm apart (no overlap); tick-start poses that would sweep them through each
    // other carry ids nobody has, so there is no sweep and the pair is left as is.
    std::vector<PlayerState> const end = {
        crashAgent(suit::SuitType::k_light, 500.0, 1, 100'000.0),
        crashAgent(suit::SuitType::k_light, -500.0, 2, -100'000.0)};
    std::vector<PlayerState> const strangers = {
        crashAgent(suit::SuitType::k_light, -500.0, 7, 100'000.0),
        crashAgent(suit::SuitType::k_light, 500.0, 8, -100'000.0)};
    std::vector<PlayerState> agents = end;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, strangers, tickFromNanos(0), &damage, false);

    EXPECT_TRUE(damage.empty());
    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_TRUE(samePosition(agents[i].body.position, end[i].body.position));
        EXPECT_TRUE(sameVelocity(agents[i].body.velocity, end[i].body.velocity));
        EXPECT_EQ(agents[i].vitals.armor, end[i].vitals.armor);
    }
}

TEST(ResolveAgentCollisionsTest, UnmatchedTickStartResolvesOverlapLikeTheEndPoseCheck) {
    std::vector<PlayerState> const end = {crashAgent(suit::SuitType::k_light, 0.0, 1, 30'000.0),
                                          crashAgent(suit::SuitType::k_heavy, 500.0, 2, -5'000.0)};
    std::vector<PlayerState> with_self = end;
    std::vector<PlayerState> with_none = end;
    std::vector<DamageEvent> damage_self;
    std::vector<DamageEvent> damage_none;
    resolveAgentCollisions(&with_self, end, tickFromNanos(0), &damage_self, false);
    resolveAgentCollisions(&with_none, {}, tickFromNanos(0), &damage_none, false);

    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_TRUE(samePosition(with_self[i].body.position, with_none[i].body.position));
        EXPECT_TRUE(sameVelocity(with_self[i].body.velocity, with_none[i].body.velocity));
        EXPECT_EQ(with_self[i].vitals.armor, with_none[i].vitals.armor);
    }
    EXPECT_EQ(damage_self.size(), damage_none.size());
    EXPECT_LT(with_none[0].body.velocity.x, end[0].body.velocity.x);
}

// Fix round 1: a fast pair whose centres cross within the tick, so the END poses overlap on the
// far side. The swept contact (hit_t > 0) decides, so the pair is resolved on the side it
// approached from, not pushed through.
TEST(ResolveAgentCollisionsTest, LightsCrossingCentresWithOverlappingEndPosesKeepTheirOrder) {
    // 100 m/s each, 1.7 m apart at tick start: end feet at +150/-150 (overlapping past centre).
    std::vector<PlayerState> const tick_start = {
        crashAgent(suit::SuitType::k_light, -850.0, 1, 100'000.0),
        crashAgent(suit::SuitType::k_light, 850.0, 2, -100'000.0)};
    std::vector<PlayerState> agents = {crashAgent(suit::SuitType::k_light, 150.0, 1, 100'000.0),
                                       crashAgent(suit::SuitType::k_light, -150.0, 2, -100'000.0)};
    std::vector<PlayerState> const before = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, tick_start, tickFromNanos(0), &damage, false);

    EXPECT_LT(agents[0].body.position.x, agents[1].body.position.x);
    EXPECT_EQ(damage.size(), 2U);
    expectCrashEventsMatchArmorDrops(before, agents, damage);
}

TEST(ResolveAgentCollisionsTest, FastLightOverlappingPastAHeavysCentreStaysOnItsOwnSide) {
    // Light at 150 m/s from 1.2 m before a standing Heavy (radii sum 1 m) to 0.3 m past it.
    std::vector<PlayerState> const tick_start = {
        crashAgent(suit::SuitType::k_light, -1200.0, 1, 150'000.0),
        crashAgent(suit::SuitType::k_heavy, 0.0, 2, 0.0)};
    std::vector<PlayerState> agents = {crashAgent(suit::SuitType::k_light, 300.0, 1, 150'000.0),
                                       crashAgent(suit::SuitType::k_heavy, 0.0, 2, 0.0)};
    std::vector<PlayerState> const before = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, tick_start, tickFromNanos(0), &damage, false);

    EXPECT_LT(agents[0].body.position.x, agents[1].body.position.x);
    EXPECT_LT(agents[0].vitals.armor, before[0].vitals.armor);
    EXPECT_GE(eventsFor(damage, 1), 1);
    expectCrashEventsMatchArmorDrops(before, agents, damage);
}

// A contact already present at tick start (a resting shove) falls back to the end-pose check:
// the same push-apart as with no tick-start poses at all.
TEST(ResolveAgentCollisionsTest, ContactAlreadyTouchingAtTickStartKeepsThePushApart) {
    std::vector<PlayerState> const tick_start = {
        crashAgent(suit::SuitType::k_light, 0.0, 1, 1'000.0),
        crashAgent(suit::SuitType::k_heavy, 700.0, 2, 0.0)};
    std::vector<PlayerState> const end = {crashAgent(suit::SuitType::k_light, 10.0, 1, 1'000.0),
                                          crashAgent(suit::SuitType::k_heavy, 700.0, 2, 0.0)};
    std::vector<PlayerState> swept = end;
    std::vector<PlayerState> fallback = end;
    std::vector<DamageEvent> damage_swept;
    std::vector<DamageEvent> damage_fallback;
    resolveAgentCollisions(&swept, tick_start, tickFromNanos(0), &damage_swept, false);
    resolveAgentCollisions(&fallback, {}, tickFromNanos(0), &damage_fallback, false);

    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_TRUE(samePosition(swept[i].body.position, fallback[i].body.position));
        EXPECT_TRUE(sameVelocity(swept[i].body.velocity, fallback[i].body.velocity));
    }
    // And it really was pushed apart.
    EXPECT_LT(swept[0].body.position.x, end[0].body.position.x);
    EXPECT_TRUE(damage_swept.empty());
}

TEST(ResolveAgentCollisionsTest, PairTouchingAtTickStartAndSeparatingIsNotSnappedBack) {
    std::vector<PlayerState> const tick_start = {
        crashAgent(suit::SuitType::k_light, 0.0, 1, -20'000.0),
        crashAgent(suit::SuitType::k_light, 500.0, 2, 20'000.0)};
    std::vector<PlayerState> const end = {crashAgent(suit::SuitType::k_light, -200.0, 1, -20'000.0),
                                          crashAgent(suit::SuitType::k_light, 700.0, 2, 20'000.0)};
    std::vector<PlayerState> agents = end;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, tick_start, tickFromNanos(0), &damage, false);

    EXPECT_TRUE(damage.empty());
    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_TRUE(samePosition(agents[i].body.position, end[i].body.position));
        EXPECT_TRUE(sameVelocity(agents[i].body.velocity, end[i].body.velocity));
    }
}

// Coarse hurt direction: each damaged side's last_damage_yaw points toward the other's side
// (0 = +x, a half turn = -x), within a quarter turn. Both start facing +y so a no-op is visible.
TEST(ResolveAgentCollisionsTest, CrashHurtDirectionPointsTowardTheOtherAgent) {
    std::vector<PlayerState> agents = {crashAgent(suit::SuitType::k_light, 0.0, 1, 50'000.0),
                                       crashAgent(suit::SuitType::k_light, 300.0, 2, -50'000.0)};
    agents[0].vitals.last_damage_yaw = 16384;
    agents[1].vitals.last_damage_yaw = 16384;
    std::vector<PlayerState> const before = agents;
    std::vector<DamageEvent> damage;
    resolveAgentCollisions(&agents, before, tickFromNanos(0), &damage, false);
    ASSERT_LT(agents[0].vitals.armor, before[0].vitals.armor);
    ASSERT_LT(agents[1].vitals.armor, before[1].vitals.armor);

    auto turn_distance = [](std::uint16_t yaw, std::uint16_t target) {
        std::uint16_t const d = static_cast<std::uint16_t>(yaw - target);
        return std::min<int>(d, 65536 - d);
    };
    EXPECT_LT(turn_distance(agents[0].vitals.last_damage_yaw, 0), 8192);      // a hurt from +x (b)
    EXPECT_LT(turn_distance(agents[1].vitals.last_damage_yaw, 32768), 8192);  // b hurt from -x (a)
}

TEST(ResolveAgentCollisionsTest, ConservesMomentumAlongTheContactNormal) {
    for (suit::SuitType sa : k_crash_suits) {
        for (suit::SuitType sb : k_crash_suits) {
            std::vector<PlayerState> agents = {crashAgent(sa, 0.0, 1, 60'000.0),
                                               crashAgent(sb, 300.0, 2, -20'000.0)};
            std::vector<PlayerState> const before = agents;
            std::vector<DamageEvent> damage;
            resolveAgentCollisions(&agents, before, tickFromNanos(0), &damage, false);

            auto momentum = [&](std::vector<PlayerState> const& v) {
                return massOf(sa) * Speed{v[0].body.velocity.x} +
                       massOf(sb) * Speed{v[1].body.velocity.x};
            };
            // ExactSpeed is whole mm/s: allow one mm/s of rounding per body.
            EXPECT_QUANTITY_NEAR(momentum(before), momentum(agents),
                                 (massOf(sa) + massOf(sb)) * (1.0 * mm / s));
        }
    }
}

// --- Surface-relative wall-ride steering (step(), unclamped, attached to a
// vertical structure face). With no left/right key gravity acts along the
// face in full (plain omnidirectional slide -- a body already climbing on
// momentum alone keeps doing so, never wrangled toward a default). With a
// left/right key held, the anisotropic edge filter (filterOffLineAccel) also
// diminishes the OFF-line share of every tangential accel, not just ski
// friction -- so what the steering keys change is now both the DIRECTION the
// ride is carved into and how cleanly it commits to that line. These still
// pin the resulting ordering of the along-ride speed change (up-the-face <
// no key < down-the-face), never a literal magnitude (the 45 deg line is
// hand-tuned). ---

namespace {

constexpr std::uint16_t k_yaw_plus_y_wall = 16384;  // quarter turn: heading +y

StructurePrimitive wallBox() {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = 2500.0;  // -x face at x=1900
    s.center_y_mm = 0.0;
    s.center_z_mm = 5000.0;
    s.half_x_mm = 600.0;
    s.half_y_mm = 50000.0;  // long along the ride axis
    s.half_z_mm = 5000.0;   // tall
    return s;
}

GameMap makeWallMap() {
    GameMap map = makeFlatTestMap();
    map.width_m = 2000.0;  // wide enough to hold the far-out wall box
    map.depth_m = 2000.0;
    map.structures.push_back(wallBox());
    return map;
}

// A light agent pressed on the wall's -x face (x=1650, face at 1900), already
// attached and skiing along +y at `vy` mm/s -- the same fixture the wall-ride
// tests in surface_contact_test.cc use.
PlayerState attachedWallRider(double vy) {
    PlayerState rider = freshAgent();
    rider.suit_type = suit::SuitType::k_light;
    rider.body.position = Vec3Point<ExactLength>{1650 * mm, 0 * mm, 2000 * mm};
    rider.body.prev_position = rider.body.position;
    rider.body.velocity =
        Vec3<ExactSpeed>{0 * (mm / s), static_cast<std::int64_t>(vy) * (mm / s), 0 * (mm / s)};
    // Funded so the energy-fed edge hold is paid for (a drained pool would let
    // the ride sink -- that gate is exercised separately below). No jet key is
    // ever held in these tests, so energy never engages the jets.
    rider.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    rider.body.structure_supported = true;
    rider.body.attach_normal = Vec3<double>{-1.0, 0.0, 0.0};
    return rider;
}

// Speed along the ride surface: the velocity with the face-normal (-x)
// component removed -- what the attach hysteresis and the gravity filter act on.
double rideSpeedMmS(PlayerState const& a) {
    Vec3<Speed> const v{a.body.velocity};
    Vec3<double> const n{-1.0, 0.0, 0.0};
    Vec3<Speed> const tangential = v - n * dot(v, n);
    return magnitude(tangential).numerical_value_in(mm / s);
}

// Rides a few ticks holding the given left/right input and returns the change in
// ride-surface speed, asserting the body never let go of the wall mid-run.
double rideSpeedDelta(bool move_left, bool move_right) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(9000.0);
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_left = move_left;
    in.controls.move_right = move_right;
    in.controls.view_yaw = k_yaw_plus_y_wall;
    double const speed0 = rideSpeedMmS(a);
    for (int t = 0; t < 30; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        EXPECT_TRUE(a.body.structure_supported) << "detached mid-ride at tick " << t;
    }
    return rideSpeedMmS(a) - speed0;
}

}  // namespace

// A plumb face's grip contact -- Coulomb friction off the clamp's preload, plus
// a quadratic drag term -- brakes an unsteered, non-jetting, energy-funded ride
// to a park instead of letting it pick up fall speed: S1 of PLAN-attach-contact
// (park from 3 m/s).
TEST(WallRideSteeringTest, NoDirectionRideParksOnAPlumbWall) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(3000.0);
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y_wall;
    Millimeters const y0 = a.body.position.y.numerical_value_in(mm);
    Millimeters const z0 = a.body.position.z.numerical_value_in(mm);
    std::int32_t const energy0 = a.vitals.energy;
    for (int t = 0; t < 100; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        ASSERT_TRUE(a.body.structure_supported) << "detached at tick " << t;
    }
    EXPECT_LT(rideSpeedMmS(a), 2.0 * k_zero_velocity_threshold.numerical_value_in(mm / s));
    double const travelled_mm = std::abs(a.body.position.y.numerical_value_in(mm) - y0) +
                                std::abs(a.body.position.z.numerical_value_in(mm) - z0);
    EXPECT_LT(travelled_mm, 1500.0);
    EXPECT_LT(a.vitals.energy, energy0);
}

namespace {

// Parks a rider from `vy_mm_s` for `ticks`, reporting the tick it first
// settles under twice the rest threshold (-1 if it never does within `ticks`)
// and the total distance travelled along the face while settling.
struct ParkRun {
    int settle_tick = -1;
    double travelled_mm = 0.0;
    bool held = true;
};

ParkRun parkFromVy(double vy_mm_s, int ticks) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(vy_mm_s);
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y_wall;
    double const y0 = a.body.position.y.numerical_value_in(mm);
    double const z0 = a.body.position.z.numerical_value_in(mm);
    double const settle_speed = 2.0 * k_zero_velocity_threshold.numerical_value_in(mm / s);
    ParkRun r;
    for (int t = 0; t < ticks; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        if (!a.body.structure_supported) {
            r.held = false;
            break;
        }
        if (r.settle_tick < 0 && rideSpeedMmS(a) < settle_speed) r.settle_tick = t;
    }
    r.travelled_mm = std::abs(a.body.position.y.numerical_value_in(mm) - y0) +
                     std::abs(a.body.position.z.numerical_value_in(mm) - z0);
    return r;
}

}  // namespace

// S2 of PLAN-attach-contact: parking from ski speed (16 m/s) settles within
// the same tick and travel bounds S1 pins for a jog (3 m/s), and the settle
// distance grows only sub-linearly with impact speed -- a grab is "about a
// metre", never a slide down the whole wall.
TEST(WallRideSteeringTest, ParkFromSkiSpeedSettlesSubLinearlyFartherThanFromAJog) {
    ParkRun const jog = parkFromVy(3000.0, 100);
    ParkRun const ski = parkFromVy(16000.0, 100);
    ASSERT_TRUE(jog.held);
    ASSERT_TRUE(ski.held);
    EXPECT_LT(ski.travelled_mm, 2500.0);
    EXPECT_LT(ski.travelled_mm / jog.travelled_mm, 16.0 / 3.0);
    ASSERT_GE(jog.settle_tick, 0) << "jog never settled within the run";
    ASSERT_GE(ski.settle_tick, 0) << "ski-speed park never settled within the run";
    EXPECT_LT(jog.settle_tick, 60);
    EXPECT_LT(ski.settle_tick, 60);
}

// S3 of PLAN-attach-contact: a body already at rest against a plumb wall
// stays there while energy lasts -- a resting body still accrues gravity's
// per-tick tangential nudge, which the grip's static Coulomb term zeroes
// every tick -- and pays for holding continuously.
TEST(WallRideSteeringTest, RestingRideHoldsPositionAndDrainsEnergyEveryTick) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(0.0);
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y_wall;
    double const z0 = a.body.position.z.numerical_value_in(mm);
    for (int t = 0; t < 100; ++t) {
        std::int32_t const energy_before = a.vitals.energy;
        a = step(a, in, k_step_now, map, freeHeading()).state;
        ASSERT_TRUE(a.body.structure_supported) << "detached at tick " << t;
        if (energy_before > 0) EXPECT_LT(a.vitals.energy, energy_before) << "tick " << t;
    }
    EXPECT_NEAR(a.body.position.z.numerical_value_in(mm), z0, 5.0);
}

// S4 of PLAN-attach-contact: once the pool funding the grip drops below what
// a full 1 g hold costs per tick, the proportional funding weakens the hold
// (not an on/off stutter) -- the ride neither parks (a fully funded hold)
// nor free-falls (an unfunded one), it drifts under a partial brake.
TEST(WallRideSteeringTest, RestingRideEmptiesThenDrifts) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(0.0);
    a.vitals.energy = 50;  // a small pool, so it drains within the run
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y_wall;

    double const dt = k_physics_tick.numerical_value_in(s);
    double const regen_per_tick =
        suit::describe(suit::SuitType::k_light).energy_regen_per_second * dt;
    double const cost_per_tick_at_1g = k_energy_drain_per_second * dt * k_attach_grip_cost_factor;

    int drained_tick = -1;
    for (int t = 0; t < 20; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        ASSERT_TRUE(a.body.structure_supported) << "detached at tick " << t;
        if (drained_tick < 0 && a.vitals.energy < cost_per_tick_at_1g) drained_tick = t;
    }
    ASSERT_GE(drained_tick, 0)
        << "energy never dropped below one tick's cost at 1 g within 20 ticks";

    double const z0 = a.body.position.z.numerical_value_in(mm);
    int const follow_ticks = 100;
    for (int t = 0; t < follow_ticks; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        ASSERT_TRUE(a.body.structure_supported) << "detached at tick " << t;
        EXPECT_LE(a.vitals.energy, 2.0 * regen_per_tick) << "tick " << t;
    }
    double const fell_mm = z0 - a.body.position.z.numerical_value_in(mm);
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    double const t_s = follow_ticks * dt;
    double const free_fall_bound = 0.5 * 0.5 * g * t_s * t_s;
    EXPECT_GT(fell_mm, 100.0);
    EXPECT_LT(fell_mm, free_fall_bound);
    EXPECT_GT(rideSpeedMmS(a), 20.0 * k_zero_velocity_threshold.numerical_value_in(mm / s));
}

// S5 of PLAN-attach-contact: at zero energy the grip never engages at all --
// the ride is the same plain slide under full tangential gravity as
// NoDirectionWallRideFallsUnderFullTangentialGravity (surface_contact_test.cc),
// which keeps passing unmodified.
TEST(WallRideSteeringTest, ZeroEnergyNeverGripsAndFallsUnderTangentialGravity) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(3000.0);
    a.vitals.energy = 0;
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y_wall;
    double const z0 = a.body.position.z.numerical_value_in(mm);
    int const ticks = 40;
    for (int t = 0; t < ticks; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        a.vitals.energy = 0;  // no jets/energy: keep the grip gate closed the whole run
    }
    ASSERT_TRUE(a.body.structure_supported);  // still riding the wall, just falling on it
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    double const t_s = ticks * k_physics_tick.numerical_value_in(s);
    double const free_fall = 0.5 * g * t_s * t_s;
    EXPECT_NEAR(z0 - a.body.position.z.numerical_value_in(mm), free_fall, 0.15 * free_fall);
    EXPECT_LT(a.body.velocity.z.numerical_value_in(mm / s), -0.85 * g * t_s);
}

// S11 of PLAN-attach-contact: a sub-vertical face's compression sits past
// k_attach_grip_taper (required_pull ~= -g*cos(60deg) ~= -4905 mm/s^2, well
// beyond -k_attach_grip_taper), so gripNormalLoad is zero throughout and the
// ride is a plain ski slide -- no grip, no energy cost, just gravity and
// ordinary ski friction. Fixture: a StructureKind::k_wedge ramp -- the only
// existing builder that gives a flat, non-vertical face at an exact angle --
// sloped so its outward normal is exactly (-sin 60deg, 0, cos 60deg), matching
// the plan's face.
TEST(WallRideSteeringTest, SubVerticalFaceIsAFreeSkiSlide) {
    GameMap map = makeWallMap();
    StructurePrimitive ramp;
    ramp.kind = StructureKind::k_wedge;
    ramp.center_x_mm = 20000.0;  // well clear of makeWallMap's own vertical wall
    ramp.center_y_mm = 0.0;
    ramp.center_z_mm = 3000.0;
    ramp.half_x_mm = 1000.0;
    ramp.half_y_mm = 50000.0;
    ramp.half_z_mm = 1000.0 * 1.7320508075688772;  // tan(60 deg): a 60 deg slope
    map.structures.push_back(ramp);

    PlayerState a = freshAgent();
    a.suit_type = suit::SuitType::k_light;
    a.body.position =
        Vec3Point<ExactLength>{20000 * mm, 0 * mm, 3100 * mm};  // a hair above the ramp
    a.body.prev_position = a.body.position;
    a.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;

    for (int t = 0; t < 30; ++t) {  // settle onto the ramp
        a = step(a, in, k_step_now, map, freeHeading()).state;
    }
    std::int32_t const energy0 = a.vitals.energy;
    double const z0 = a.body.position.z.numerical_value_in(mm);

    for (int t = 0; t < 100; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
    }
    EXPECT_GE(a.vitals.energy, energy0);                      // regen may raise it, never decreases
    EXPECT_LT(a.body.position.z.numerical_value_in(mm), z0);  // slides downhill
}

// Determinism: the S2 (ski-speed park) run reproduces bit-for-bit from
// identical initial state and inputs -- the grip brake is as pure a function
// of (state, input, map) as the rest of step().
TEST(WallRideSteeringTest, GripBrakeParkIsDeterministic) {
    auto run_park_from_ski_speed = []() {
        GameMap const map = makeWallMap();
        PlayerState a = attachedWallRider(16000.0);
        PlayerInputState in;
        in.controls.ski_held = true;
        in.controls.attach_held = true;
        in.controls.view_yaw = k_yaw_plus_y_wall;
        for (int t = 0; t < 100; ++t) {
            a = step(a, in, k_step_now, map, freeHeading()).state;
        }
        return a;
    };
    PlayerState const first = run_park_from_ski_speed();
    PlayerState const second = run_park_from_ski_speed();
    EXPECT_EQ(first.body.position.x.numerical_value_in(mm),
              second.body.position.x.numerical_value_in(mm));
    EXPECT_EQ(first.body.position.y.numerical_value_in(mm),
              second.body.position.y.numerical_value_in(mm));
    EXPECT_EQ(first.body.position.z.numerical_value_in(mm),
              second.body.position.z.numerical_value_in(mm));
    EXPECT_EQ(first.body.velocity.x.numerical_value_in(mm / s),
              second.body.velocity.x.numerical_value_in(mm / s));
    EXPECT_EQ(first.body.velocity.y.numerical_value_in(mm / s),
              second.body.velocity.y.numerical_value_in(mm / s));
    EXPECT_EQ(first.body.velocity.z.numerical_value_in(mm / s),
              second.body.velocity.z.numerical_value_in(mm / s));
    EXPECT_EQ(first.vitals.energy, second.vitals.energy);
    EXPECT_EQ(first.body.edge_hold_drain_millis, second.body.edge_hold_drain_millis);
    EXPECT_EQ(first.body.structure_supported, second.body.structure_supported);
    EXPECT_EQ(first.body.attach_normal.x, second.body.attach_normal.x);
    EXPECT_EQ(first.body.attach_normal.y, second.body.attach_normal.y);
    EXPECT_EQ(first.body.attach_normal.z, second.body.attach_normal.z);
}

// The spec's central example, now reachable: forward/back alone (no left/
// right) engages the ride line too, at the roll-corrected horizontal
// baseline -- so holding W across a plumb wall commits to a horizontal line,
// and the edge filter diminishes gravity's off-line (vertical) pull to near
// zero. No-key still free-slides (NoDirectionRidesOnTheFullAlongFaceGravity
// above), so this is genuinely the filter at work, not a change to that case.
TEST(WallRideSteeringTest, ForwardKeyAloneHoldsAltitudeOnAVerticalWall) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(9000.0);
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;  // W only -- no left/right
    in.controls.view_yaw = k_yaw_plus_y_wall;
    Millimeters const z0 = a.body.position.z.numerical_value_in(mm);
    for (int t = 0; t < 100; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        ASSERT_TRUE(a.body.structure_supported) << "detached at tick " << t;
    }
    Millimeters const drift_mm = std::abs(a.body.position.z.numerical_value_in(mm) - z0);
    // Unfiltered, 1 s of full tangential gravity would drop ~0.5*g*t^2 =
    // ~4900 mm; the filter caps the off-line accel at 5% of that, and the
    // carve (steering toward the horizontal line) suppresses it further still
    // -- measured ~193 mm over this run. 300 mm leaves headroom for the
    // fixture's exact numbers to drift without chasing a moving target;
    // thousands (an unfiltered fall) would not pass.
    EXPECT_LT(drift_mm, 300);
}

TEST(WallRideSteeringTest, RightKeyAnglesDownTheFaceAndGainsMoreSpeed) {
    EXPECT_GT(rideSpeedDelta(false, true), rideSpeedDelta(false, false));
}

// Up-angled steering costs relatively less speed than down-angled steering
// (gravity works against the climb, for it on the way down). The no-key
// baseline no longer sits between the two as a mild gravity-driven gain -- with
// full energy it now parks under the grip brake (NoDirectionRideParksOnAPlumbWall),
// a far larger deceleration than the edge-hold-capped climb -- so the
// meaningful ordering is directly between the two steered lines.
TEST(WallRideSteeringTest, LeftKeyAnglesUpTheFaceAndGainsLessSpeedThanRight) {
    EXPECT_LT(rideSpeedDelta(true, false), rideSpeedDelta(false, true));
}

// The carve (skiSteerAccel) is perpendicular to velocity by construction and
// step() rescales it to never exceed the pre-carve speed -- switching the
// held line costs no speed of its own, only the ordinary per-tick friction/
// drag a few ticks pays anyway. This is the spec's "transition period":
// forward -> forward-right must not destroy a large share of the speed.
TEST(WallRideSteeringTest, SwitchingFromForwardToForwardRightRetainsMostSpeed) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(9000.0);
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.view_yaw = k_yaw_plus_y_wall;
    for (int t = 0; t < 30; ++t) {  // ride "forward" (no steering key) first
        a = step(a, in, k_step_now, map, freeHeading()).state;
        ASSERT_TRUE(a.body.structure_supported);
    }
    double const speed_before_switch =
        magnitude(Vec3<Speed>{a.body.velocity}).numerical_value_in(mm / s);

    in.controls.move_right = true;  // switch onto forward-right
    for (int t = 0; t < 5; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        ASSERT_TRUE(a.body.structure_supported);
    }
    double const speed_after_switch =
        magnitude(Vec3<Speed>{a.body.velocity}).numerical_value_in(mm / s);
    // 90%: generous enough to absorb 5 ticks of friction/drag at ride speed,
    // tight enough that a speed-destroying snap (the bandaid this design
    // avoids) would fail it.
    EXPECT_GT(speed_after_switch, 0.90 * speed_before_switch);
}

// --- Speed-scaled carve guardrails (Phase 7): the carve force scales with speed
// so a fast dive can flatten, held sane on the ground by a per-tick angular cap
// and a kinetic-energy scrub. Exercised on flat terrain (directional ski), where
// the carve is the ONLY thing rotating the heading -- gravity is into the ground,
// friction and drag are anti-parallel -- so per-tick heading change isolates it. ---

namespace {

constexpr std::uint16_t k_yaw_plus_x = 0;      // heading +x
constexpr std::uint16_t k_yaw_45 = 8192;       // heading 45 deg (between +x and +y)
constexpr std::uint16_t k_yaw_plus_y = 16384;  // heading +y

// A light terrain skier moving along +x at `vx` mm/s on flat ground.
PlayerState flatSkier(double vx) {
    PlayerState a = freshAgent();
    a.suit_type = suit::SuitType::k_light;
    a.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    a.body.prev_position = a.body.position;
    a.body.velocity =
        Vec3<ExactSpeed>{static_cast<std::int64_t>(vx) * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    a.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    return a;
}

// Total speed lost carving `ticks` ticks at `vx` mm/s along +x toward the axis
// picked by `yaw` (the turn hardness). Straight (yaw=+x) isolates the friction/
// drag floor; a cross axis adds the carve's kinetic-energy scrub on top.
double terrainCarveSpeedLoss(double vx, std::uint16_t yaw, int ticks) {
    GameMap const map = makeFlatTestMap();
    PlayerState a = flatSkier(vx);
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;  // walk_direction = heading forward => the steer axis
    in.controls.view_yaw = yaw;
    double const speed0 = magnitude(Vec3<Speed>{a.body.velocity}).numerical_value_in(mm / s);
    for (int t = 0; t < ticks; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
    }
    return speed0 - magnitude(Vec3<Speed>{a.body.velocity}).numerical_value_in(mm / s);
}

}  // namespace

TEST(CarveGuardrailTest, RateLimitCapsPerTickRotationUnderExtremeDemand) {
    GameMap const map = makeFlatTestMap();
    PlayerState a = flatSkier(60000.0);  // 60 m/s: (speed/ref)^2 = 36, a huge carve force
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;
    in.controls.view_yaw = k_yaw_plus_y;  // 90 deg off velocity: maximal steer demand

    double const theta_max =
        (k_ski_carve_max_omega * k_physics_tick).numerical_value_in(mp_units::one);
    double prev_heading = 0.0;  // velocity starts along +x
    bool cap_engaged = false;
    for (int t = 0; t < 20; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        Vec3<Speed> const v{a.body.velocity};
        double const heading =
            std::atan2(v.y.numerical_value_in(mm / s), v.x.numerical_value_in(mm / s));
        double const delta = std::abs(heading - prev_heading);
        EXPECT_LE(delta, theta_max * 1.02) << "tick " << t << " rotated past the cap";
        if (delta > theta_max * 0.9) cap_engaged = true;
        prev_heading = heading;
    }
    EXPECT_TRUE(cap_engaged);  // the extreme demand really does push into the cap
}

TEST(CarveGuardrailTest, HardTurnScrubsMoreSpeedThanASofterOne) {
    // Above the reference speed the carve force is strong; the harder the turn,
    // the more kinetic energy it bleeds -- monotonically in turn hardness.
    double const straight = terrainCarveSpeedLoss(20000.0, k_yaw_plus_x, 10);  // no carve: floor
    double const gentle = terrainCarveSpeedLoss(20000.0, k_yaw_45, 10);        // 45 deg carve
    double const hard = terrainCarveSpeedLoss(20000.0, k_yaw_plus_y, 10);      // 90 deg carve
    EXPECT_GT(gentle, straight);
    EXPECT_GT(hard, gentle);
}

TEST(CarveGuardrailTest, StraightLineSkiWithNoSteerKeyIsUntouched) {
    // No movement key => omnidirectional ski, steering_ski never engages, so the
    // carve block is skipped entirely: not one lateral mm/s appears even at a
    // speed where the scaled carve would be violent if it ran.
    GameMap const map = makeFlatTestMap();
    PlayerState a = flatSkier(40000.0);  // 40 m/s, well above the reference
    PlayerInputState in;
    in.controls.ski_held = true;  // skiing, but NO movement/steer key held
    in.controls.attach_held = true;
    for (int t = 0; t < 30; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        EXPECT_EQ(a.body.velocity.y.numerical_value_in(mm / s), 0) << "lateral drift at tick " << t;
    }
}

// The motivating fix: a fast dive down a plumb wall flattens within a bounded
// number of ticks. A fixed carve at this speed (omega ~ 1/speed) would need an
// order of magnitude longer -- the speed scale plus the omega cap bound it.
TEST(CarveGuardrailTest, FastWallDiveFlattensWithinBoundedTicks) {
    GameMap const map = makeWallMap();
    PlayerState a = freshAgent();
    a.suit_type = suit::SuitType::k_light;
    a.body.position = Vec3Point<ExactLength>{1650 * mm, 0 * mm, 8000 * mm};
    a.body.prev_position = a.body.position;
    a.body.velocity =
        Vec3<ExactSpeed>{0 * (mm / s), 8000 * (mm / s), -28000 * (mm / s)};  // ~29 m/s dive
    a.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    a.body.structure_supported = true;
    a.body.attach_normal = Vec3<double>{-1.0, 0.0, 0.0};
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;  // horizontal ride line
    in.controls.view_yaw = k_yaw_plus_y_wall;

    int level_tick = -1;
    for (int t = 0; t < 90 && level_tick < 0; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        if (Speed{a.body.velocity.z} > -6000.0 * mm / s) level_tick = t;
    }
    ASSERT_GE(level_tick, 0) << "the dive never flattened";
    EXPECT_LT(level_tick, 90);
}

// --- Energy-fed edge hold (Phase 5): the ski edge exerts a finite, energy-fed
// counter-force, so the wall grind has a felt, energy-bounded duration and a
// hard load sinks before the line wins, all on the same pool as the jets. ---

namespace {

int const k_regen_per_tick =
    static_cast<int>(suit::describe(suit::SuitType::k_light).energy_regen_per_second *
                     k_physics_tick.numerical_value_in(s));

// Rides a plumb wall for `ticks` holding the given movement key, funded, and
// returns the net energy the hold cost (regen added back in), so the two runs
// are compared on gross drain rather than the regen-offset net change.
int wallHoldEnergyCost(bool move_forward, bool move_right, int ticks) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(9000.0);
    a.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = move_forward;
    in.controls.move_right = move_right;
    in.controls.view_yaw = k_yaw_plus_y_wall;
    for (int t = 0; t < ticks; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
    }
    return k_regen_per_tick * ticks -
           (a.vitals.energy - suit::describe(suit::SuitType::k_light).energy);
}

}  // namespace

// A horizontal line across a plumb wall exerts ~1 g, so its drain lands near
// jet-hover cost (energyDrainPerSecond over the same span) -- never above a full
// 1 g hover.
TEST(EdgeHoldEnergyTest, PlumbWallForwardHoldDrainsLikeJetHover) {
    int const ticks = 40;
    int const cost = wallHoldEnergyCost(/*move_forward=*/true, /*move_right=*/false, ticks);
    double const hover = k_energy_drain_per_second * ticks * k_physics_tick.numerical_value_in(s);
    EXPECT_GT(cost, 0.7 * hover);
    EXPECT_LE(cost, hover);
}

// Drain scales with the off-line demand: a down-angled line (right key, 45 deg
// down the face) puts part of gravity on-line, so it costs strictly less than
// the horizontal hold -- but still more than nothing.
TEST(EdgeHoldEnergyTest, DownAngledLineDrainsLessThanHorizontalHold) {
    int const ticks = 40;
    int const horizontal = wallHoldEnergyCost(/*move_forward=*/true, /*move_right=*/false, ticks);
    int const down_angled = wallHoldEnergyCost(/*move_forward=*/false, /*move_right=*/true, ticks);
    EXPECT_GT(horizontal, down_angled);
    EXPECT_GT(down_angled, 0);
}

// The truncation trap: the per-tick horizontal hold drain is fractional.
// Accumulating it in milli-energy is what keeps the fractional part from being
// silently truncated away each tick into a free hold -- so the gross drain must
// exceed floor(per-tick) * ticks. The per-tick amount is derived from the
// constants (not hardcoded) so this survives a cost_factor retune.
TEST(EdgeHoldEnergyTest, FractionalDrainIsNotTruncatedAway) {
    int const ticks = 20;
    int const cost = wallHoldEnergyCost(/*move_forward=*/true, /*move_right=*/false, ticks);
    // Plumb wall => exerted ~= (1 - offline_fraction) * g, so exerted_ratio is
    // that fraction; per-tick drain = drainRate * ratio * cost_factor * dt.
    double const per_tick = k_energy_drain_per_second * (1.0 - k_ski_offline_accel_fraction) *
                            k_edge_hold_cost_factor * k_physics_tick.numerical_value_in(s);
    int const naive_floor = static_cast<int>(per_tick);  // what per-tick truncation would keep
    ASSERT_GT(per_tick - naive_floor, 0.01) << "pick a tick count where the drain is fractional";
    EXPECT_GT(cost, naive_floor * ticks);
}

// The pool bounds the grind: on a plumb wall the drain beats regen, the pool
// empties, and with nothing left to fund the edge the ride sinks under gravity
// -- the requested natural, timer-free end of a wall grind.
TEST(EdgeHoldEnergyTest, PlumbWallHoldDepletesThePoolThenTheRideSinks) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(9000.0);
    a.vitals.energy = 120;  // a small pool, so it empties within the run
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;
    in.controls.view_yaw = k_yaw_plus_y_wall;
    bool depleted = false;
    for (int t = 0; t < 120; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        if (a.vitals.energy == 0) depleted = true;
    }
    EXPECT_TRUE(depleted) << "drain must beat regen on a plumb wall";
    EXPECT_LT(a.body.velocity.z, -1000 * mm / s) << "an emptied pool must let the ride sink";
}

// A heavy body dropped onto the wall with real downward speed does NOT clamp
// level in a tick: the edge holds gravity but never erases the existing fall
// speed, so the ride keeps sinking while the (free) carve rotates the velocity
// toward the horizontal line, and vz climbs back toward level only over many
// ticks. The sink-then-level signature.
TEST(EdgeHoldEnergyTest, HeavyDownwardLoadedAttachSinksThenLevelsOverManyTicks) {
    GameMap const map = makeWallMap();
    PlayerState a = freshAgent();
    a.suit_type = suit::SuitType::k_heavy;
    a.body.position = Vec3Point<ExactLength>{1650 * mm, 0 * mm, 3000 * mm};
    a.body.prev_position = a.body.position;
    Speed const vz0 = -2200.0 * mm / s;
    a.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 1500 * (mm / s), -2200 * (mm / s)};
    a.vitals.energy = suit::describe(suit::SuitType::k_heavy).energy;
    a.body.structure_supported = true;
    a.body.attach_normal = Vec3<double>{-1.0, 0.0, 0.0};
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;
    in.controls.view_yaw = k_yaw_plus_y_wall;

    Speed vz_after_three{};
    int deep_sink_ticks = 0;  // ticks still falling faster than half the arrival speed
    for (int t = 0; t < 150; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
        Speed const vz{a.body.velocity.z};
        if (t == 2) vz_after_three = vz;
        if (vz < vz0 * 0.5) ++deep_sink_ticks;
    }
    Speed const vz_final{a.body.velocity.z};
    // No instant clamp: three ticks in, it is still falling near its arrival
    // speed, and it stays a deep sink for many ticks after.
    EXPECT_LT(vz_after_three, vz0 * 0.8);
    EXPECT_GT(deep_sink_ticks, 15);
    // The carve then levels it: vz has climbed most of the way back to zero...
    EXPECT_GT(vz_final, vz0 * 0.25);
    // ...but asymptotically, never overshooting up off the wall.
    EXPECT_LT(vz_final, 50 * mm / s);
}

// Terrain invariance: the hold only runs on an attached structure face, so a
// flat-terrain ski ride stays on the pure regen path and never touches the drain
// accumulator (the byte-identical-terrain tripwire, at step granularity).
TEST(EdgeHoldEnergyTest, TerrainRideNeitherDrainsNorTouchesTheAccumulator) {
    GameMap const map = makeFlatTestMap();
    PlayerState a = freshAgent();
    a.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    a.vitals.energy = 100;
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;
    for (int t = 0; t < 50; ++t) {
        a = step(a, in, k_step_now, map).state;
    }
    EXPECT_EQ(a.body.edge_hold_drain_millis, 0);
    EXPECT_GT(a.vitals.energy, 100);  // pure regen, no hold drain
}

// --- Jet-gated active hold (Phase 8): ski + jet (and NOT jump) held on an
// attached face spends jet energy to actively null the off-line (downward, on a
// plumb wall) velocity, so the ride tracks its line instead of drifting -- the
// velocity-space complement to the edge-hold, which only cancels acceleration.
// Gated exactly on ski AND jet; jump routes to the surface-frame thrust
// maneuver; an empty pool exerts nothing (the jetting gate). ---

namespace {

// A rider pressed on the plumb -x wall, riding +y with an initial DOWNWARD
// drift vz -- the residual the edge-hold's acceleration-cancel leaves behind.
PlayerState divingWallRider(double vy, double vz) {
    PlayerState a = attachedWallRider(vy);
    a.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), static_cast<std::int64_t>(vy) * (mm / s),
                                       static_cast<std::int64_t>(vz) * (mm / s)};
    return a;
}

// Rides the plumb wall `ticks` ticks with the given ski/jet keys and a
// horizontal ride line (forward key), returning the final downward speed vz.
Speed wallRideFinalVz(bool ski, bool jet, int energy, int ticks) {
    GameMap const map = makeWallMap();
    PlayerState a = divingWallRider(9000.0, -4000.0);
    a.vitals.energy = energy;
    PlayerInputState in;
    in.controls.ski_held = ski;
    in.controls.attach_held = ski;
    in.controls.jet_held = jet;
    in.controls.move_forward = true;  // horizontal line
    in.controls.view_yaw = k_yaw_plus_y_wall;
    for (int t = 0; t < ticks; ++t) {
        a = step(a, in, k_step_now, map, freeHeading()).state;
    }
    return Speed{a.body.velocity.z};
}

}  // namespace

// The core mechanic: ski + jet drives the downward drift toward zero within a
// short run and drains energy for it; ski-alone (edge-hold + carve) levels far
// slower, so it is still sinking well behind.
TEST(JetHoldTest, SkiJetLevelsDownwardDriftEnergyDrainsSkiAloneLags) {
    int const ticks = 25;
    Speed const vz_jet = wallRideFinalVz(/*ski=*/true, /*jet=*/true,
                                         suit::describe(suit::SuitType::k_light).energy, ticks);
    Speed const vz_ski = wallRideFinalVz(/*ski=*/true, /*jet=*/false,
                                         suit::describe(suit::SuitType::k_light).energy, ticks);
    EXPECT_GT(vz_jet, -1500 * mm / s);          // jet-hold nearly levels the drift
    EXPECT_LT(vz_ski, vz_jet - 1000 * mm / s);  // ski-alone lags well behind

    // ...and the hold costs energy: ski + jet ends below where ski-alone (net
    // regen) does over the same run.
    GameMap const map = makeWallMap();
    auto end_energy = [&](bool jet) {
        PlayerState a = divingWallRider(9000.0, -4000.0);
        a.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
        PlayerInputState in;
        in.controls.ski_held = true;
        in.controls.attach_held = true;
        in.controls.jet_held = jet;
        in.controls.move_forward = true;
        in.controls.view_yaw = k_yaw_plus_y_wall;
        for (int t = 0; t < ticks; ++t) {
            a = step(a, in, k_step_now, map, freeHeading()).state;
        }
        return a.vitals.energy;
    };
    EXPECT_LT(end_energy(/*jet=*/true), end_energy(/*jet=*/false));
}

// The gate: the active leveling engages only when BOTH ski and jet are held.
// Ski-alone (edge-hold path) and jet-alone (hover / thrust vectoring, no ski to
// attach-ride) both leave the drift far less leveled than ski + jet.
TEST(JetHoldTest, GateRequiresBothSkiAndJet) {
    int const ticks = 25;
    int const full = suit::describe(suit::SuitType::k_light).energy;
    Speed const both = wallRideFinalVz(/*ski=*/true, /*jet=*/true, full, ticks);
    Speed const ski_only = wallRideFinalVz(/*ski=*/true, /*jet=*/false, full, ticks);
    Speed const jet_only = wallRideFinalVz(/*ski=*/false, /*jet=*/true, full, ticks);
    EXPECT_GT(both, ski_only + 1000 * mm / s);
    EXPECT_GT(both, jet_only + 1000 * mm / s);
}

// The zero-energy gate: jetting requires prev.vitals.energy > 0, so at an empty pool the
// jet-hold cannot engage and ski + jet resolves on the exact same non-jetting
// path as ski-alone -- byte-identical velocity out. (Mirrors the edge-hold's own
// zero-energy gate.)
TEST(JetHoldTest, ZeroEnergyHoldExertsNothing) {
    GameMap const map = makeWallMap();
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.move_forward = true;
    in.controls.view_yaw = k_yaw_plus_y_wall;
    auto one_step = [&](bool jet) {
        PlayerState a = divingWallRider(9000.0, -4000.0);
        a.vitals.energy = 0;  // empty: the jetting gate is closed
        PlayerInputState i = in;
        i.controls.jet_held = jet;
        return step(a, i, k_step_now, map, freeHeading()).state;
    };
    PlayerState const with_jet = one_step(/*jet=*/true);
    PlayerState const no_jet = one_step(/*jet=*/false);
    EXPECT_EQ(with_jet.body.velocity.z.numerical_value_in(mm / s),
              no_jet.body.velocity.z.numerical_value_in(mm / s));
    EXPECT_EQ(with_jet.body.velocity.y.numerical_value_in(mm / s),
              no_jet.body.velocity.y.numerical_value_in(mm / s));
}

// Reconciliation: thrust_z == +1 (off the face) routes past the passive hold
// into the existing surface-frame thrust branch (not the hold) -- see
// PLAN-keymapping's "Sim mapping": jet_hold requires thrust_z != +1. With
// view +x, "right" is the tangential -y direction, so the branch thrusts the
// body along the face (and, since thrust_z is +1, also off it) -- a nonzero
// along-face speed the hold (no tangential thrust) would never build, visible
// within the first tick before the outward push has a chance to detach it.
TEST(JetHoldTest, ThrustZOffFaceRoutesToSurfaceThrustManeuverNotTheHold) {
    GameMap const map = makeWallMap();
    PlayerState a = attachedWallRider(0.0);  // resting on the wall
    PlayerInputState in;
    in.controls.attach_held = true;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    in.controls.move_right = true;  // view +x makes right the tangential -y direction
    in.controls.view_yaw = 0;
    a = step(a, in, k_step_now, map, freeHeading()).state;
    ASSERT_TRUE(a.body.structure_supported);
    // The surface-frame thrust drove the resting body along the face; the
    // hold applies no tangential thrust, so it would have left vy near zero.
    EXPECT_LT(a.body.velocity.y.numerical_value_in(mm / s), -50);
}

// ---------------------------------------------------------------------------
// PLAN-flag-carrier-load, gravity-gating fix (physics_world.hpp step()'s own PLAN-flag-carrier-
// load paragraph, physics/flag.hpp's flagCarryVelocityCorrection \detail): whether a tick taxes
// gravity's own k_gravity * k_physics_tick out of dv_non_gravity depends on whether `accel`
// actually carried gravity at full, uncancelled strength that tick -- NOT on the `grounded` flag
// alone. Each case below is one of the states that doc paragraph names by name, checked against
// the documented formula itself (not just a carrier-vs-twin ordering, which the plan's original
// three StepWorldTest scenarios already established and which this defect could slip past: the
// bug still gave carrier < twin, just by the wrong amount). An identical non-carrier twin supplies
// the tick's own real (suit-only) velocity change the correction is computed from.
// ---------------------------------------------------------------------------

namespace {

// The velocity change gravity ALONE contributes over one physics tick -- negative z, since
// k_gravity (sim_constants.hpp) is stored as a positive downward magnitude.
Vec3<Speed> gravityDvPerTick() {
    return Vec3<Speed>{0.0 * (mm / s), 0.0 * (mm / s), -(k_gravity * k_physics_tick)};
}

// The flag-carry correction the documented formula predicts for one tick, given the raw (suit-
// only) velocity change an identical twin actually observed, and whether step()'s own doc says
// gravity was taxed out of it this tick.
Vec3<Speed> expectedFlagCorrection(KilogramF64 suit_mass, Vec3<Speed> const& start_velocity,
                                   Vec3<Speed> const& twin_dv_full, bool gravity_taxed_out,
                                   NanosecondI64 dt) {
    Vec3<Speed> const dv_non_gravity =
        gravity_taxed_out ? (twin_dv_full - gravityDvPerTick()) : twin_dv_full;
    return flagCarryVelocityCorrection(suit_mass, start_velocity, dv_non_gravity, dt);
}

// Tolerance for comparing a hand-computed expectation (the twin's own observed dv run through the
// documented formula) against the real stepWorld()/step() output: generous enough for fixed-point
// rounding across a whole tick's integration, but far below the ~8.9 mm/s (a light suit's share,
// m_flag/(suit_mass+m_flag), of one tick's k_gravity * k_physics_tick) that
// applying -- or skipping -- the subtraction on the wrong tick would misplace.
constexpr Speed k_gravity_gating_tolerance = 5.0 * (mm / s);

}  // namespace

// "The one state that keeps full, unshared gravity in dv despite grounded reading true is jetting
// with a direction held and no face support (the first ticks of a jet-off the ground): the full dv
// there still gets g*k_physics_tick subtracted before it reaches the correction." Settle both
// agents onto the ground first (so `grounded` genuinely reads true), then jet with thrust_z held
// (a direction, not a bare hover) for exactly one tick.
TEST(FlagCarrierGravityGatingTest, JetLaunchFromTheGroundWithADirectionStillTaxesGravityOut) {
    GameMap const map = makeFlatTestMap();

    PlayerState carrier = freshAgent();
    carrier.agent_id = 1;
    carrier.suit_type = suit::SuitType::k_light;
    carrier.arm.item = ArmItem::k_flag;
    carrier.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    PlayerState twin = freshAgent();
    twin.agent_id = 2;
    twin.suit_type = suit::SuitType::k_light;
    twin.body.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 0 * mm};

    WorldState world;
    world.agents = {carrier, twin};
    WorldInput const idle_input;  // settle onto the floor first
    for (int i = 0; i < 10; ++i) world = stepWorld(world, idle_input, map);
    ASSERT_EQ(world.agents.size(), 2u);
    ASSERT_TRUE(world.agents[0].body.grounded) << "test setup: must have settled onto the ground";
    ASSERT_TRUE(world.agents[1].body.grounded);

    Vec3<Speed> const start_velocity_carrier{world.agents[0].body.velocity};
    Vec3<Speed> const start_velocity_twin{world.agents[1].body.velocity};

    PlayerInputState jet_up;
    jet_up.controls.jet_held = true;
    jet_up.controls.thrust_z = 1;  // a direction held -- not a bare hover
    WorldInput input;
    input.agent_inputs = {jet_up, jet_up};

    WorldState const next = stepWorld(world, input, map);  // the first launch tick
    ASSERT_EQ(next.agents.size(), 2u);
    Vec3<Speed> const twin_velocity{next.agents[1].body.velocity};
    Vec3<Speed> const twin_dv_full = twin_velocity - start_velocity_twin;

    Vec3<Speed> const expected_correction = expectedFlagCorrection(
        suit::describe(suit::SuitType::k_light).mass, start_velocity_carrier, twin_dv_full,
        /*gravity_taxed_out=*/true, k_physics_tick_ns * ns);
    Vec3<Speed> const expected_carrier_velocity = twin_velocity + expected_correction;
    Vec3<Speed> const carrier_velocity{next.agents[0].body.velocity};

    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.x, carrier_velocity.x,
                         k_gravity_gating_tolerance);
    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.y, carrier_velocity.y,
                         k_gravity_gating_tolerance);
    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.z, carrier_velocity.z,
                         k_gravity_gating_tolerance);
}

// "...nor jetting with gravity cancelled outright by a hover..." A bare jet press with no
// direction at all (thrust_z stays 0, no move key held) -- nothing subtracted; the correction
// reads straight off whatever raw dv hovering itself produces.
TEST(FlagCarrierGravityGatingTest, HoveringWithNoDirectionDoesNotTaxGravityAtAll) {
    GameMap const map = makeFlatTestMap();

    PlayerState carrier = freshAgent();
    carrier.agent_id = 1;
    carrier.suit_type = suit::SuitType::k_light;
    carrier.arm.item = ArmItem::k_flag;
    carrier.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};  // clear of the ground

    PlayerState twin = freshAgent();
    twin.agent_id = 2;
    twin.suit_type = suit::SuitType::k_light;
    twin.body.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 5000 * mm};

    WorldState world;
    world.agents = {carrier, twin};
    PlayerInputState hover_input;
    hover_input.controls.jet_held = true;  // no direction at all: thrust_z stays 0, no move key
    WorldInput input;
    input.agent_inputs = {hover_input, hover_input};

    WorldState const next = stepWorld(world, input, map);
    ASSERT_EQ(next.agents.size(), 2u);

    Vec3<Speed> const twin_velocity{next.agents[1].body.velocity};
    Vec3<Speed> const twin_dv_full = twin_velocity;  // both started at rest
    Vec3<Speed> const expected_correction = expectedFlagCorrection(
        suit::describe(suit::SuitType::k_light).mass, Vec3<Speed>{}, twin_dv_full,
        /*gravity_taxed_out=*/false, k_physics_tick_ns * ns);
    Vec3<Speed> const expected_carrier_velocity = twin_velocity + expected_correction;
    Vec3<Speed> const carrier_velocity{next.agents[0].body.velocity};

    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.x, carrier_velocity.x,
                         k_gravity_gating_tolerance);
    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.y, carrier_velocity.y,
                         k_gravity_gating_tolerance);
    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.z, carrier_velocity.z,
                         k_gravity_gating_tolerance);
}

// "...or jet_hold." The active off-line-velocity-cancel hold engages only while ski + attach + jet
// are all held on an already-attached face (JetHoldTest's own GateRequiresBothSkiAndJet, just
// above) -- exactly the "attached to a face and jetting" state the fix names. Reuses that section's
// own wall-ride fixture and calls step() directly (the same level flagCarryVelocityCorrection is
// wired into, one below stepWorld()).
TEST(FlagCarrierGravityGatingTest, AttachedAndJetHoldingDoesNotTaxGravityAtAll) {
    GameMap const map = makeWallMap();
    PlayerState carrier = attachedWallRider(9000.0);
    carrier.arm.item = ArmItem::k_flag;
    PlayerState const twin = attachedWallRider(9000.0);

    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.controls.jet_held = true;
    in.controls.move_forward = true;  // horizontal ride line -- jet_hold's own fixture
    in.controls.view_yaw = k_yaw_plus_y_wall;

    Vec3<Speed> const start_velocity{carrier.body.velocity};  // both start identical
    PlayerState const carrier_next = step(carrier, in, k_step_now, map, freeHeading()).state;
    PlayerState const twin_next = step(twin, in, k_step_now, map, freeHeading()).state;

    ASSERT_TRUE(carrier_next.body.structure_supported) << "test setup: must stay attached";
    ASSERT_TRUE(twin_next.body.structure_supported);

    Vec3<Speed> const twin_velocity{twin_next.body.velocity};
    Vec3<Speed> const twin_dv_full = twin_velocity - start_velocity;
    Vec3<Speed> const expected_correction = expectedFlagCorrection(
        suit::describe(suit::SuitType::k_light).mass, start_velocity, twin_dv_full,
        /*gravity_taxed_out=*/false, k_physics_tick_ns * ns);
    Vec3<Speed> const expected_carrier_velocity = twin_velocity + expected_correction;
    Vec3<Speed> const carrier_velocity{carrier_next.body.velocity};

    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.x, carrier_velocity.x,
                         k_gravity_gating_tolerance);
    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.y, carrier_velocity.y,
                         k_gravity_gating_tolerance);
    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.z, carrier_velocity.z,
                         k_gravity_gating_tolerance);
}

// "...neither resting on the ground (`grounded && !jetting`...)..." Settled on the floor, not
// jetting at all (an idle stand): nothing subtracted.
TEST(FlagCarrierGravityGatingTest, RestingOnTheGroundNotJettingDoesNotTaxGravityAtAll) {
    GameMap const map = makeFlatTestMap();

    PlayerState carrier = freshAgent();
    carrier.agent_id = 1;
    carrier.suit_type = suit::SuitType::k_light;
    carrier.arm.item = ArmItem::k_flag;
    carrier.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    PlayerState twin = freshAgent();
    twin.agent_id = 2;
    twin.suit_type = suit::SuitType::k_light;
    twin.body.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 0 * mm};

    WorldState world;
    world.agents = {carrier, twin};
    WorldInput const idle_input;  // settle onto the floor, nothing held
    for (int i = 0; i < 10; ++i) world = stepWorld(world, idle_input, map);
    ASSERT_EQ(world.agents.size(), 2u);
    ASSERT_TRUE(world.agents[0].body.grounded) << "test setup: must have settled onto the ground";
    ASSERT_TRUE(world.agents[1].body.grounded);

    Vec3<Speed> const start_velocity_carrier{world.agents[0].body.velocity};
    Vec3<Speed> const start_velocity_twin{world.agents[1].body.velocity};

    WorldState const next = stepWorld(world, idle_input, map);  // one more resting tick
    ASSERT_EQ(next.agents.size(), 2u);
    Vec3<Speed> const twin_velocity{next.agents[1].body.velocity};
    Vec3<Speed> const twin_dv_full = twin_velocity - start_velocity_twin;

    Vec3<Speed> const expected_correction = expectedFlagCorrection(
        suit::describe(suit::SuitType::k_light).mass, start_velocity_carrier, twin_dv_full,
        /*gravity_taxed_out=*/false, k_physics_tick_ns * ns);
    Vec3<Speed> const expected_carrier_velocity = twin_velocity + expected_correction;
    Vec3<Speed> const carrier_velocity{next.agents[0].body.velocity};

    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.x, carrier_velocity.x,
                         k_gravity_gating_tolerance);
    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.y, carrier_velocity.y,
                         k_gravity_gating_tolerance);
    EXPECT_QUANTITY_NEAR(expected_carrier_velocity.z, carrier_velocity.z,
                         k_gravity_gating_tolerance);
}

// The anisotropic ski edge filter itself: a pure decompose-and-scale with no
// case for "this looks like gravity" -- exercised directly (like
// RotateVelocityOntoFaceTest/RequiredAttachPullTest below) so the altitude-
// hold property the spec's example relies on is pinned independent of
// step()'s dir_x gating.
TEST(FilterOffLineAccelTest, PassesNormalAndOnLineComponentsThroughUnscaled) {
    Vec3<double> const normal{0.0, 0.0, 1.0};
    Vec3<double> const line{1.0, 0.0, 0.0};
    // x is on-line, z is normal, y is the off-line remainder.
    Vec3<Acceleration> const accel{2000.0 * (mm / (s * s)), 3000.0 * (mm / (s * s)),
                                   4000.0 * (mm / (s * s))};
    Vec3<Acceleration> const filtered = filterOffLineAccel(accel, normal, line, 0.1);
    EXPECT_NEAR(filtered.x.numerical_value_in(mm / (s * s)), 2000.0, 1e-6);
    EXPECT_NEAR(filtered.y.numerical_value_in(mm / (s * s)), 300.0, 1e-6);
    EXPECT_NEAR(filtered.z.numerical_value_in(mm / (s * s)), 4000.0, 1e-6);
}

// The spec's own example: on a plumb wall, gravity is entirely tangential and
// perpendicular to a horizontal ride line, so it IS the off-line remainder --
// diminished to k_ski_offline_accel_fraction of itself with no gravity-aware
// branch anywhere in filterOffLineAccel. This is what "holding forward holds
// altitude" reduces to once a body actually commits to a horizontal line.
TEST(FilterOffLineAccelTest, DiminishesGravityPerpendicularToAHorizontalLine) {
    Vec3<double> const wall_normal{-1.0, 0.0, 0.0};
    Vec3<double> const horizontal_line{0.0, 1.0, 0.0};
    Vec3<Acceleration> const gravity_accel{0.0 * (mm / (s * s)), 0.0 * (mm / (s * s)), -k_gravity};
    Vec3<Acceleration> const filtered = filterOffLineAccel(
        gravity_accel, wall_normal, horizontal_line, k_ski_offline_accel_fraction);
    EXPECT_NEAR(filtered.z.numerical_value_in(mm / (s * s)),
                (-k_gravity * k_ski_offline_accel_fraction).numerical_value_in(mm / (s * s)), 1e-6);
    EXPECT_NEAR(filtered.x.numerical_value_in(mm / (s * s)), 0.0, 1e-6);
    EXPECT_NEAR(filtered.y.numerical_value_in(mm / (s * s)), 0.0, 1e-6);
}

// --- edgeHoldFilter: the ski edge as a finite, energy-fed counter-force.
// Grip cap, residual pass-through, the zero-energy gate, and the exerted
// magnitude the drain is charged on -- pinned directly, independent of step(). ---

TEST(EdgeHoldFilterTest, BelowTheCapMatchesThePlainFilterAndReportsFullDemand) {
    Vec3<double> const normal{0.0, 0.0, 1.0};
    Vec3<double> const line{1.0, 0.0, 0.0};
    // x on-line, z normal, y the off-line remainder (3000).
    Vec3<Acceleration> const accel{2000.0 * (mm / (s * s)), 3000.0 * (mm / (s * s)),
                                   4000.0 * (mm / (s * s))};
    Acceleration exerted{};
    Vec3<Acceleration> const filtered =
        edgeHoldFilter(accel, normal, line, 0.1, 100000.0 * (mm / (s * s)), &exerted);
    Vec3<Acceleration> const plain = filterOffLineAccel(accel, normal, line, 0.1);
    EXPECT_NEAR(filtered.x.numerical_value_in(mm / (s * s)),
                plain.x.numerical_value_in(mm / (s * s)), 1e-6);
    EXPECT_NEAR(filtered.y.numerical_value_in(mm / (s * s)),
                plain.y.numerical_value_in(mm / (s * s)), 1e-6);
    EXPECT_NEAR(filtered.z.numerical_value_in(mm / (s * s)),
                plain.z.numerical_value_in(mm / (s * s)), 1e-6);
    EXPECT_NEAR(exerted.numerical_value_in(mm / (s * s)), 3000.0 * 0.9,
                1e-6);  // |off_line|*(1-frac)
}

TEST(EdgeHoldFilterTest, AboveTheCapExertsExactlyTheCapAndLetsTheResidualPass) {
    Vec3<double> const normal{0.0, 0.0, 1.0};
    Vec3<double> const line{1.0, 0.0, 0.0};
    Vec3<Acceleration> const accel{2000.0 * (mm / (s * s)), 3000.0 * (mm / (s * s)),
                                   4000.0 * (mm / (s * s))};
    Acceleration exerted{};
    Acceleration const cap = 1000.0 * (mm / (s * s));  // below the 2700 demand
    Vec3<Acceleration> const filtered = edgeHoldFilter(accel, normal, line, 0.1, cap, &exerted);
    EXPECT_NEAR(exerted.numerical_value_in(mm / (s * s)), 1000.0, 1e-6);
    // Off-line residual is the full |off_line| minus the exerted cap: 3000-1000.
    EXPECT_NEAR(filtered.y.numerical_value_in(mm / (s * s)), 2000.0, 1e-6);
    EXPECT_NEAR(filtered.x.numerical_value_in(mm / (s * s)), 2000.0, 1e-6);  // on-line untouched
    EXPECT_NEAR(filtered.z.numerical_value_in(mm / (s * s)), 4000.0, 1e-6);  // normal untouched
}

TEST(EdgeHoldFilterTest, ZeroCapIsTheEnergyGateAndExertsNothing) {
    Vec3<double> const normal{0.0, 0.0, 1.0};
    Vec3<double> const line{1.0, 0.0, 0.0};
    Vec3<Acceleration> const accel{2000.0 * (mm / (s * s)), 3000.0 * (mm / (s * s)),
                                   4000.0 * (mm / (s * s))};
    Acceleration exerted{};
    Vec3<Acceleration> const filtered =
        edgeHoldFilter(accel, normal, line, 0.05, 0.0 * (mm / (s * s)), &exerted);
    EXPECT_NEAR(exerted.numerical_value_in(mm / (s * s)), 0.0, 1e-9);
    EXPECT_NEAR(filtered.x.numerical_value_in(mm / (s * s)), 2000.0, 1e-6);
    EXPECT_NEAR(filtered.y.numerical_value_in(mm / (s * s)), 3000.0, 1e-6);  // full off-line passes
    EXPECT_NEAR(filtered.z.numerical_value_in(mm / (s * s)), 4000.0, 1e-6);
}

TEST(EdgeHoldFilterTest, ADownLineRideHasNoOffLineDemandSoCostsNothing) {
    // Accel entirely on-line + normal: nothing to hold against, so the edge
    // exerts (and the caller charges) nothing -- why a down-the-fall-line ride
    // is free while a horizontal line across the same face is not.
    Vec3<double> const normal{0.0, 0.0, 1.0};
    Vec3<double> const line{1.0, 0.0, 0.0};
    Vec3<Acceleration> const accel{5000.0 * (mm / (s * s)), 0.0 * (mm / (s * s)),
                                   4000.0 * (mm / (s * s))};
    Acceleration exerted{};
    Vec3<Acceleration> const filtered =
        edgeHoldFilter(accel, normal, line, 0.05, k_edge_hold_max_accel, &exerted);
    EXPECT_NEAR(exerted.numerical_value_in(mm / (s * s)), 0.0, 1e-9);
    EXPECT_NEAR(filtered.x.numerical_value_in(mm / (s * s)), 5000.0, 1e-6);
    EXPECT_NEAR(filtered.y.numerical_value_in(mm / (s * s)), 0.0, 1e-6);
    EXPECT_NEAR(filtered.z.numerical_value_in(mm / (s * s)), 4000.0, 1e-6);
}

// Roll special case: on a considerably rolled/steep face (not just a plumb
// wall), the plain view-heading projection would pick up a large z component
// (forward could unintentionally mean "up/down the face"); wallRideLine's
// no-left/right baseline must instead stay horizontal. Exercised directly
// (wallRideLine is exported for exactly this) rather than through step()'s
// dir_x-gated carve.
TEST(WallRideLineTest, NoDirectionBaselineIsHorizontalOnARolledFace) {
    Vec3<double> const rolled_normal = normalized(Vec3<double>{3.0, 1.0, 1.0});
    ASSERT_LT(rolled_normal.z, k_walk_support_cos);  // genuinely steep
    ASSERT_GT(std::abs(rolled_normal.x), 1e-3);      // and genuinely rolled, not plumb
    ASSERT_GT(std::abs(rolled_normal.y), 1e-3);

    constexpr std::uint16_t k_yaw_plus_x = 0;
    Vec3<double> const baseline = wallRideLine(k_yaw_plus_x, rolled_normal, Vec3<Speed>{}, 0.0);
    EXPECT_NEAR(baseline.z, 0.0, 1e-9);
    EXPECT_NEAR(magnitude(baseline), 1.0, 1e-9);
}

// --- Surface following + adhesion budget: the two pure pieces of the attached
// ride's dynamics, exercised directly so the properties they must have (speed
// preservation, sign of the required pull) are pinned independently of any
// particular geometry step() might feed them. ---

namespace {

// The concave-pipe frame used below: outward normal and surface tangent at
// `theta` radians up a pipe whose axis lies along y, measured from the bottom.
Vec3<double> pipeNormalAt(double theta) { return {-std::sin(theta), 0.0, std::cos(theta)}; }
Vec3<double> pipeTangentAt(double theta) { return {std::cos(theta), 0.0, std::sin(theta)}; }

}  // namespace

TEST(RotateVelocityOntoFaceTest, PreservesSpeedExactlyAcrossANormalChange) {
    Vec3<Speed> const v = pipeTangentAt(0.4) * (11000.0 * mm / s);
    Vec3<Speed> const rotated = rotateVelocityOntoFace(v, pipeNormalAt(0.4), pipeNormalAt(0.55));
    EXPECT_NEAR(magnitude(rotated).numerical_value_in(mm / s),
                magnitude(v).numerical_value_in(mm / s), 1e-6);
    // ...and it really did land on the new tangent plane.
    EXPECT_NEAR(dot(rotated, pipeNormalAt(0.55)).numerical_value_in(mm / s), 0.0, 1e-6);
}

TEST(RotateVelocityOntoFaceTest, IsIdentityWhenTheFaceDoesNotTurn) {
    Vec3<Speed> const v{3000.0 * mm / s, -7000.0 * mm / s, 500.0 * mm / s};
    Vec3<double> const n{-1.0, 0.0, 0.0};
    Vec3<Speed> const rotated = rotateVelocityOntoFace(v, n, n);
    EXPECT_NEAR((rotated.x - v.x).numerical_value_in(mm / s), 0.0, 1e-9);
    EXPECT_NEAR((rotated.y - v.y).numerical_value_in(mm / s), 0.0, 1e-9);
    EXPECT_NEAR((rotated.z - v.z).numerical_value_in(mm / s), 0.0, 1e-9);
}

// The two channels never mix: a body leaving the face keeps exactly that much
// leaving speed (a blast can still peel a rider off), and pressing into a face
// never buys ride speed.
TEST(RotateVelocityOntoFaceTest, LeavesTheNormalChannelAlone) {
    Vec3<double> const from = pipeNormalAt(0.3);
    Vec3<double> const to = pipeNormalAt(0.36);
    Vec3<Speed> const v = pipeTangentAt(0.3) * (9000.0 * mm / s) + from * (700.0 * mm / s);
    Vec3<Speed> const rotated = rotateVelocityOntoFace(v, from, to);
    EXPECT_NEAR(dot(rotated, to).numerical_value_in(mm / s), 700.0, 1e-6);
    EXPECT_NEAR(magnitude(rotated).numerical_value_in(mm / s),
                magnitude(v).numerical_value_in(mm / s), 1e-6);
}

// The per-tick property that matters: following a curving face for a whole ride
// must not bleed speed the way a per-tick impact resolution would.
TEST(RotateVelocityOntoFaceTest, RepeatedTicksOnACurvingFaceDoNotBleedSpeed) {
    double const speed0 = 12000.0;
    double const d_theta = 0.02;  // ~1.1 deg of face rotation per tick
    Vec3<Speed> v = pipeTangentAt(0.0) * (speed0 * mm / s);
    for (int t = 0; t < 100; ++t) {
        v = rotateVelocityOntoFace(v, pipeNormalAt(t * d_theta), pipeNormalAt((t + 1) * d_theta));
    }
    EXPECT_NEAR(magnitude(v).numerical_value_in(mm / s), speed0, 1e-3);
}

TEST(RequiredAttachPullTest, FlatFaceNeedsNoPull) {
    Vec3<double> const wall{-1.0, 0.0, 0.0};
    Vec3<Speed> const along{0.0 * mm / s, 14000.0 * mm / s, 0.0 * mm / s};
    EXPECT_NEAR(requiredAttachPull(along, wall, wall).numerical_value_in(mm / (s * s)), 0.0, 1e-6);
}

// A face curving INTO the body (a concave pipe) is pushed around the turn by its
// own reaction: the faster the ride, the less pull the attachment owes.
TEST(RequiredAttachPullTest, ConcaveCurvatureCreditsTheBudget) {
    Vec3<double> const from = pipeNormalAt(0.5);
    Vec3<double> const to = pipeNormalAt(0.52);
    Acceleration const slow = requiredAttachPull(pipeTangentAt(0.5) * (4000.0 * mm / s), from, to);
    Acceleration const fast = requiredAttachPull(pipeTangentAt(0.5) * (12000.0 * mm / s), from, to);
    EXPECT_LT(fast, slow);
}

// Past vertical, the adhesion budget is now tuned above 1 g -- the most gravity
// can pull a body off any face (a ceiling) -- so gravity alone no longer peels a
// past-vertical concave ride: it holds even at a crawl, and speed only helps.
// Energy exhaustion (the edge hold), not gravity, is the end of such a ride now;
// only a convex crest's curvature still exceeds the budget (next test).
TEST(RequiredAttachPullTest, PastVerticalConcaveRideHoldsEvenAtACrawl) {
    double const theta = 2.498;  // ~143 deg up the pipe: normal.z ~= -0.8
    Vec3<double> const from = pipeNormalAt(theta);
    Vec3<double> const to = pipeNormalAt(theta + 0.004);
    ASSERT_LT(to.z, -0.7);
    ASSERT_GT(k_attach_adhesion_max, k_gravity);  // above the 1 g peel bound
    EXPECT_LT(requiredAttachPull(pipeTangentAt(theta) * (2000.0 * mm / s), from, to),
              k_attach_adhesion_max);
    EXPECT_LT(requiredAttachPull(pipeTangentAt(theta) * (12000.0 * mm / s), from, to),
              k_attach_adhesion_max);
}

// A face curving AWAY (a convex crest, a box seam) has to be pulled around, and
// past the budget the attachment simply lets go -- shape-agnostic, no arc radius
// anywhere in the rule.
TEST(RequiredAttachPullTest, ConvexCrestExceedsTheBudgetAtSpeed) {
    // Mirror of the concave frame: the outward normal turns the other way.
    Vec3<double> const from{0.0, 0.0, 1.0};
    Vec3<double> const to = normalized(Vec3<double>{0.04, 0.0, 1.0});
    Vec3<Speed> const slow{2000.0 * mm / s, 0.0 * mm / s, 0.0 * mm / s};
    Vec3<Speed> const fast{20000.0 * mm / s, 0.0 * mm / s, 0.0 * mm / s};
    EXPECT_LT(requiredAttachPull(slow, from, to), k_attach_adhesion_max);
    EXPECT_GT(requiredAttachPull(fast, from, to), k_attach_adhesion_max);
}

// --- gripNormalLoad: the clamp's normal load from the pull the face demands.
// ---

TEST(GripNormalLoadTest, CompressionAtOrBeyondThePreloadBearsNothing) {
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), gripNormalLoad(-2.0 * k_attach_grip_preload));
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), gripNormalLoad(-1.0 * k_attach_grip_preload));
}

TEST(GripNormalLoadTest, ZeroPullBearsExactlyThePreload) {
    EXPECT_QUANTITY_EQ(k_attach_grip_preload, gripNormalLoad(0.0 * mm / (s * s)));
}

TEST(GripNormalLoadTest, TensionAddsOnTopOfThePreload) {
    Acceleration const pull = 3000.0 * mm / (s * s);
    EXPECT_QUANTITY_EQ(k_attach_grip_preload + pull, gripNormalLoad(pull));
}

// Compression is measured against k_attach_grip_taper, not k_attach_grip_preload:
// a sub-vertical face at rest (or a pipe trough under centripetal compression) at
// or past the taper bears nothing at all, and the hold tapers linearly through it.
TEST(GripNormalLoadTest, CompressionAtOrBeyondTheTaperBearsNothing) {
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), gripNormalLoad(-2.0 * k_attach_grip_taper));
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), gripNormalLoad(-1.0 * k_attach_grip_taper));
}

TEST(GripNormalLoadTest, HalfTaperCompressionBearsHalfThePreload) {
    EXPECT_QUANTITY_NEAR(k_attach_grip_preload / 2.0, gripNormalLoad(-k_attach_grip_taper / 2.0),
                         1.0 * mm / (s * s));
}

TEST(GripNormalLoadTest, MonotonicNonDecreasingAcrossASweepOfPulls) {
    Acceleration prev_load = gripNormalLoad(-3.0 * k_attach_grip_preload);
    for (double frac = -2.5; frac <= 2.0; frac += 0.25) {
        Acceleration const load = gripNormalLoad(frac * k_attach_grip_preload);
        EXPECT_GE(load, prev_load);
        prev_load = load;
    }
}

// --- applyGripBrake: one tick of the grip's Coulomb + quadratic-drag brake,
// pinned directly against a plumb wall's outward normal. ---

TEST(ApplyGripBrakeTest, BelowRestThresholdLeavesVelocityUnchangedAndExertsNothing) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    Vec3<Speed> const v{0.0 * mm / s, 3.0 * mm / s, 0.0 * mm / s};
    Acceleration exerted{};
    Vec3<Speed> const out = applyGripBrake(v, n, k_attach_grip_preload, &exerted);
    EXPECT_QUANTITY_EQ(v.x, out.x);
    EXPECT_QUANTITY_EQ(v.y, out.y);
    EXPECT_QUANTITY_EQ(v.z, out.z);
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), exerted);
}

TEST(ApplyGripBrakeTest, ZeroNormalLoadRemovesNothing) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    Vec3<Speed> const v{0.0 * mm / s, 9000.0 * mm / s, 0.0 * mm / s};
    Acceleration exerted{};
    Vec3<Speed> const out = applyGripBrake(v, n, 0.0 * mm / (s * s), &exerted);
    EXPECT_QUANTITY_EQ(v.y, out.y);
    EXPECT_QUANTITY_EQ(0.0 * mm / (s * s), exerted);
}

TEST(ApplyGripBrakeTest, PartialBrakeShrinksTangentialSpeedKeepingDirectionAndNormal) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    Vec3<Speed> const v{0.0 * mm / s, 9000.0 * mm / s, -3000.0 * mm / s};
    Acceleration exerted{};
    Vec3<Speed> const out = applyGripBrake(v, n, k_attach_grip_preload, &exerted);
    Speed const in_speed = magnitude(v);
    Speed const out_speed = magnitude(out);
    EXPECT_LT(out_speed, in_speed);
    // Direction preserved: the y/z ratio is unchanged.
    EXPECT_NEAR(out.y.numerical_value_in(mm / s) / out.z.numerical_value_in(mm / s),
                v.y.numerical_value_in(mm / s) / v.z.numerical_value_in(mm / s), 1e-6);
    EXPECT_QUANTITY_EQ(v.x, out.x);  // normal component untouched
    EXPECT_GT(exerted, 0.0 * mm / (s * s));
    EXPECT_QUANTITY_NEAR(in_speed - out_speed, exerted * k_physics_tick, 1.0 * mm / s);
}

TEST(ApplyGripBrakeTest, FullStopWhenTheBrakeExceedsTheTangentialSpeed) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    Vec3<Speed> const v{0.0 * mm / s, 50.0 * mm / s, 0.0 * mm / s};
    Acceleration exerted{};
    Vec3<Speed> const out = applyGripBrake(v, n, k_attach_grip_preload, &exerted);
    EXPECT_QUANTITY_NEAR(0.0 * mm / s, out.y, 1e-6 * mm / s);
    EXPECT_QUANTITY_NEAR(0.0 * mm / s, out.z, 1e-6 * mm / s);
    EXPECT_QUANTITY_NEAR(50.0 * mm / s, exerted * k_physics_tick, 1.0 * mm / s);
}

namespace {
Speed removedSpeed(Acceleration load, Vec3<Speed> const& v) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    Acceleration exerted{};
    Vec3<Speed> const out = applyGripBrake(v, n, load, &exerted);
    return magnitude(v) - magnitude(out);
}
}  // namespace

TEST(ApplyGripBrakeTest, MoreLoadNeverRemovesLessSpeed) {
    Vec3<Speed> const v{0.0 * mm / s, 9000.0 * mm / s, -3000.0 * mm / s};
    EXPECT_GE(removedSpeed(k_attach_grip_preload, v), removedSpeed(k_attach_grip_preload * 0.5, v));
}

TEST(ApplyGripBrakeTest, MoreTangentialSpeedNeverRemovesLessSpeed) {
    Vec3<Speed> const fast{0.0 * mm / s, 16000.0 * mm / s, 0.0 * mm / s};
    Vec3<Speed> const slow{0.0 * mm / s, 3000.0 * mm / s, 0.0 * mm / s};
    EXPECT_GE(removedSpeed(k_attach_grip_preload, fast), removedSpeed(k_attach_grip_preload, slow));
}

TEST(ApplyGripBrakeTest, NormalComponentPassesThroughExactly) {
    Vec3<double> const n{-1.0, 0.0, 0.0};
    Vec3<Speed> const v{-2000.0 * mm / s, 9000.0 * mm / s, 0.0 * mm / s};
    Acceleration exerted{};
    Vec3<Speed> const out = applyGripBrake(v, n, k_attach_grip_preload, &exerted);
    EXPECT_QUANTITY_EQ(-2000.0 * mm / s, out.x);
}

// --- Smoke: the grip brake and its zero-energy gate, exercised end to end
// through stepWorld -- the entry point the app actually calls. ---

TEST(SmokeTest, StepWorldParksAFundedRiderAndDriftsAnUnfundedOne) {
    GameMap const map = makeWallMap();
    auto one_agent_world = [&](std::int32_t energy) {
        WorldState w;
        w.constraint = freeHeading();
        PlayerState agent = attachedWallRider(8000.0);
        agent.vitals.energy = energy;
        w.agents.push_back(agent);
        return w;
    };
    auto tick_once = [&](WorldState const& world) {
        PlayerInputState in;
        in.controls.ski_held = true;
        in.controls.attach_held = true;
        in.controls.view_yaw = k_yaw_plus_y_wall;
        WorldInput input;
        input.agent_inputs.push_back(in);
        return stepWorld(world, input, map);
    };

    WorldState funded = one_agent_world(suit::describe(suit::SuitType::k_light).energy);
    for (int t = 0; t < 100; ++t) funded = tick_once(funded);
    ASSERT_EQ(funded.agents.size(), 1u);
    PlayerState const& parked = funded.agents.front();
    EXPECT_TRUE(parked.body.structure_supported);
    EXPECT_LT(rideSpeedMmS(parked), 2.0 * k_zero_velocity_threshold.numerical_value_in(mm / s));
    EXPECT_LT(parked.vitals.energy, suit::describe(suit::SuitType::k_light).energy);

    WorldState drained = one_agent_world(0);
    for (int t = 0; t < 100; ++t) drained = tick_once(drained);
    ASSERT_EQ(drained.agents.size(), 1u);
    PlayerState const& drifted = drained.agents.front();
    EXPECT_TRUE(drifted.body.structure_supported);
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    EXPECT_LT(drifted.body.velocity.z.numerical_value_in(mm / s), -100.0);
    EXPECT_GT(drifted.body.velocity.z.numerical_value_in(mm / s), -0.5 * g * 1.0);
}

// PLAN-keymapping's command fields (jet_held/thrust_z, jump_pressed,
// dash_pressed, ski_held/attach_held) are what the key mapper (input/keymap.hpp)
// produces one tick at a time; step() only consumes them (input:keymap_test
// covers the mapper itself). This is the same "feature end to end" contract as
// the SmokeTest above, exercised through the commands rather than a
// continued ride.
TEST(SmokeTest, CommandFieldsDriveJetJumpDashAndWallAttach) {
    GameMap const map = makeFlatTestMap();

    // jet_held + thrust_z == +1: gains altitude and burns energy.
    PlayerState jetting = freshAgent();
    jetting.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    std::int32_t const initial_energy = jetting.vitals.energy;
    PlayerInputState jet_input;
    jet_input.controls.jet_held = true;
    jet_input.controls.thrust_z = 1;
    for (int i = 0; i < 30; ++i) jetting = step(jetting, jet_input, k_step_now, map).state;
    EXPECT_GT(jetting.body.position.z, 0 * mm);
    EXPECT_LT(jetting.vitals.energy, initial_energy);

    // jump_pressed, one tick from the ground: an upward velocity impulse.
    PlayerState grounded = freshAgent();
    grounded.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState jump_input;
    jump_input.intents.jump_pressed = true;
    PlayerState const jumped = step(grounded, jump_input, k_step_now, map).state;
    EXPECT_GT(jumped.body.velocity.z, 0 * mm / s);

    // dash_pressed with a direction held, from rest: a speed jump of at least
    // dashImpulse(suit, 0) * 0.9 for a horizontal dash (PLAN-keymapping "Sim mapping").
    PlayerState at_rest = freshAgent();
    at_rest.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState dash_input;
    dash_input.controls.jet_held = true;
    dash_input.intents.dash_pressed = true;
    dash_input.controls.move_right = true;
    PlayerState const dashed = step(at_rest, dash_input, k_step_now, map).state;
    EXPECT_GT(dashed.body.velocity.x, dashImpulse(suit::SuitType::k_light, 0.0) * 0.9);

    // ski_held + attach_held, heading into a wall: attaches (the attach-contact
    // tests cover the rest of the fresh-grab/continued-ride behavior).
    GameMap const wall_map = makeWallMap();
    PlayerState approaching = freshAgent();
    approaching.suit_type = suit::SuitType::k_light;
    approaching.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    approaching.body.prev_position = approaching.body.position;
    approaching.body.velocity = Vec3<ExactSpeed>{11000 * mm / s, 0 * mm / s, 0 * mm / s};
    PlayerInputState attach_input;
    attach_input.controls.ski_held = true;
    attach_input.controls.attach_held = true;
    for (int i = 0; i < 40 && !approaching.body.structure_supported; ++i) {
        approaching = step(approaching, attach_input, k_step_now, wall_map, freeHeading()).state;
    }
    EXPECT_TRUE(approaching.body.structure_supported);
}

// ---------------------------------------------------------------------------
// PLAN-arm-weapon: stepArm's spin-up/release timing table, pure and
// unit-testable without a world. Values per the plan's own test contract
// (spinup = 500 ms, reload = 1 s, dt = 10 ms, all as nanos).
// ---------------------------------------------------------------------------

TEST(StepArmTest, IdleNotHeldStaysIdle) {
    ArmTick const t =
        stepArm(0 * ns, 0 * ns, /*held=*/false, /*release_locked=*/false, /*items_ready=*/3,
                500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 0 * ns);
    EXPECT_EQ(t.cooldown, 0 * ns);
    EXPECT_FALSE(t.launch);
}

// PLAN-arm-alternatives fix round 1: a zero spinup (the grapple's own "fire on release, no
// spin-up") must NOT launch on every idle (never-held) tick just because charge (0) already
// reads as ">= spinup" (0) -- launch also requires a genuinely POSITIVE charge, i.e. a real
// held-then-released edge, per stepArm's own doc comment.
TEST(StepArmTest, ZeroSpinupNeverLaunchesOnAnIdleTickWithNoCommittedCharge) {
    ArmTick const t =
        stepArm(0 * ns, 0 * ns, /*held=*/false, /*release_locked=*/false,
                /*items_ready=*/3, /*spinup=*/0 * ns, 1'500'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 0 * ns);
    EXPECT_FALSE(t.launch);
}

TEST(StepArmTest, IdleHeldCommitsTheCharge) {
    ArmTick const t =
        stepArm(0 * ns, 0 * ns, /*held=*/true, /*release_locked=*/false, /*items_ready=*/3,
                500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 10'000'000 * ns);
    EXPECT_EQ(t.cooldown, 0 * ns);
    EXPECT_FALSE(t.launch);
}

// A press during cooldown is ignored (not queued) -- the cooldown still
// decays on its own.
TEST(StepArmTest, PressDuringCooldownIsIgnoredButCooldownStillDecays) {
    ArmTick const t =
        stepArm(0 * ns, 300'000'000 * ns, /*held=*/true, /*release_locked=*/false,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 0 * ns);
    EXPECT_EQ(t.cooldown, 290'000'000 * ns);
    EXPECT_FALSE(t.launch);
}

// Reaching spin-up while still held does not launch -- holding past it delays
// the launch until release.
TEST(StepArmTest, SpinningWhileHeldReachesSpinupWithoutLaunching) {
    ArmTick const t =
        stepArm(490'000'000 * ns, 0 * ns, /*held=*/true, /*release_locked=*/false,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 500'000'000 * ns);
    EXPECT_EQ(t.cooldown, 0 * ns);
    EXPECT_FALSE(t.launch);
}

TEST(StepArmTest, HoldingPastSpinupKeepsCountingWithoutLaunching) {
    ArmTick const t =
        stepArm(500'000'000 * ns, 0 * ns, /*held=*/true, /*release_locked=*/false,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 510'000'000 * ns);
    EXPECT_EQ(t.cooldown, 0 * ns);
    EXPECT_FALSE(t.launch);
}

TEST(StepArmTest, HoldingWellPastSpinupKeepsCounting) {
    ArmTick const t =
        stepArm(2'000'000'000 * ns, 0 * ns, /*held=*/true, /*release_locked=*/false,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 2'010'000'000 * ns);
    EXPECT_FALSE(t.launch);
}

// Release AFTER spin-up completed: launches immediately, charge resets to 0
// and cooldown becomes the reload (overriding whatever it had decayed to).
TEST(StepArmTest, ReleasingPastSpinupLaunchesAndResetsChargeAndSetsCooldown) {
    ArmTick const t =
        stepArm(510'000'000 * ns, 0 * ns, /*held=*/false, /*release_locked=*/false,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 0 * ns);
    EXPECT_EQ(t.cooldown, 1'000'000'000 * ns);
    EXPECT_TRUE(t.launch);
}

TEST(StepArmTest, ReleasingExactlyAtSpinupLaunches) {
    ArmTick const t =
        stepArm(500'000'000 * ns, 0 * ns, /*held=*/false, /*release_locked=*/false,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 0 * ns);
    EXPECT_EQ(t.cooldown, 1'000'000'000 * ns);
    EXPECT_TRUE(t.launch);
}

// A tap: released before spin-up completes, but a committed charge keeps
// counting whether or not the key is still held.
TEST(StepArmTest, TapBeforeSpinupKeepsCountingWithoutLaunching) {
    ArmTick const t =
        stepArm(20'000'000 * ns, 0 * ns, /*held=*/false, /*release_locked=*/false,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 30'000'000 * ns);
    EXPECT_EQ(t.cooldown, 0 * ns);
    EXPECT_FALSE(t.launch);
}

// Documented discrepancy (PLAN-arm-weapon): the plan's own test-contract table
// writes this exact case as {500 ms, 1 s, true}, but its numbered rule and
// this header's \detail both say a launch always resets the returned charge
// to 0 ("the returned charge is reset to 0"). Testing the header/rule, not
// the contract table's literal charge value, per the tester's brief.
TEST(StepArmTest, TapReachingSpinupOnReleaseLaunchesAndZerosTheCharge) {
    ArmTick const t =
        stepArm(490'000'000 * ns, 0 * ns, /*held=*/false, /*release_locked=*/false,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 0 * ns);
    EXPECT_EQ(t.cooldown, 1'000'000'000 * ns);
    EXPECT_TRUE(t.launch);
}

TEST(StepArmTest, CooldownFloorsAtZeroRatherThanGoingNegative) {
    ArmTick const t =
        stepArm(0 * ns, 5'000'000 * ns, /*held=*/false, /*release_locked=*/false,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.cooldown, 0 * ns);
    EXPECT_FALSE(t.launch);
}

// --- PLAN-weapons-balance: release_locked (the melee-lock rewrite) blocks
// only the RELEASE (launch), never the commit; arm.items_ready gates the
// COMMIT, not the release. ---

// A press while release_locked is true is ignored entirely -- not queued,
// per stepArm's own \detail ("a press during cooldown, with an empty pouch,
// or while release_locked is ignored, not queued").
TEST(StepArmTest, ReleaseLockedHeldDoesNotCommitACharge) {
    ArmTick const t =
        stepArm(0 * ns, 0 * ns, /*held=*/true, /*release_locked=*/true,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 0 * ns);
    EXPECT_FALSE(t.launch);
}

// A charge already past spin-up, held false (a release), but release_locked
// true (a melee swing still out): no launch -- the charge keeps counting
// instead, held or not.
TEST(StepArmTest, ReleaseLockedWithheldFalsePastSpinupWithholdsTheLaunchAndKeepsCounting) {
    ArmTick const t =
        stepArm(510'000'000 * ns, 0 * ns, /*held=*/false, /*release_locked=*/true,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 520'000'000 * ns);
    EXPECT_FALSE(t.launch);
}

// The same charge/held pair, release_locked now false, launches -- isolating
// release_locked (not some other input) as what withheld the launch above.
TEST(StepArmTest, TheSameChargeLaunchesOnceReleaseLockedIsFalse) {
    ArmTick const t =
        stepArm(510'000'000 * ns, 0 * ns, /*held=*/false, /*release_locked=*/false,
                /*items_ready=*/3, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_TRUE(t.launch);
}

// An empty pouch (arm.items_ready == 0) blocks the COMMIT exactly like a press
// during cooldown or a locked release -- charge stays at 0.
TEST(StepArmTest, AnEmptyPouchDoesNotCommitACharge) {
    ArmTick const t =
        stepArm(0 * ns, 0 * ns, /*held=*/true, /*release_locked=*/false,
                /*items_ready=*/0, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_EQ(t.charge, 0 * ns);
    EXPECT_FALSE(t.launch);
}

// arm.items_ready gates the COMMIT only: a charge already committed (grenades_
// ready was > 0 on an earlier tick) still advances and launches even if the
// pouch reads 0 on this exact tick (stepArm is pure per-tick; it has no
// memory of what arm.items_ready was when the charge was first committed).
TEST(StepArmTest, AnAlreadyCommittedChargeStillLaunchesEvenIfGrenadesReadyReadsZeroThisTick) {
    ArmTick const t =
        stepArm(510'000'000 * ns, 0 * ns, /*held=*/false, /*release_locked=*/false,
                /*items_ready=*/0, 500'000'000 * ns, 1'000'000'000 * ns, 10'000'000 * ns);
    EXPECT_TRUE(t.launch);
}

// ---------------------------------------------------------------------------
// PLAN-arm-weapon: step()/stepWorld apply stepArm's timing to
// PlayerState::arm.charge_ns/arm.cooldown_remaining and AgentStepOutput::throw_released,
// independently of the hand-weapon block. One Light agent on a flat map,
// aimed 10 m ahead along +x.
// ---------------------------------------------------------------------------

namespace {

PlayerInputState armInput() {
    PlayerInputState in;
    in.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 0 * mm, 0 * mm};
    return in;
}

// Ticks needed for the charge to reach k_arm_spinup_ns, one k_physics_tick at
// a time -- derived from the two constants (not a pinned "50"), since both
// live in constants.hpp and either could be retuned independently.
std::int64_t armSpinupTicks() { return k_arm_spinup_ns.numerical_value_in(ns) / k_physics_tick_ns; }

// Ticks from the commit/release tick (exclusive) to the tick the arm's own throw swing
// finishes and the thrown object/deployable actually spawns -- see physics_world.cpp's
// `arm_releases_this_tick` (2026-09-07 art-critic fix round 1: the departure now coincides
// with the arm reaching its release pose, not the earlier commit tick). Ceil-divided from
// k_arm_throw_swing_ns/k_physics_tick_ns (not a pinned literal), same derivation style as
// armSpinupTicks() above.
std::int64_t armSwingTicksAfterCommit() {
    return (k_arm_throw_swing_ns.numerical_value_in(ns) + k_physics_tick_ns - 1) /
           k_physics_tick_ns;
}

}  // namespace

TEST(StepArmIntegrationTest, HoldingPastSpinupThenReleasingLaunchesOnlyOnRelease) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState input = armInput();
    input.intents.throw_held = true;

    // Hold well past the spin-up threshold -- per stepArm's own rule a
    // committed charge counts every tick whether or not the key is still
    // held, so holding for only 30 ticks (300 ms, under the 500 ms spin-up)
    // would not yet be launchable on release; hold comfortably past it
    // instead, which is what "false while held, true only on release" means.
    std::int64_t const hold_ticks = armSpinupTicks() + 30;
    for (std::int64_t t = 0; t < hold_ticks; ++t) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        EXPECT_FALSE(state_step.output.throw_released) << "tick " << t;
    }

    input.intents.throw_held = false;  // the release/commit tick -- cooldown starts, but the arm's
                                       // own throw swing has not reached its release pose yet
    AgentStep const state_step_2 = step(state, input, k_step_now, map);
    state = state_step_2.state;
    EXPECT_FALSE(state_step_2.output.throw_released)
        << "the throw commits on the release tick but the thrown object leaves later, on the "
           "swing's own end";
    EXPECT_EQ(state.arm.cooldown_remaining, weapon::describe(weapon::k_default_arm_throw).cooldown);

    std::int64_t const swing_ticks = armSwingTicksAfterCommit();
    for (std::int64_t t = 1; t < swing_ticks; ++t) {
        AgentStep const state_step_3 = step(state, input, k_step_now, map);
        state = state_step_3.state;
        EXPECT_FALSE(state_step_3.output.throw_released) << "tick " << t;
    }
    AgentStep const state_step_4 = step(state, input, k_step_now, map);  // the swing's own end
    state = state_step_4.state;
    EXPECT_TRUE(state_step_4.output.throw_released);

    AgentStep const state_step_5 = step(state, input, k_step_now, map);  // one tick later
    state = state_step_5.state;
    EXPECT_FALSE(state_step_5.output.throw_released);
    EXPECT_EQ(state.arm.charge_ns, 0 * ns);
    EXPECT_EQ(state.arm.cooldown_remaining, weapon::describe(weapon::k_default_arm_throw).cooldown -
                                                (swing_ticks + 1) * k_physics_tick_ns * ns);
}

TEST(StepArmIntegrationTest, TapLaunchesExactlyWhenChargeReachesSpinupNeverEarlier) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState input = armInput();

    // A tap: held for 5 ticks (committing the charge), released well before
    // the spin-up completes -- a committed charge keeps counting either way.
    input.intents.throw_held = true;
    for (int t = 0; t < 5; ++t) state = step(state, input, k_step_now, map).state;
    input.intents.throw_held = false;

    std::int64_t const spinup_ticks = armSpinupTicks();
    ASSERT_GT(spinup_ticks, 5);
    for (std::int64_t t = 5; t < spinup_ticks - 1; ++t) {
        state = step(state, input, k_step_now, map).state;
        EXPECT_EQ(state.arm.cooldown_remaining, 0 * ns) << "committed too early at tick " << t;
    }
    state = step(state, input, k_step_now, map).state;  // the spinup_ticks-th call overall
    EXPECT_EQ(state.arm.cooldown_remaining, weapon::describe(weapon::k_default_arm_throw).cooldown)
        << "never committed on the tick charge reaches spin-up";

    // The thrown object itself leaves later still, on the swing's own end (see
    // physics_world.cpp's arm_releases_this_tick) -- never on the commit tick above.
    std::int64_t const swing_ticks = armSwingTicksAfterCommit();
    for (std::int64_t t = 1; t < swing_ticks; ++t) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        EXPECT_FALSE(state_step.output.throw_released) << "launched too early at tick " << t;
    }
    AgentStep const state_step_2 = step(state, input, k_step_now, map);
    state = state_step_2.state;
    EXPECT_TRUE(state_step_2.output.throw_released)
        << "never launched on the tick the throw swing reaches its own end";
}

TEST(StepArmIntegrationTest, PressDuringCooldownNeverLaunchesButOneAfterCooldownDoes) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState input = armInput();
    std::int64_t const spinup_ticks = armSpinupTicks();

    // Commit and launch a first throw.
    input.intents.throw_held = true;
    for (std::int64_t t = 0; t < spinup_ticks; ++t)
        state = step(state, input, k_step_now, map).state;
    input.intents.throw_held = false;
    state = step(state, input, k_step_now, map).state;
    ASSERT_EQ(state.arm.cooldown_remaining, weapon::describe(weapon::k_default_arm_throw).cooldown)
        << "test setup: the first throw never committed";
    for (std::int64_t t = 1; t < armSwingTicksAfterCommit(); ++t) {
        state = step(state, input, k_step_now, map).state;
    }
    AgentStep const state_step = step(state, input, k_step_now, map);
    state = state_step.state;
    ASSERT_TRUE(state_step.output.throw_released) << "test setup: the first throw never launched";

    // 10 ticks into the cooldown, press again -- it must not commit a charge,
    // so releasing it cannot launch a second throw either.
    for (int t = 0; t < 10; ++t) state = step(state, input, k_step_now, map).state;
    input.intents.throw_held = true;
    state = step(state, input, k_step_now, map).state;
    EXPECT_EQ(state.arm.charge_ns, 0 * ns) << "a press during cooldown must not commit a charge";
    input.intents.throw_held = false;
    AgentStep const state_step_2 = step(state, input, k_step_now, map);
    state = state_step_2.state;
    EXPECT_FALSE(state_step_2.output.throw_released) << "no charge was ever committed to launch";

    // Run out the rest of the cooldown, then press again: this one launches.
    while (state.arm.cooldown_remaining > 0 * ns) state = step(state, input, k_step_now, map).state;
    input.intents.throw_held = true;
    for (std::int64_t t = 0; t < spinup_ticks; ++t)
        state = step(state, input, k_step_now, map).state;
    input.intents.throw_held = false;
    AgentStepOutput last_output;
    for (std::int64_t t = 0; t <= armSwingTicksAfterCommit(); ++t) {
        AgentStep const stepped = step(state, input, k_step_now, map);
        state = stepped.state;
        last_output = stepped.output;
    }
    EXPECT_TRUE(last_output.throw_released) << "a press after the cooldown ends must launch";
}

// Independence: the hand weapon keeps firing on its own cooldown while the
// arm charges, and both produce a FireEvent on the tick the throw's own swing
// ends and the grenade actually leaves the hand -- with consecutive
// projectile ids and projectiles_spawned advancing by 2.
TEST(StepArmIntegrationTest, ChaingunKeepsFiringWhileArmChargesAndBothFireWhenTheSwingEnds) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = freshAgent();
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agent.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    world.agents.push_back(agent);

    PlayerInputState in = armInput();
    in.controls.fire_held = true;
    in.intents.select_slot = agent.slots.current;
    in.intents.throw_held = true;

    int chaingun_fires = 0;
    std::int64_t const spinup_ticks = armSpinupTicks();
    for (std::int64_t t = 0; t < spinup_ticks; ++t) {
        WorldInput input_msg;
        input_msg.agent_inputs.push_back(in);
        WorldStepEvents events;
        world = stepWorld(world, input_msg, map, nullptr, &events);
        for (FireEvent const& f : events.fires) {
            if (weapon::projectile(f.weapon) == weapon::ProjectileType::k_bullet_light)
                ++chaingun_fires;
        }
    }
    EXPECT_GT(chaingun_fires, 1) << "the chaingun never kept auto-firing while the arm charged";

    std::uint64_t const spawned_before_release = world.agents.front().projectiles_spawned;
    in.intents.throw_held = false;  // the release/commit tick -- the grenade itself leaves later
    // The chaingun sits idle for the few ticks between commit and the swing's own end (below),
    // so `spawned_before_release` above stays comparable to a "+2" advance at that end -- the
    // point under test is the two fires landing on the SAME tick, not the chaingun's own
    // between-commit-and-release cadence.
    in.controls.fire_held = false;
    WorldInput release_input;
    release_input.agent_inputs.push_back(in);
    WorldStepEvents release_events;
    world = stepWorld(world, release_input, map, nullptr, &release_events);

    std::int64_t const swing_ticks = armSwingTicksAfterCommit();
    for (std::int64_t t = 1; t < swing_ticks; ++t) {
        WorldInput filler_input;
        filler_input.agent_inputs.push_back(in);
        WorldStepEvents filler_events;
        world = stepWorld(world, filler_input, map, nullptr, &filler_events);
    }
    // Force the chaingun's own cooldown ready on the tick the throw swing ends specifically
    // (its ~6.67-tick period does not otherwise line up with the arm's own timing on every
    // run) -- the point under test is that the hand weapon's cooldown gate is untouched by
    // the arm, not the exact tick their cadences happen to coincide on.
    in.controls.fire_held = true;
    world.agents.front()
        .slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = 0 * ns;
    world.agents.front().slots.spin_ns = weaponSpinup(weapon::WeaponType::k_chaingun_s);
    world.agents.front().slots.spin_rising = true;
    WorldInput swing_end_input;
    swing_end_input.agent_inputs.push_back(in);
    WorldStepEvents swing_end_events;
    world = stepWorld(world, swing_end_input, map, nullptr, &swing_end_events);

    bool saw_chaingun = false;
    bool saw_grenade = false;
    std::uint64_t chaingun_id = 0;
    std::uint64_t grenade_id = 0;
    for (FireEvent const& f : swing_end_events.fires) {
        if (weapon::projectile(f.weapon) == weapon::ProjectileType::k_bullet_light) {
            saw_chaingun = true;
            chaingun_id = f.projectile_id;
        }
        if (weapon::projectile(f.weapon) == weapon::ProjectileType::k_grenade) {
            saw_grenade = true;
            grenade_id = f.projectile_id;
        }
    }
    EXPECT_TRUE(saw_chaingun) << "the chaingun paused on the swing's own end";
    EXPECT_TRUE(saw_grenade) << "the grenade never launched on the swing's own end";
    if (saw_chaingun && saw_grenade) {
        std::uint64_t const hi = std::max(chaingun_id, grenade_id);
        std::uint64_t const lo = std::min(chaingun_id, grenade_id);
        EXPECT_EQ(hi - lo, 1u) << "the two fires on the same tick must get consecutive ids";
    }
    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents.front().projectiles_spawned, spawned_before_release + 2)
        << "projectiles_spawned must advance by 2 on a tick with both a shot and a throw";

    bool grenade_in_world_owned_by_agent = false;
    for (ProjectileState const& p : world.projectiles) {
        if (projectileBody(p) == weapon::ProjectileType::k_grenade &&
            p.owner == world.agents.front().agent_id) {
            grenade_in_world_owned_by_agent = true;
        }
    }
    EXPECT_TRUE(grenade_in_world_owned_by_agent)
        << "the thrown grenade must land in stepWorld's projectiles, owned by the throwing agent";
}

// ---------------------------------------------------------------------------
// PLAN-melee-slot: applyArmorDamage -- melee's own damage entry point, armor
// only, shield never touched. Same floor/no-op/last-damage rules as
// applyDamage above, but through the melee-specific function.
// ---------------------------------------------------------------------------

TEST(ApplyArmorDamageTest, RemovesArmorOnlyLeavingShieldUntouched) {
    PlayerState state = freshAgent();
    state.vitals.shield = 300;
    state.vitals.armor = 500;

    std::int32_t const removed = applyArmorDamage(state, 200, tickFromNanos(1'000'000'000));

    EXPECT_EQ(state.vitals.shield, 300);
    EXPECT_EQ(state.vitals.armor, 300);
    EXPECT_EQ(removed, 200);
    EXPECT_EQ(state.vitals.last_damage, tickFromNanos(1'000'000'000));
}

TEST(ApplyArmorDamageTest, FloorsAtZeroWhenDamageExceedsRemainingArmor) {
    PlayerState state = freshAgent();
    state.vitals.shield = 300;
    state.vitals.armor = 50;

    std::int32_t const removed = applyArmorDamage(state, 200, tickFromNanos(1'000'000'000));

    EXPECT_EQ(state.vitals.armor, 0);
    EXPECT_EQ(removed, 50);
    EXPECT_EQ(state.vitals.shield, 300);  // shield stays untouched, even past a full kill
}

TEST(ApplyArmorDamageTest, ZeroDamageIsANoOpIncludingTheRegenGate) {
    PlayerState state = freshAgent();
    state.vitals.armor = 500;
    state.vitals.last_damage = std::nullopt;

    std::int32_t const removed = applyArmorDamage(state, 0, tickFromNanos(1'000'000'000));

    EXPECT_EQ(state.vitals.armor, 500);
    EXPECT_EQ(removed, 0);
    EXPECT_FALSE(state.vitals.last_damage.has_value());
}

TEST(ApplyArmorDamageTest, NegativeDamageIsANoOp) {
    PlayerState state = freshAgent();
    state.vitals.armor = 500;
    state.vitals.last_damage = std::nullopt;

    std::int32_t const removed = applyArmorDamage(state, -50, tickFromNanos(1'000'000'000));

    EXPECT_EQ(state.vitals.armor, 500);
    EXPECT_EQ(removed, 0);
    EXPECT_FALSE(state.vitals.last_damage.has_value());
}

// PLAN-spawn-funnel: the same invulnerability gate as applyDamage, through the melee-specific
// entry point.
TEST(ApplyArmorDamageTest, NoOpWhileHeldTouchingNothingIncludingTheRegenGate) {
    PlayerState state = freshAgent();
    state.vitals.armor = 500;
    state.vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    state.vitals.last_damage = std::nullopt;

    std::int32_t const removed = applyArmorDamage(state, 100, tickFromNanos(1'000'000'000));

    EXPECT_EQ(removed, 0);
    EXPECT_EQ(state.vitals.armor, 500);
    EXPECT_FALSE(state.vitals.last_damage.has_value());
}

// PLAN-night9-shield-flash: applyArmorDamage's own \detail -- "Never touches `last_shield_block`
// -- melee bypasses shield entirely, so it can never be what blocked the hit." Shield is
// deliberately left nonzero here so a wrongly-wired melee path (one that fell through to
// applyDamage's shield-absorption branch) would be caught.
TEST(ApplyArmorDamageTest, NeverSetsLastShieldBlockEvenWithShieldPresent) {
    PlayerState state = freshAgent();
    state.vitals.shield = 300;
    state.vitals.armor = 500;
    state.vitals.last_shield_block = std::nullopt;

    std::int32_t const removed = applyArmorDamage(state, 200, tickFromNanos(1'000'000'000));

    ASSERT_GT(removed, 0) << "test setup: the hit must actually land";
    EXPECT_FALSE(state.vitals.last_shield_block.has_value());
}

// ---------------------------------------------------------------------------
// PLAN-spawn-funnel: heldInput (the sole freeze rule) and the held-body path
// in step()/stepWorld -- a materialising body (spawn_hold_remaining_ns > 0)
// is frozen, invulnerable, and ignores every command but the weapon-slot
// switch.
// ---------------------------------------------------------------------------

TEST(HeldInputTest, EveryFieldButSlotTimestampAimAndViewSurvivesEverythingElseCleared) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(1'000'000'000);
    in.controls.move_left = true;
    in.controls.move_right = true;
    in.controls.move_forward = true;
    in.controls.move_back = true;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    in.intents.jump_pressed = true;
    in.controls.ski_held = true;
    in.controls.attach_held = true;
    in.intents.dash_pressed = true;
    in.controls.aim_target = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 89 * mm};
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    in.intents.melee_pressed = true;
    in.intents.throw_held = true;
    in.intents.select_slot = 3;
    in.controls.view_yaw = 12345;
    in.controls.view_pitch = -4000;

    PlayerInputState const held = heldInput(in);

    EXPECT_EQ(held.intents.select_slot, in.intents.select_slot);
    EXPECT_EQ(toNanos(held.controls.tick), toNanos(in.controls.tick));
    EXPECT_EQ(toMillimeters(held.controls.aim_target->x), toMillimeters(in.controls.aim_target->x));
    EXPECT_EQ(toMillimeters(held.controls.aim_target->y), toMillimeters(in.controls.aim_target->y));
    EXPECT_EQ(toMillimeters(held.controls.aim_target->z), toMillimeters(in.controls.aim_target->z));
    EXPECT_EQ(held.controls.view_yaw, in.controls.view_yaw);
    EXPECT_EQ(held.controls.view_pitch, in.controls.view_pitch);

    EXPECT_FALSE(held.controls.move_left);
    EXPECT_FALSE(held.controls.move_right);
    EXPECT_FALSE(held.controls.move_forward);
    EXPECT_FALSE(held.controls.move_back);
    EXPECT_FALSE(held.controls.jet_held);
    EXPECT_EQ(held.controls.thrust_z, 0);
    EXPECT_FALSE(held.intents.jump_pressed);
    EXPECT_FALSE(held.controls.ski_held);
    EXPECT_FALSE(held.controls.attach_held);
    EXPECT_FALSE(held.intents.dash_pressed);
    EXPECT_FALSE(held.controls.fire_held);
    EXPECT_FALSE(held.intents.fire_pressed);
    EXPECT_FALSE(held.intents.melee_pressed);
    EXPECT_FALSE(held.intents.throw_held);
}

// PLAN-wrist-laser: the laser has no sim effect but survives the freeze, so a spawning agent can
// already point it.
TEST(HeldInputTest, LaserHeldIsCopiedForBothValues) {
    for (bool const on : {false, true}) {
        PlayerInputState in;
        in.controls.laser_held = on;
        in.controls.jet_held = true;
        EXPECT_EQ(heldInput(in).controls.laser_held, on);
    }
}

// PLAN-wrist-laser: step() copies this tick's laser_held into look.laser_on, whatever the previous
// tick's value was, for a live body and for a spawn-held one.
TEST(StepLaserTest, LaserOnEqualsThisTicksLaserHeld) {
    GameMap const map = makeFlatTestMap();
    for (bool const was_on : {false, true}) {
        for (bool const held : {false, true}) {
            for (bool const spawn_held : {false, true}) {
                PlayerState prev = freshAgent();
                prev.look.laser_on = was_on;
                if (spawn_held) prev.vitals.spawn_hold_remaining_ns = 30'000'000 * ns;
                PlayerInputState in;
                in.controls.tick = k_step_now;
                in.controls.laser_held = held;
                AgentStep const next = step(prev, AgentInput(in), k_step_now, map);
                EXPECT_EQ(next.state.look.laser_on, held)
                    << "was_on " << was_on << " spawn_held " << spawn_held;
            }
        }
    }
}

TEST(HeldInputTest, DefaultInputIsIdempotent) {
    PlayerInputState const in;
    PlayerInputState const held = heldInput(in);
    EXPECT_EQ(toNanos(held.controls.tick), toNanos(in.controls.tick));
    EXPECT_EQ(held.intents.select_slot, in.intents.select_slot);
    EXPECT_EQ(held.controls.view_yaw, in.controls.view_yaw);
    EXPECT_EQ(held.controls.view_pitch, in.controls.view_pitch);
    EXPECT_EQ(toMillimeters(held.controls.aim_target->x), toMillimeters(in.controls.aim_target->x));
    EXPECT_FALSE(held.controls.move_left);
    EXPECT_FALSE(held.controls.jet_held);
    EXPECT_EQ(held.controls.thrust_z, 0);
}

// hold = 30ms (3 ticks): jet+move+fire held every tick leaves position/velocity exactly at the
// spawn's, spawns no projectile, and jetting reads false, for all 3 ticks; the hold reaches 0 on
// the 3rd (still a held tick); the 4th tick is fully live (movement, jetting and firing all
// resume).
TEST(StepHeldBodyTest, ThirtyMsHoldFreezesThreeTicksThenTickFourIsLive) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = freshAgent();
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agent.body.prev_position = agent.body.position;
    agent.vitals.spawn_hold_remaining_ns = 30'000'000 * ns;
    agent.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    world.agents.push_back(agent);

    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    in.controls.move_right = true;
    in.controls.fire_held = true;
    in.intents.select_slot = agent.slots.current;
    WorldInput input;
    input.agent_inputs.push_back(in);

    for (int t = 0; t < 3; ++t) {
        world = stepWorld(world, input, map);
        ASSERT_EQ(world.agents.size(), 1u) << "tick " << t;
        PlayerState const& a = world.agents.front();
        EXPECT_EQ(a.body.position.x, 0 * mm) << "tick " << t;
        EXPECT_EQ(a.body.position.z, 0 * mm) << "tick " << t;
        EXPECT_EQ(a.body.velocity.x, 0 * mm / s) << "tick " << t;
        EXPECT_EQ(a.body.velocity.z, 0 * mm / s) << "tick " << t;
        EXPECT_EQ(a.projectiles_spawned, 0u) << "tick " << t;
        EXPECT_FALSE(a.body.jetting) << "tick " << t;
    }
    EXPECT_EQ(world.agents.front().vitals.spawn_hold_remaining_ns, 0 * ns);

    world = stepWorld(world, input, map);
    EXPECT_GT(world.agents.front().body.position.z, 0 * mm) << "tick 4 must jet normally";
    EXPECT_EQ(world.agents.front().slots.spin_ns, k_physics_tick_ns * ns)
        << "tick 4 must start the chaingun's spin-up";
    std::int64_t const spinup_ticks =
        toNanos(weaponSpinup(weapon::WeaponType::k_chaingun_s)) / k_physics_tick_ns;
    for (std::int64_t t = 1; t < spinup_ticks; ++t) {
        EXPECT_EQ(world.agents.front().projectiles_spawned, 0u) << "live tick " << t;
        world = stepWorld(world, input, map);
    }
    EXPECT_EQ(world.agents.front().projectiles_spawned, 1u)
        << "the first fully spun-up live tick must fire normally";
}

// hold = 10ms (exactly one tick) with select_slot naming a non-empty slot: the slot switch
// still runs on that same held tick, even while movement/jet stay frozen.
TEST(StepHeldBodyTest, SlotSwitchStillRunsWhileHeld) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.vitals.spawn_hold_remaining_ns = 10'000'000 * ns;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;

    PlayerInputState input;
    input.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    input.controls.jet_held = true;
    input.controls.thrust_z =
        1;  // must still be ignored -- proves the freeze applies this same tick

    PlayerState const stepped = step(state, input, k_step_now, map).state;

    EXPECT_EQ(currentWeapon(stepped), weapon::WeaponType::k_pistol);
    EXPECT_EQ(stepped.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_1));
    EXPECT_EQ(stepped.body.position.z, state.body.position.z)
        << "movement/jet must still be ignored";
}

// Boundary: a hold under one tick's worth (5ms, not a tick multiple) still holds for exactly one
// tick, then is live the tick after.
TEST(StepHeldBodyTest, SubTickHoldStillFreezesExactlyOneTickThenIsLive) {
    GameMap const map = makeFlatTestMap();
    PlayerState agent = freshAgent();
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agent.vitals.spawn_hold_remaining_ns =
        5'000'000 * ns;  // half a tick's worth -- not a tick multiple
    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;

    PlayerState const after_one = step(agent, in, k_step_now, map).state;
    EXPECT_EQ(after_one.vitals.spawn_hold_remaining_ns, 0 * ns);
    EXPECT_EQ(after_one.body.position.z, agent.body.position.z) << "still held for this one tick";
    EXPECT_EQ(after_one.body.velocity.z, 0 * mm / s);

    PlayerState const after_two = step(after_one, in, k_step_now, map).state;
    EXPECT_GT(after_two.body.position.z, agent.body.position.z) << "the next tick is live";
}

// PLAN-kill-cam: with `hold_until_release` the hold floors at one tick instead of 0, so the body
// stays held (frozen, not firing, invulnerable) long past its hold; the flag is carried unchanged.
TEST(StepHeldBodyTest, HoldUntilReleaseKeepsTheBodyHeldPastItsHoldAtOneTick) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = freshAgent();
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agent.body.prev_position = agent.body.position;
    agent.vitals.spawn_hold_remaining_ns = 30'000'000 * ns;
    agent.vitals.hold_until_release = true;
    agent.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    world.agents.push_back(agent);

    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    in.controls.move_right = true;
    in.controls.fire_held = true;
    in.intents.select_slot = agent.slots.current;
    WorldInput input;
    input.agent_inputs.push_back(in);

    // The 3-tick hold plus 50 more.
    for (int t = 0; t < 53; ++t) {
        world = stepWorld(world, input, map);
        ASSERT_EQ(world.agents.size(), 1u) << "tick " << t;
        PlayerState const& a = world.agents.front();
        EXPECT_EQ(a.body.position.x, 0 * mm) << "tick " << t;
        EXPECT_EQ(a.body.position.z, 0 * mm) << "tick " << t;
        EXPECT_EQ(a.projectiles_spawned, 0u) << "tick " << t;
        EXPECT_FALSE(a.body.jetting) << "tick " << t;
        EXPECT_TRUE(a.vitals.hold_until_release) << "tick " << t;
        EXPECT_GT(a.vitals.spawn_hold_remaining_ns, 0 * ns) << "tick " << t;
        if (t >= 2) {
            EXPECT_EQ(a.vitals.spawn_hold_remaining_ns, k_physics_tick_ns * ns)
                << "tick " << t << ": from where it would reach 0, one tick";
        }
    }

    PlayerState held = world.agents.front();
    held.vitals.armor = 500;
    EXPECT_EQ(applyArmorDamage(held, 100, tickFromNanos(1'000'000'000)), 0) << "still invulnerable";
    EXPECT_EQ(held.vitals.armor, 500);
}

// PLAN-kill-cam: clearing the flag on a body held at one tick makes it live on the second
// following step (the first still a held tick, bringing the hold to 0).
TEST(StepHeldBodyTest, ClearingHoldUntilReleaseMakesTheBodyLiveOnTheSecondStep) {
    GameMap const map = makeFlatTestMap();
    PlayerState agent = freshAgent();
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agent.vitals.spawn_hold_remaining_ns = 20'000'000 * ns;
    agent.vitals.hold_until_release = true;
    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    for (int t = 0; t < 10; ++t) agent = step(agent, in, k_step_now, map).state;
    ASSERT_EQ(agent.vitals.spawn_hold_remaining_ns, k_physics_tick_ns * ns);

    agent.vitals.hold_until_release = false;
    PlayerState const after_one = step(agent, in, k_step_now, map).state;
    EXPECT_EQ(after_one.vitals.spawn_hold_remaining_ns, 0 * ns);
    EXPECT_EQ(after_one.body.position.z, agent.body.position.z) << "the first step is still held";
    EXPECT_FALSE(after_one.vitals.hold_until_release);

    PlayerState const after_two = step(after_one, in, k_step_now, map).state;
    EXPECT_GT(after_two.body.position.z, agent.body.position.z) << "the second step is live";
}

// PLAN-kill-cam: the flag is inert on a live body (hold 0): it stays live and the flag is carried.
TEST(StepHeldBodyTest, HoldUntilReleaseOnALiveBodyChangesNothing) {
    GameMap const map = makeFlatTestMap();
    PlayerState plain = freshAgent();
    plain.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerState flagged = plain;
    flagged.vitals.hold_until_release = true;
    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    for (int t = 0; t < 5; ++t) {
        plain = step(plain, in, k_step_now, map).state;
        flagged = step(flagged, in, k_step_now, map).state;
    }
    EXPECT_EQ(flagged.vitals.spawn_hold_remaining_ns, 0 * ns);
    EXPECT_TRUE(flagged.vitals.hold_until_release);
    EXPECT_EQ(flagged.body.position.z, plain.body.position.z);
    EXPECT_GT(flagged.body.position.z, 0 * mm);
}

// hold = 0 is not a special case -- it must reproduce a pre-existing fixture's own behavior
// exactly (StepTest.FreeFallAcceleratesFromRest's bound, which never sets this field at all).
TEST(StepHeldBodyTest, ZeroHoldReproducesOrdinaryFreeFallExactly) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
    state.vitals.spawn_hold_remaining_ns =
        0 * ns;  // explicit zero, same as the field's own default
    PlayerInputState const input;

    for (int i = 0; i < 5; ++i) state = step(state, input, k_step_now, map).state;

    EXPECT_LT(state.body.velocity.z, -300 * mm / s);
}

// An explosion's impulse still writes velocity on a held body (applyExplosionForce never gates on
// the hold), but the next step() zeroes it before integrating, so the body never actually moves;
// applyDamage's own gate (tested directly above) means no shield/armor loss and no DamageEvent
// either. The identical blast against the same starting state with hold = 0 both damages and
// displaces -- physics/explosion_test.cc is the reference for that half's own shape.
TEST(StepHeldBodyTest, ExplosionNeitherDamagesNorMovesAHeldBodyButBothWhenLive) {
    GameMap const map = makeFlatTestMap();
    auto const make_target = [](NanosecondI64 hold) {
        PlayerState state = freshAgent();
        state.body.position = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm};
        state.body.prev_position = state.body.position;
        state.vitals.armor = 500;
        state.vitals.shield = k_shield_max_hitpoints;
        state.vitals.spawn_hold_remaining_ns = hold;
        return state;
    };

    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::k_default_arm_throw;

    // Held.
    std::vector<PlayerState> held_agents{make_target(500'000'000 * ns)};
    std::vector<ProjectileState> held_projectiles;
    std::vector<DamageEvent> held_damage;
    applyExplosionForce(explosion, 2'000'000.0 * kg * mm / s, 300.0, /*source_owner=*/999,
                        /*source_team=*/0, &held_agents, &held_projectiles, &held_damage);
    EXPECT_EQ(held_agents[0].vitals.armor, 500);
    EXPECT_EQ(held_agents[0].vitals.shield, k_shield_max_hitpoints);
    EXPECT_TRUE(held_damage.empty());

    PlayerState const held_stepped =
        step(held_agents[0], PlayerInputState{}, k_step_now, map).state;
    EXPECT_EQ(held_stepped.body.position.x, 1000 * mm) << "a held body must never move";
    EXPECT_EQ(held_stepped.body.velocity.x, 0 * mm / s);

    // Live (hold = 0): the identical blast both damages and displaces.
    std::vector<PlayerState> live_agents{make_target(0 * ns)};
    std::vector<ProjectileState> live_projectiles;
    std::vector<DamageEvent> live_damage;
    applyExplosionForce(explosion, 2'000'000.0 * kg * mm / s, 300.0, /*source_owner=*/999,
                        /*source_team=*/0, &live_agents, &live_projectiles, &live_damage);
    EXPECT_LT(live_agents[0].vitals.armor + live_agents[0].vitals.shield,
              500 + k_shield_max_hitpoints);
    EXPECT_FALSE(live_damage.empty());

    PlayerState const live_stepped =
        step(live_agents[0], PlayerInputState{}, k_step_now, map).state;
    EXPECT_GT(live_stepped.body.position.x, 1000 * mm)
        << "a live body must be displaced by the blast";
}

// ---------------------------------------------------------------------------
// PLAN-visual-fidelity-weapons-arm: step() copies the input's view_yaw/view_pitch onto
// PlayerState verbatim every tick (including for a held body), so remote agents' presentation
// (weapon boxes, thrusters, arm) can read an authoritative aim off the wire instead of a velocity
// proxy. CLAMPED movement (the default constraint every test below uses) never reads either
// field, so view_pitch alone must not perturb anything else in the output.
// ---------------------------------------------------------------------------

TEST(StepViewAnglesTest, OutputStateCarriesTheInputsViewYawAndPitchVerbatim) {
    GameMap const map = makeFlatTestMap();
    struct Case {
        std::uint16_t yaw;
        std::int16_t pitch;
    };
    std::array<Case, 3> const cases = {{{0, 0}, {12345, -16384}, {65535, 16384}}};

    for (Case const& c : cases) {
        PlayerState state = freshAgent();
        PlayerInputState input;
        input.controls.view_yaw = c.yaw;
        input.controls.view_pitch = c.pitch;

        PlayerState const stepped = step(state, input, k_step_now, map).state;
        EXPECT_EQ(stepped.look.view_yaw, c.yaw);
        EXPECT_EQ(stepped.look.view_pitch, c.pitch);
    }
}

// state.hpp's AgentLook: step() copies the controls' aim point (present or absent) into the look.
TEST(StepViewAnglesTest, OutputLookCarriesTheControlsAimPointOrNone) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    PlayerInputState with;
    with.controls.aim_target = Vec3Point<ExactLength>{8000 * mm, -2500 * mm, 1300 * mm};
    PlayerState const aimed = step(state, with, k_step_now, map).state;
    ASSERT_TRUE(aimed.look.aim_target.has_value());
    EXPECT_EQ(aimed.look.aim_target->x, with.controls.aim_target->x);
    EXPECT_EQ(aimed.look.aim_target->y, with.controls.aim_target->y);
    EXPECT_EQ(aimed.look.aim_target->z, with.controls.aim_target->z);

    PlayerState const unaimed = step(aimed, PlayerInputState{}, k_step_now, map).state;
    EXPECT_FALSE(unaimed.look.aim_target.has_value());

    PlayerState held = freshAgent();
    held.vitals.spawn_hold_remaining_ns = 100'000'000 * ns;
    PlayerState const held_aimed = step(held, with, k_step_now, map).state;
    ASSERT_TRUE(held_aimed.look.aim_target.has_value());
    EXPECT_EQ(held_aimed.look.aim_target->x, with.controls.aim_target->x);
}

TEST(StepViewAnglesTest, AHeldBodyStillCarriesTheInputsViewAngles) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.vitals.spawn_hold_remaining_ns = 100'000'000 * ns;
    PlayerInputState input;
    input.controls.view_yaw = 20000;
    input.controls.view_pitch = -8000;

    PlayerState const stepped = step(state, input, k_step_now, map).state;
    EXPECT_EQ(stepped.look.view_yaw, 20000);
    EXPECT_EQ(stepped.look.view_pitch, -8000);
}

TEST(StepViewAnglesTest, ConsecutiveTicksWithDifferentInputsUpdateTheStoredAngles) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    PlayerInputState first;
    first.controls.view_yaw = 1000;
    first.controls.view_pitch = 500;
    state = step(state, first, k_step_now, map).state;
    EXPECT_EQ(state.look.view_yaw, 1000);
    EXPECT_EQ(state.look.view_pitch, 500);

    PlayerInputState second;
    second.controls.view_yaw = 60000;
    second.controls.view_pitch = -12000;
    state = step(state, second, k_step_now, map).state;
    EXPECT_EQ(state.look.view_yaw, 60000);
    EXPECT_EQ(state.look.view_pitch, -12000);
}

// The default (CLAMPED) constraint never reads view_pitch (that is the UNCLAMPED free-heading
// mode's job) -- two runs differing ONLY in the input's pitch must produce byte-identical output
// on every other field.
TEST(StepViewAnglesTest, ViewPitchAloneDoesNotAffectAnythingElseUnderClampedMovement) {
    GameMap const map = makeFlatTestMap();

    PlayerInputState low_pitch;
    low_pitch.controls.jet_held = true;
    low_pitch.controls.thrust_z = 1;
    low_pitch.controls.move_right = true;
    low_pitch.controls.view_pitch = -16000;

    PlayerInputState high_pitch = low_pitch;
    high_pitch.controls.view_pitch = 16000;

    PlayerState low = freshAgent();
    PlayerState high = freshAgent();
    for (int i = 0; i < 10; ++i) {
        low = step(low, low_pitch, k_step_now, map).state;
        high = step(high, high_pitch, k_step_now, map).state;
    }

    EXPECT_EQ(low.body.position.x, high.body.position.x);
    EXPECT_EQ(low.body.position.y, high.body.position.y);
    EXPECT_EQ(low.body.position.z, high.body.position.z);
    EXPECT_EQ(low.body.velocity.x, high.body.velocity.x);
    EXPECT_EQ(low.body.velocity.y, high.body.velocity.y);
    EXPECT_EQ(low.body.velocity.z, high.body.velocity.z);
    EXPECT_EQ(low.vitals.energy, high.vitals.energy);
    EXPECT_EQ(low.body.jetting, high.body.jetting);
    ASSERT_NE(low.look.view_pitch,
              high.look.view_pitch);  // sanity: the varied field really did differ
}

// ---------------------------------------------------------------------------
// PLAN-melee-slot: resolveMeleeHits, pure over its arguments. Every agent
// below is the default Light suit; targets share z = 0 with the attacker so
// the vertical-overlap test is never what gates a horizontal-only case.
// `melee.swing_yaw = 0` decodes to +x: confirmed against resolveMeleeHits
// itself (a target placed along +x is hit at this yaw; along -x at the same
// distance is not) since no public header names the raw quantum's
// world-space convention -- see the tester's own report for this Doxygen
// gap. Every other geometry test only ever varies the TARGET's position
// around that fixed, verified attacker facing, so the tests never depend on
// the yaw quantum's rotation sense either.
// ---------------------------------------------------------------------------

namespace {

PlayerState meleeAttackerAt(std::uint64_t id, double x_mm, std::uint16_t yaw) {
    PlayerState state = freshAgent();
    state.agent_id = id;
    state.body.position =
        Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm, 0 * mm, 0 * mm};
    state.melee.swing_yaw = yaw;
    return state;
}

// The step outputs resolveMeleeHits reads for `count` agents: agent 0 committed a swing this
// tick, every other agent did not.
std::vector<AgentStepOutput> firstAgentSwings(std::size_t count) {
    std::vector<AgentStepOutput> outputs(count);
    if (count > 0) outputs[0].melee_committed = true;
    return outputs;
}

PlayerState meleeTargetAt(std::uint64_t id, Vec3Point<ExactLength> position) {
    PlayerState state = freshAgent();
    state.agent_id = id;
    state.body.position = position;
    state.vitals.armor = 500;
    return state;
}

// The armor a non-shock swing of `spec` demands: llround(penetratingHitpoints(hit_impulse)).
std::int32_t meleePushDamage(weapon::Melee const& spec) {
    return static_cast<std::int32_t>(std::llround(penetratingHitpoints(spec.hit_impulse)));
}

// The velocity change a swing of `spec` gives `target`: hit_impulse over its suit mass.
Speed meleeKnockbackOn(weapon::Melee const& spec, PlayerState const& target) {
    return Speed{spec.hit_impulse / suit::describe(target.suit_type).mass};
}

}  // namespace

// PLAN-hurt-ring: a landed melee hit records the target's last_damage_yaw toward the attacker --
// here the attacker stands north (+y) of the target, swinging south (-y) to reach it, so the
// recorded bearing points +y.
TEST(ResolveMeleeHitsTest, LandedHitRecordsTargetsLastDamageYawTowardTheAttacker) {
    PlayerState attacker = freshAgent();
    attacker.agent_id = 1;
    attacker.body.position = Vec3Point<ExactLength>{0 * mm, 2000 * mm, 0 * mm};
    attacker.melee.swing_yaw = yawToQuantum(-std::numbers::pi / 2.0);
    std::vector<PlayerState> agents = {
        attacker, meleeTargetAt(2, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm})};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(500'000'000), &dmg,
                     false);

    ASSERT_LT(agents[1].vitals.armor, 500);
    ASSERT_TRUE(agents[1].vitals.last_damage.has_value());
    expectYawWithinOneQuantum(agents[1].vitals.last_damage_yaw, std::numbers::pi / 2.0);
}

TEST(ResolveMeleeHitsTest, TargetDirectlyAheadTakesArmorDamageKnockbackAndOneDamageEvent) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    std::vector<PlayerState> agents = {
        meleeAttackerAt(1, 0.0, 0),
        meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm})};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_EQ(agents[1].vitals.armor, std::max(0, 500 - meleePushDamage(spec)));
    EXPECT_QUANTITY_NEAR(meleeKnockbackOn(spec, agents[1]), agents[1].body.velocity.x,
                         1.0 * mm / s);
    ASSERT_EQ(dmg.size(), 1u);
    EXPECT_EQ(dmg[0].source_owner, 1u);
    EXPECT_EQ(dmg[0].target_agent, 2u);
    EXPECT_EQ(dmg[0].amount, meleePushDamage(spec));
}

// events.hpp's DamageEvent::position/velocity: for a melee hit, position is the attacker's own
// position offset toward the target (there is no projectile to report an impact point), and
// velocity is the swing's own knockback vector -- the same one applied to the target.
TEST(ResolveMeleeHitsTest,
     DamageEventCarriesTheAttackersPositionOffsetTowardTheTargetAndTheKnockback) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    PlayerState const attacker = meleeAttackerAt(1, 0.0, 0);
    std::vector<PlayerState> agents = {
        attacker, meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm})};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    ASSERT_EQ(dmg.size(), 1u);
    EXPECT_GT(dmg[0].position.x, attacker.body.position.x)
        << "offset toward the target, which sits in +x of the attacker";
    EXPECT_QUANTITY_EQ(attacker.body.position.y, dmg[0].position.y);
    EXPECT_QUANTITY_EQ(attacker.body.position.z, dmg[0].position.z);
    EXPECT_QUANTITY_NEAR(meleeKnockbackOn(spec, agents[1]), dmg[0].velocity.x, 1.0 * mm / s);
    EXPECT_QUANTITY_EQ(0 * mm / s, dmg[0].velocity.y);
    EXPECT_QUANTITY_EQ(0 * mm / s, dmg[0].velocity.z);
}

// PLAN-unify-force-damage AC10: the blade costs a light and a heavy the same armor (shield
// untouched) and knocks them back in the inverse ratio of their masses.
TEST(ResolveMeleeHitsTest, BladeOnALightAndAHeavyCostsEqualArmorAndKnocksBackInInverseMassRatio) {
    auto const swing_at = [](suit::SuitType suit) {
        PlayerState target = meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm});
        target.suit_type = suit;
        target.vitals.armor = suit::describe(suit).armor;
        target.vitals.shield = k_shield_max_hitpoints;
        std::vector<PlayerState> agents = {meleeAttackerAt(1, 0.0, 0), target};
        resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), nullptr,
                         false);
        return std::pair{target.vitals.armor - agents[1].vitals.armor, agents[1]};
    };
    auto const [light_loss, light] = swing_at(suit::SuitType::k_light);
    auto const [heavy_loss, heavy] = swing_at(suit::SuitType::k_heavy);
    ASSERT_GT(light_loss, 0);
    EXPECT_EQ(light_loss, heavy_loss);
    EXPECT_EQ(light.vitals.shield, k_shield_max_hitpoints);
    EXPECT_EQ(heavy.vitals.shield, k_shield_max_hitpoints);
    double const mass_ratio = (suit::describe(suit::SuitType::k_light).mass /
                               suit::describe(suit::SuitType::k_heavy).mass)
                                  .numerical_value_in(mp_units::one);
    EXPECT_QUANTITY_NEAR(Speed{light.body.velocity.x} * mass_ratio, Speed{heavy.body.velocity.x},
                         2.0 * mm / s);
}

// The lance adds its shock term on top of its own push damage, so it removes more armor than the
// shock term alone.
TEST(ResolveMeleeHitsTest, LanceArmorLossExceedsItsShockTermAlone) {
    PlayerState attacker = meleeAttackerAt(1, 0.0, 0);
    attacker.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    PlayerState target = meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm});
    std::int32_t const energy = target.vitals.energy;
    std::vector<PlayerState> agents = {attacker, target};
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), nullptr, false);
    ASSERT_GT(agents[1].vitals.overcharge_remaining_ns, 0 * ns) << "setup: the lance must land";
    EXPECT_GT(500 - agents[1].vitals.armor, shockHitpoints(energy, 1.0));
}

TEST(ResolveMeleeHitsTest, ShieldIsNeverTouchedOnlyArmorIs) {
    std::vector<PlayerState> agents = {
        meleeAttackerAt(1, 0.0, 0),
        meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm})};
    agents[1].vitals.shield = 300;

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_EQ(agents[1].vitals.shield, 300);
    EXPECT_LT(agents[1].vitals.armor, 500);
}

TEST(ResolveMeleeHitsTest, TargetBehindTheAttackerIsNotHit) {
    std::vector<PlayerState> agents = {
        meleeAttackerAt(1, 0.0, 0),
        meleeTargetAt(2, Vec3Point<ExactLength>{-2000 * mm, 0 * mm, 0 * mm})};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_EQ(agents[1].vitals.armor, 500);
    EXPECT_TRUE(dmg.empty());
}

TEST(ResolveMeleeHitsTest, TargetInsideTheHalfAngleIsHitJustOutsideItIsNot) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const half_angle_rad = std::acos(spec.half_angle_cos);
    double const offset_rad = 10.0 * std::numbers::pi / 180.0;
    ASSERT_GT(half_angle_rad, offset_rad)
        << "the table's half-angle is too narrow for this test's fixed 10-degree margin";
    double const radius_mm = 2000.0;

    auto point_at_angle = [radius_mm](double angle_rad) {
        return Vec3Point<ExactLength>{
            static_cast<Millimeters>(radius_mm * std::cos(angle_rad)) * mm,
            static_cast<Millimeters>(radius_mm * std::sin(angle_rad)) * mm, 0 * mm};
    };

    std::vector<PlayerState> agents = {
        meleeAttackerAt(1, 0.0, 0), meleeTargetAt(2, point_at_angle(half_angle_rad - offset_rad)),
        meleeTargetAt(3, point_at_angle(half_angle_rad + offset_rad))};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_LT(agents[1].vitals.armor, 500) << "just inside the half-angle must be hit";
    EXPECT_EQ(agents[2].vitals.armor, 500) << "just outside the half-angle must not be hit";
}

TEST(ResolveMeleeHitsTest, TargetPastRangePlusItsOwnRadiusIsNotHit) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const boundary_mm =
        spec.range.numerical_value_in(mm) +
        suit::describe(suit::SuitType::k_light).radius.numerical_value_in(mm) + 1.0;

    std::vector<PlayerState> agents = {
        meleeAttackerAt(1, 0.0, 0),
        meleeTargetAt(
            2, Vec3Point<ExactLength>{static_cast<Millimeters>(boundary_mm) * mm, 0 * mm, 0 * mm})};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_EQ(agents[1].vitals.armor, 500);
    EXPECT_TRUE(dmg.empty());
}

TEST(ResolveMeleeHitsTest, TargetFarAboveIsNotHit) {
    double const z_mm = 2.0 * suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm);
    std::vector<PlayerState> agents = {
        meleeAttackerAt(1, 0.0, 0),
        meleeTargetAt(
            2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, static_cast<Millimeters>(z_mm) * mm})};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_EQ(agents[1].vitals.armor, 500);
    EXPECT_TRUE(dmg.empty());
}

TEST(ResolveMeleeHitsTest, SameTeamHitIsSuppressedUnlessFriendlyFireIsOn) {
    PlayerState attacker = meleeAttackerAt(1, 0.0, 0);
    attacker.team_id = 1;
    PlayerState target = meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm});
    target.team_id = 1;

    std::vector<PlayerState> off_agents = {attacker, target};
    std::vector<DamageEvent> off_dmg;
    resolveMeleeHits(&off_agents, firstAgentSwings(off_agents.size()), tickFromNanos(0), &off_dmg,
                     false);
    EXPECT_EQ(off_agents[1].vitals.armor, 500);
    EXPECT_TRUE(off_dmg.empty());

    std::vector<PlayerState> on_agents = {attacker, target};
    std::vector<DamageEvent> on_dmg;
    resolveMeleeHits(&on_agents, firstAgentSwings(on_agents.size()), tickFromNanos(0), &on_dmg,
                     true);
    EXPECT_LT(on_agents[1].vitals.armor, 500);
    EXPECT_EQ(on_dmg.size(), 1u);
}

TEST(ResolveMeleeHitsTest, TeamZeroAlwaysLandsEvenWithFriendlyFireOff) {
    std::vector<PlayerState> agents = {
        meleeAttackerAt(1, 0.0, 0),
        meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm})};
    // team_id 0 (FFA) on both sides -- already the default.

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_LT(agents[1].vitals.armor, 500);
    EXPECT_EQ(dmg.size(), 1u);
}

TEST(ResolveMeleeHitsTest, TwoTargetsInTheArcBothTakeDamageInVectorOrder) {
    std::vector<PlayerState> agents = {
        meleeAttackerAt(1, 0.0, 0),
        meleeTargetAt(2, Vec3Point<ExactLength>{1500 * mm, 0 * mm, 0 * mm}),
        meleeTargetAt(3, Vec3Point<ExactLength>{2200 * mm, 0 * mm, 0 * mm})};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_LT(agents[1].vitals.armor, 500);
    EXPECT_LT(agents[2].vitals.armor, 500);
    ASSERT_EQ(dmg.size(), 2u);
    EXPECT_EQ(dmg[0].target_agent, 2u);
    EXPECT_EQ(dmg[1].target_agent, 3u);
}

TEST(ResolveMeleeHitsTest, AttackerWithoutMeleeRequestedThisTickHitsNothing) {
    PlayerState attacker = meleeAttackerAt(1, 0.0, 0);
    std::vector<PlayerState> agents = {
        attacker, meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm})};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, std::vector<AgentStepOutput>(agents.size()), tickFromNanos(0), &dmg,
                     false);

    EXPECT_EQ(agents[1].vitals.armor, 500);
    EXPECT_TRUE(dmg.empty());
}

TEST(ResolveMeleeHitsTest, AnAttackerNeverDamagesItself) {
    std::vector<PlayerState> agents = {meleeAttackerAt(1, 0.0, 0)};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_TRUE(dmg.empty());
}

// ---------------------------------------------------------------------------
// PLAN-night8-shock-lance: resolveMeleeHits' shock branch (spec.shock) -- the lance adds
// shockHitpoints(target.vitals.energy, 1.0) to its own push damage, overcharges the target even at
// zero damage, never touches the target's own energy pool or shield, never forces a flag drop, and
// knocks back at the lance row's own (documented-lower) knockback. Every target below is the
// default Light suit (armor 500, energy 1000, same as meleeTargetAt/meleeAttackerAt elsewhere in
// this file).
// ---------------------------------------------------------------------------

TEST(ResolveMeleeHitsTest,
     ShockHitOnFullEnergyTargetRemovesShockHitpointsOverchargesAndLeavesEnergyUnchanged) {
    PlayerState attacker = meleeAttackerAt(1, 0.0, 0);
    attacker.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    PlayerState target = meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm});
    std::int32_t const starting_energy = target.vitals.energy;
    ASSERT_GT(starting_energy, 0) << "test setup: the default (full light) energy pool";
    ASSERT_EQ(target.vitals.overcharge_remaining_ns, 0 * ns)
        << "test setup: not already overcharged";
    std::vector<PlayerState> agents = {attacker, target};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    std::int32_t const expected_damage =
        shockHitpoints(starting_energy, 1.0) +
        meleePushDamage(meleeOf(weapon::WeaponType::k_shock_lance));
    ASSERT_GT(shockHitpoints(starting_energy, 1.0), 0)
        << "test setup: a full light's energy must yield a positive hit";
    EXPECT_EQ(agents[1].vitals.armor, 500 - expected_damage);
    EXPECT_EQ(agents[1].vitals.energy, starting_energy)
        << "the shock lance never reduces the TARGET's own energy pool -- the overcharge is the "
           "denial";
    EXPECT_EQ(agents[1].vitals.overcharge_remaining_ns, k_overcharge_ns);
    ASSERT_EQ(dmg.size(), 1u);
    EXPECT_EQ(dmg[0].amount, expected_damage);
    EXPECT_EQ(dmg[0].flag_drop, FlagDropKind::k_none)
        << "neither melee weapon ever forces a carried flag out of a target's arm";
}

TEST(ResolveMeleeHitsTest, ShockHitOnZeroEnergyTargetDealsOnlyItsPushDamageAndStillOvercharges) {
    PlayerState attacker = meleeAttackerAt(1, 0.0, 0);
    attacker.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    PlayerState target = meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm});
    target.vitals.energy = 0;
    std::vector<PlayerState> agents = {attacker, target};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    std::int32_t const push_damage = meleePushDamage(meleeOf(weapon::WeaponType::k_shock_lance));
    EXPECT_EQ(agents[1].vitals.armor, 500 - push_damage)
        << "shockHitpoints(0, 1.0) is 0 -- only the lance's own push damage is removed";
    EXPECT_EQ(agents[1].vitals.overcharge_remaining_ns, k_overcharge_ns)
        << "a zero-energy target is still grounded (overcharged) by a landed swing";
    EXPECT_EQ(dmg.size(), push_damage > 0 ? 1u : 0u);
}

// meleeOf's own \detail: a shock hit "raises t.vitals.overcharge_remaining_ns to at least
// k_overcharge_ns (never lowers it)".
TEST(ResolveMeleeHitsTest, ShockHitNeverLowersAnAlreadyLongerOvercharge) {
    PlayerState attacker = meleeAttackerAt(1, 0.0, 0);
    attacker.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    PlayerState target = meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm});
    NanosecondI64 const longer = k_overcharge_ns + 500'000'000 * ns;
    target.vitals.overcharge_remaining_ns = longer;
    std::vector<PlayerState> agents = {attacker, target};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_EQ(agents[1].vitals.overcharge_remaining_ns, longer);
}

TEST(ResolveMeleeHitsTest, ShockHitIgnoresShieldExactlyLikeTheBlade) {
    PlayerState attacker = meleeAttackerAt(1, 0.0, 0);
    attacker.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    PlayerState target = meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm});
    target.vitals.shield = 300;
    std::vector<PlayerState> agents = {attacker, target};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_EQ(agents[1].vitals.shield, 300);
    EXPECT_LT(agents[1].vitals.armor, 500);
}

// PLAN-night9-shield-flash: the shock lance's hit still goes through applyArmorDamage (see
// resolveMeleeHits' own \detail: "ignores t's shield either way, the melee slot's own defining
// rule"), so it must never set last_shield_block either, even though a shock hit deals real
// damage and shield is present to absorb it.
TEST(ResolveMeleeHitsTest, ShockHitNeverSetsLastShieldBlockEvenWithShieldPresent) {
    PlayerState attacker = meleeAttackerAt(1, 0.0, 0);
    attacker.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    PlayerState target = meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm});
    target.vitals.shield = 300;
    target.vitals.last_shield_block = std::nullopt;
    std::vector<PlayerState> agents = {attacker, target};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(500'000'000), &dmg,
                     false);

    ASSERT_LT(agents[1].vitals.armor, 500) << "test setup: the shock hit must actually land";
    EXPECT_FALSE(agents[1].vitals.last_shield_block.has_value());
}

TEST(ResolveMeleeHitsTest, ShockHitIsSuppressedByFriendlyFireJustLikeTheBlade) {
    PlayerState attacker = meleeAttackerAt(1, 0.0, 0);
    attacker.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    attacker.team_id = 1;
    PlayerState target = meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm});
    target.team_id = 1;

    std::vector<PlayerState> off_agents = {attacker, target};
    std::vector<DamageEvent> off_dmg;
    resolveMeleeHits(&off_agents, firstAgentSwings(off_agents.size()), tickFromNanos(0), &off_dmg,
                     false);
    EXPECT_EQ(off_agents[1].vitals.armor, 500);
    EXPECT_EQ(off_agents[1].vitals.overcharge_remaining_ns, 0 * ns)
        << "a friendly-fire-suppressed hit must not overcharge the target either";
    EXPECT_TRUE(off_dmg.empty());

    std::vector<PlayerState> on_agents = {attacker, target};
    std::vector<DamageEvent> on_dmg;
    resolveMeleeHits(&on_agents, firstAgentSwings(on_agents.size()), tickFromNanos(0), &on_dmg,
                     true);
    EXPECT_LT(on_agents[1].vitals.armor, 500);
}

// k_melee_extensions's own doc: the lance's knockback is half the blade's --
// melee_table_test.cc pins that relation directly on the table; this pins that the value actually
// APPLIED by resolveMeleeHits is that same row's own knockback.
TEST(ResolveMeleeHitsTest, ShockHitAppliesTheLanceRowsOwnKnockback) {
    weapon::Melee const& lance = meleeOf(weapon::WeaponType::k_shock_lance);
    PlayerState attacker = meleeAttackerAt(1, 0.0, 0);
    attacker.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    std::vector<PlayerState> agents = {
        attacker, meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm})};

    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    ASSERT_FALSE(dmg.empty()) << "test setup: the swing must actually land";
    EXPECT_QUANTITY_NEAR(meleeKnockbackOn(lance, agents[1]), agents[1].body.velocity.x,
                         1.0 * mm / s);
}

// ---------------------------------------------------------------------------
// PLAN-night7-melee-pitch: resolveMeleeHits against a swing latched at a nonzero pitch -- the 3D
// reach, tilted-plane arc and thickness tests physics_world.hpp's own \detail names. Every target
// below stays the default Light suit (same as meleeTargetAt), so the capsule-centre offset added
// to both attacker and target position cancels in the displacement `v` the Doxygen defines -- the
// geometry below can be built straight off the raw positions/meleeSwingDirection/
// aimDirFromYawPitch/meleeSwingNormal the same way the contract itself does. Distances are always
// a fraction of the live spec.range_mm rather than a literal millimetre figure, so a melee-table
// retune (explicitly out of scope, "Must not test: melee table numbers") never forces a rewrite
// here.
// ---------------------------------------------------------------------------

namespace {

PlayerState meleeAttackerWithPitchAt(std::uint64_t id, double x_mm, double y_mm, double z_mm,
                                     double yaw_rad, double pitch_rad) {
    PlayerState state = freshAgent();
    state.agent_id = id;
    state.body.position = Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm,
                                                 static_cast<Millimeters>(y_mm) * mm,
                                                 static_cast<Millimeters>(z_mm) * mm};
    state.melee.swing_yaw = yawToQuantum(yaw_rad);
    state.melee.swing_pitch = pitchToQuantum(pitch_rad);
    return state;
}

Vec3Point<ExactLength> pointFromOrigin(Vec3<double> const& direction, double distance_mm) {
    return Vec3Point<ExactLength>{static_cast<Millimeters>(direction.x * distance_mm) * mm,
                                  static_cast<Millimeters>(direction.y * distance_mm) * mm,
                                  static_cast<Millimeters>(direction.z * distance_mm) * mm};
}

}  // namespace

// Acceptance criteria: "Looking up 60 degrees: a target hovering ... ahead is hit" -- placed
// exactly on the latched aim ray, well within reach, so only the arc/thickness tests (not reach)
// could gate it.
TEST(ResolveMeleeHitsTest, PitchedUpSwingHitsATargetAlongTheLatchedAimDirection) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const pitch = std::numbers::pi / 3.0;  // 60 degrees up
    PlayerState const attacker = meleeAttackerWithPitchAt(1, 0.0, 0.0, 0.0, 0.0, pitch);
    Vec3<double> const f = aimDirFromYawPitch(0.0, pitch);
    double const distance_mm = spec.range.numerical_value_in(mm) * 0.75;

    std::vector<PlayerState> agents = {attacker, meleeTargetAt(2, pointFromOrigin(f, distance_mm))};
    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_LT(agents[1].vitals.armor, 500);
}

// Acceptance criteria: "... a target level at 2m ahead is not [hit]" -- a level target far enough
// out that the tilted plane's thickness test (not the arc, see the arc check below) is what must
// fail it.
TEST(ResolveMeleeHitsTest, PitchedUpSwingMissesALevelTargetAtTheSameHorizontalHeading) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const pitch = std::numbers::pi / 3.0;  // 60 degrees up
    PlayerState const attacker = meleeAttackerWithPitchAt(1, 0.0, 0.0, 0.0, 0.0, pitch);
    double const distance_mm = spec.range.numerical_value_in(mm) * 0.8;

    std::vector<PlayerState> agents = {
        attacker,
        meleeTargetAt(
            2, Vec3Point<ExactLength>{static_cast<Millimeters>(distance_mm) * mm, 0 * mm, 0 * mm})};
    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_EQ(agents[1].vitals.armor, 500);
}

// Acceptance criteria: "Looking level: the hovering target is not hit" -- the SAME point the
// up-look test above lands a hit on, now attacked from a level (pitch 0) swing.
TEST(ResolveMeleeHitsTest, LevelSwingMissesTheTargetThatAnUpLookWouldHaveHit) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const pitch = std::numbers::pi / 3.0;
    Vec3<double> const f = aimDirFromYawPitch(0.0, pitch);
    double const distance_mm = spec.range.numerical_value_in(mm) * 0.75;
    Vec3Point<ExactLength> const hovering_target = pointFromOrigin(f, distance_mm);

    PlayerState const level_attacker = meleeAttackerWithPitchAt(1, 0.0, 0.0, 0.0, 0.0, 0.0);
    std::vector<PlayerState> agents = {level_attacker, meleeTargetAt(2, hovering_target)};
    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_EQ(agents[1].vitals.armor, 500);
}

// Mirrors the up-look case with a downward pitch (Design: "a downward-pitched swing knocks the
// target down as well as back").
TEST(ResolveMeleeHitsTest, PitchedDownSwingHitsATargetAlongTheLatchedAimDirection) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const pitch = -std::numbers::pi / 3.0;  // 60 degrees down
    PlayerState const attacker = meleeAttackerWithPitchAt(1, 0.0, 0.0, 0.0, 0.0, pitch);
    Vec3<double> const f = aimDirFromYawPitch(0.0, pitch);
    double const distance_mm = spec.range.numerical_value_in(mm) * 0.75;

    std::vector<PlayerState> agents = {attacker, meleeTargetAt(2, pointFromOrigin(f, distance_mm))};
    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_LT(agents[1].vitals.armor, 500);
}

// A target directly overhead (pure +z offset, no horizontal component at all) is hit only by a
// swing pitched to match (straight up); a level swing at the identical target position misses --
// the same "matching pitch" property the up/level pair above tests along a forward-leaning ray,
// now tested at the vertical extreme the plan's meleeSwingDirection contract calls out
// separately ("pitch +/-pi/2 stays finite and unit").
TEST(ResolveMeleeHitsTest, TargetDirectlyOverheadIsHitOnlyByAStraightUpPitchedSwing) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const distance_mm = spec.range.numerical_value_in(mm) * 0.9;
    Vec3Point<ExactLength> const overhead{0 * mm, 0 * mm,
                                          static_cast<Millimeters>(distance_mm) * mm};

    PlayerState const attacker_up =
        meleeAttackerWithPitchAt(1, 0.0, 0.0, 0.0, 0.0, std::numbers::pi / 2.0);
    std::vector<PlayerState> up_agents = {attacker_up, meleeTargetAt(2, overhead)};
    std::vector<DamageEvent> up_dmg;
    resolveMeleeHits(&up_agents, firstAgentSwings(up_agents.size()), tickFromNanos(0), &up_dmg,
                     false);
    EXPECT_LT(up_agents[1].vitals.armor, 500)
        << "straight-up pitch must hit a target directly overhead";

    PlayerState const attacker_level = meleeAttackerWithPitchAt(1, 0.0, 0.0, 0.0, 0.0, 0.0);
    std::vector<PlayerState> level_agents = {attacker_level, meleeTargetAt(2, overhead)};
    std::vector<DamageEvent> level_dmg;
    resolveMeleeHits(&level_agents, firstAgentSwings(level_agents.size()), tickFromNanos(0),
                     &level_dmg, false);
    EXPECT_EQ(level_agents[1].vitals.armor, 500)
        << "a level swing must not hit a target directly overhead";
}

// Reach is a full 3D distance now, not merely horizontal (physics_world.hpp's own \detail): a
// target placed exactly along the latched (heavily pitched) aim direction, just inside vs. just
// outside range + its own radius, is hit/missed purely on the 3D distance -- a horizontal-only
// reach test would (wrongly) still land the "just outside" case here, since its horizontal
// component alone is far short of range.
TEST(ResolveMeleeHitsTest, ReachIsAFull3DDistanceAlongTheTiltedAimDirection) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const pitch = std::numbers::pi / 3.0;
    PlayerState const attacker = meleeAttackerWithPitchAt(1, 0.0, 0.0, 0.0, 0.0, pitch);
    Vec3<double> const f = aimDirFromYawPitch(0.0, pitch);
    double const boundary_mm =
        spec.range.numerical_value_in(mm) +
        suit::describe(suit::SuitType::k_light).radius.numerical_value_in(mm);

    std::vector<PlayerState> agents = {attacker,
                                       meleeTargetAt(2, pointFromOrigin(f, boundary_mm - 1.0)),
                                       meleeTargetAt(3, pointFromOrigin(f, boundary_mm + 1.0))};
    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_LT(agents[1].vitals.armor, 500) << "just inside range + radius (3D) must be hit";
    EXPECT_EQ(agents[2].vitals.armor, 500) << "just outside range + radius (3D) must not be hit";
}

// The arc boundary holds in the tilted plane exactly as it does horizontally: a point built from
// meleeSwingDirection itself (the swing frame's own parametrization) at the half-angle +/- a
// margin lands exactly in-plane (v.n == 0), isolating the arc test from thickness.
TEST(ResolveMeleeHitsTest, ArcBoundaryHoldsInTheTiltedSwingPlane) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const half_angle_rad = std::acos(spec.half_angle_cos);
    double const offset_rad = 10.0 * std::numbers::pi / 180.0;
    ASSERT_GT(half_angle_rad, offset_rad)
        << "the table's half-angle is too narrow for this test's fixed 10-degree margin";
    double const yaw = 0.3;
    double const pitch = 0.7;
    double const distance_mm = spec.range.numerical_value_in(mm) * 0.5;
    PlayerState const attacker = meleeAttackerWithPitchAt(1, 0.0, 0.0, 0.0, yaw, pitch);

    std::vector<PlayerState> agents = {
        attacker,
        meleeTargetAt(2,
                      pointFromOrigin(meleeSwingDirection(yaw, pitch, half_angle_rad - offset_rad),
                                      distance_mm)),
        meleeTargetAt(3,
                      pointFromOrigin(meleeSwingDirection(yaw, pitch, half_angle_rad + offset_rad),
                                      distance_mm))};
    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_LT(agents[1].vitals.armor, 500)
        << "just inside the half-angle, in the tilted plane, must be hit";
    EXPECT_EQ(agents[2].vitals.armor, 500)
        << "just outside the half-angle, in the tilted plane, must not be hit";
}

// Thickness boundary (physics_world.hpp: "t's capsule half height + a's capsule radius"), tested
// directly along the swing normal -- the exact case the contract calls out separately ("v_p
// shorter than 1mm counts as inside the arc"), since a point on the normal has an in-plane
// projection of (near) zero.
TEST(ResolveMeleeHitsTest, ThicknessBoundaryHoldsAlongTheSwingNormalAndCountsAsInsideTheArc) {
    double const yaw = 0.0;
    double const pitch = std::numbers::pi / 4.0;
    PlayerState const attacker = meleeAttackerWithPitchAt(1, 0.0, 0.0, 0.0, yaw, pitch);
    Vec3<double> const n = meleeSwingNormal(yaw, pitch);
    double const threshold_mm = (suit::describe(suit::SuitType::k_light).height * 0.5 +
                                 suit::describe(suit::SuitType::k_light).radius)
                                    .numerical_value_in(mm);

    std::vector<PlayerState> agents = {attacker,
                                       meleeTargetAt(2, pointFromOrigin(n, threshold_mm - 5.0)),
                                       meleeTargetAt(3, pointFromOrigin(n, threshold_mm + 5.0))};
    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_LT(agents[1].vitals.armor, 500) << "just inside the thickness band must be hit";
    EXPECT_EQ(agents[2].vitals.armor, 500) << "just outside the thickness band must not be hit";
}

// Knockback (Design: "spec.knockback along f (3D) instead of the horizontal heading"): the
// target's velocity after a landed hit is spec.knockback scaled along the FULL 3D latched aim
// direction, not just its horizontal component -- including a vertical component with the same
// sign as the pitch.
TEST(ResolveMeleeHitsTest, KnockbackFollowsTheLatched3DSwingDirection) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const yaw = 0.2;
    double const pitch = std::numbers::pi / 4.0;
    PlayerState const attacker = meleeAttackerWithPitchAt(1, 0.0, 0.0, 0.0, yaw, pitch);
    Vec3<double> const f = aimDirFromYawPitch(yaw, pitch);
    double const distance_mm = spec.range.numerical_value_in(mm) * 0.6;

    std::vector<PlayerState> agents = {attacker, meleeTargetAt(2, pointFromOrigin(f, distance_mm))};
    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    ASSERT_LT(agents[1].vitals.armor, 500) << "test setup: the swing must actually land";
    EXPECT_QUANTITY_NEAR(meleeKnockbackOn(spec, agents[1]) * f.x, agents[1].body.velocity.x,
                         1.0 * mm / s);
    EXPECT_QUANTITY_NEAR(meleeKnockbackOn(spec, agents[1]) * f.y, agents[1].body.velocity.y,
                         1.0 * mm / s);
    EXPECT_QUANTITY_NEAR(meleeKnockbackOn(spec, agents[1]) * f.z, agents[1].body.velocity.z,
                         1.0 * mm / s);
    EXPECT_GT(agents[1].body.velocity.z, 0.0 * mm / s)
        << "an upward-pitched swing must knock upward too";
}

// ---------------------------------------------------------------------------
// PLAN-melee-slot: step()'s melee commit/lock rule -- E ("always ready") or
// fire_pressed while the melee slot is equipped both commit a swing; while a
// swing is out, the hand weapon's fire and the arm's launch are both locked.
// ---------------------------------------------------------------------------

TEST(StepMeleeTest, MeleePressedWithCooldownZeroCommitsASwing) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);

    PlayerInputState input;
    input.intents.melee_pressed = true;
    input.controls.view_yaw = 12345;

    AgentStep const next_step = step(state, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_TRUE(next_step.output.melee_committed);
    EXPECT_EQ(next.melee.swing_remaining_ns, spec.swing);
    EXPECT_EQ(next.melee.cooldown_remaining, meleeCooldown(weapon::WeaponType::k_melee));
    EXPECT_EQ(next.melee.swing_yaw, 12345);
}

TEST(StepMeleeTest, PressingMeleeAgainWellWithinTheCooldownDoesNothing) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    PlayerInputState commit;
    commit.intents.melee_pressed = true;
    AgentStep const state_step = step(state, commit, k_step_now, map);
    state = state_step.state;
    ASSERT_TRUE(state_step.output.melee_committed);

    PlayerInputState idle;
    for (int i = 0; i < 9; ++i) state = step(state, idle, k_step_now, map).state;
    ASSERT_GT(state.melee.cooldown_remaining, 0 * ns)
        << "test setup: the cooldown must still be running 10 ticks after the commit";

    PlayerInputState press_again;
    press_again.intents.melee_pressed = true;
    AgentStep const state_step_2 = step(state, press_again, k_step_now, map);
    state = state_step_2.state;

    EXPECT_FALSE(state_step_2.output.melee_committed);
}

TEST(StepMeleeTest, MeleeSlotEquippedPlusFirePressedCommitsASwingInsteadOfFiring) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    ASSERT_EQ(state.slots.current, 0);  // the melee slot, the default

    PlayerInputState input;
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;

    AgentStep const next_step = step(state, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_TRUE(next_step.output.melee_committed);
    EXPECT_GT(next.melee.swing_remaining_ns, 0 * ns);
    EXPECT_FALSE(next_step.output.fire_requested);
}

TEST(StepMeleeTest, SidearmEquippedPlusFirePressedFiresWithNoSwing) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    // PLAN-night4-weapon-pips-pistol-magazine: seed a full magazine, same as a real spawn.
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        magazineRounds(weapon::WeaponType::k_pistol);

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;

    AgentStep const next_step = step(state, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_TRUE(next_step.output.fire_requested);
    EXPECT_FALSE(next_step.output.melee_committed);
    EXPECT_EQ(next.melee.swing_remaining_ns, 0 * ns);
}

// fire_pressed is held (not re-pressed) across the whole loop below, on
// purpose: it isolates the swing's OWN lock (the property under test) from
// the semi-auto rising-edge gate KeyMapper would otherwise apply upstream --
// the same style as WeaponFireTest.ChaingunAutoFiresRepeatedlyWhileHeldAnd-
// CooldownReady above.
TEST(StepMeleeTest, FireLocksDuringASwingAndResumesOnTheTickTheSwingEnds) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    // PLAN-night4-weapon-pips-pistol-magazine: seed a full magazine, same as a real spawn.
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        magazineRounds(weapon::WeaponType::k_pistol);

    PlayerInputState input;
    input.intents.select_slot = state.slots.current;
    input.intents.melee_pressed = true;  // E, the direct-use shortcut -- commits the swing
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;

    AgentStep const state_step = step(state, input, k_step_now, map);
    state = state_step.state;
    ASSERT_GT(state.melee.swing_remaining_ns, 0 * ns);
    EXPECT_FALSE(state_step.output.fire_requested) << "the commit tick itself must be locked";

    input.intents.melee_pressed = false;
    bool unlocked = false;
    for (int guard = 0; guard < 200 && !unlocked; ++guard) {
        AgentStep const state_step_2 = step(state, input, k_step_now, map);
        state = state_step_2.state;
        if (state.melee.swing_remaining_ns > 0 * ns) {
            EXPECT_FALSE(state_step_2.output.fire_requested)
                << "fire must stay locked while the swing is out";
        } else {
            EXPECT_TRUE(state_step_2.output.fire_requested)
                << "fire must resume the tick the swing ends";
            unlocked = true;
        }
    }
    ASSERT_TRUE(unlocked) << "the swing never ended within the loop bound";
}

TEST(StepMeleeTest, TheArmsDeferredLaunchIsLockedDuringASwingAndReleasesWhenItEnds) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState input = armInput();
    input.intents.throw_held = true;

    // Charge the arm comfortably past spin-up, same margin as
    // StepArmIntegrationTest.HoldingPastSpinupThenReleasingLaunchesOnlyOnRelease.
    std::int64_t const hold_ticks = armSpinupTicks() + 30;
    for (std::int64_t t = 0; t < hold_ticks; ++t) state = step(state, input, k_step_now, map).state;
    ASSERT_GT(state.arm.charge_ns, 0 * ns) << "test setup: the arm must be fully charged";

    input.intents.throw_held = false;  // released the same tick the swing commits
    input.intents.melee_pressed = true;
    AgentStep const state_step = step(state, input, k_step_now, map);
    state = state_step.state;
    ASSERT_GT(state.melee.swing_remaining_ns, 0 * ns);
    EXPECT_FALSE(state_step.output.throw_released) << "the commit tick itself must lock the launch";

    input.intents.melee_pressed = false;
    bool committed = false;
    for (int guard = 0; guard < 200 && !committed; ++guard) {
        AgentStep const state_step_2 = step(state, input, k_step_now, map);
        state = state_step_2.state;
        if (state.melee.swing_remaining_ns > 0 * ns) {
            EXPECT_FALSE(state_step_2.output.throw_released)
                << "the launch must stay locked while the swing is out";
            EXPECT_EQ(state.arm.cooldown_remaining, 0 * ns)
                << "the arm must not commit while the melee swing locks it";
        } else {
            EXPECT_EQ(state.arm.cooldown_remaining,
                      weapon::describe(weapon::k_default_arm_throw).cooldown)
                << "the deferred commit must land the tick the melee swing ends";
            committed = true;
        }
    }
    ASSERT_TRUE(committed) << "the swing never ended within the loop bound";

    // The thrown object itself leaves later still, once the arm's own throw swing (committed
    // just above) reaches its own end -- see physics_world.cpp's arm_releases_this_tick.
    std::int64_t const swing_ticks = armSwingTicksAfterCommit();
    for (std::int64_t t = 1; t < swing_ticks; ++t) {
        AgentStep const state_step_3 = step(state, input, k_step_now, map);
        state = state_step_3.state;
        EXPECT_FALSE(state_step_3.output.throw_released) << "launched too early at tick " << t;
    }
    AgentStep const state_step_4 = step(state, input, k_step_now, map);
    state = state_step_4.state;
    EXPECT_TRUE(state_step_4.output.throw_released)
        << "the deferred launch must fire on the throw's own swing end";
}

// ---------------------------------------------------------------------------
// PLAN-night7-melee-pitch: PlayerState::melee.swing_pitch -- captured from input.view_pitch at
// commit (state.hpp's own field doc: "the tick the current (or most recent) swing was committed"),
// then latched until the NEXT commit, exactly like melee.swing_yaw's existing latch.
// ---------------------------------------------------------------------------

TEST(StepMeleeTest, MeleePressedCapturesTheCurrentViewPitchAtCommit) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    PlayerInputState input;
    input.intents.melee_pressed = true;
    input.controls.view_pitch = 8192;  // an arbitrary in-range pitch

    AgentStep const next_step = step(state, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_TRUE(next_step.output.melee_committed);
    EXPECT_EQ(next.melee.swing_pitch, 8192);
}

TEST(StepMeleeTest,
     MeleeSwingPitchStaysLatchedThroughTheSwingAndCooldownAndRelatchesOnTheNextCommit) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    PlayerInputState input;
    input.intents.melee_pressed = true;
    input.controls.view_pitch = 5000;
    state = step(state, input, k_step_now, map).state;
    ASSERT_GT(state.melee.swing_remaining_ns, 0 * ns);
    EXPECT_EQ(state.melee.swing_pitch, 5000);

    // The look direction changes while the swing is still out, and stays changed through the
    // reload cooldown -- no new commit happens until the loop below presses again.
    input.intents.melee_pressed = false;
    input.controls.view_pitch = -5000;
    for (int guard = 0; guard < 200 && state.melee.cooldown_remaining > 0 * ns; ++guard) {
        state = step(state, input, k_step_now, map).state;
        EXPECT_EQ(state.melee.swing_pitch, 5000)
            << "the latched pitch must not follow view_pitch until the next commit";
    }
    ASSERT_EQ(state.melee.cooldown_remaining, 0 * ns)
        << "the cooldown never finished within the loop bound";

    // A fresh commit re-latches to the CURRENT view_pitch.
    input.intents.melee_pressed = true;
    state = step(state, input, k_step_now, map).state;
    EXPECT_EQ(state.melee.swing_pitch, -5000);
}

// ---------------------------------------------------------------------------
// PLAN-night8-shock-lance: step()'s melee commit energy gate -- "prev.vitals.energy >=
// meleeOf(...).energy_cost" (0, always true, for the blade); a commit that clears the gate also
// pays energy_cost out of this tick's own pool, whether or not the swing goes on to hit anything.
// ---------------------------------------------------------------------------

namespace {

PlayerState shockLanceState() {
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    return state;
}

}  // namespace

// Energy comfortably above the cost: the pool sits at the suit's own max (so ordinary regen, which
// never exceeds that max, cannot itself account for any change) -- the cost is the only thing that
// can have moved it.
TEST(StepMeleeTest, MeleePressedWithEnergyAtTheSuitsMaxCommitsAndPaysExactlyTheCost) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = shockLanceState();
    state.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_shock_lance);
    ASSERT_GT(spec.energy_cost, 0) << "test setup: the lance must actually cost energy";

    PlayerInputState input;
    input.intents.melee_pressed = true;

    AgentStep const next_step = step(state, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_TRUE(next_step.output.melee_committed);
    EXPECT_EQ(next.melee.swing_remaining_ns, spec.swing);
    EXPECT_EQ(next.melee.cooldown_remaining, meleeCooldown(weapon::WeaponType::k_shock_lance));
    EXPECT_EQ(next.vitals.energy,
              suit::describe(suit::SuitType::k_light).energy - spec.energy_cost);
}

// Energy exactly at the cost: the gate ("prev.vitals.energy >= cost") must still let the swing
// commit. Isolated from this same tick's own energy regen by overcharging the attacker first
// (overcharge suppresses only the not-jetting regen line, per step()'s own \detail -- nothing there
// says melee itself is affected, and the swing committing below confirms it is not), so the
// resulting pool isn't blurred by a regen amount step()'s own \detail never orders against the
// cost.
TEST(StepMeleeTest, MeleePressedWithExactlyTheCostBankedCommitsAndEmptiesThePool) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = shockLanceState();
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_shock_lance);
    state.vitals.energy = spec.energy_cost;
    state.vitals.overcharge_remaining_ns = k_overcharge_ns;

    PlayerInputState input;
    input.intents.melee_pressed = true;

    AgentStep const next_step = step(state, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_TRUE(next_step.output.melee_committed)
        << "overcharge must not block the melee commit itself";
    EXPECT_EQ(next.melee.swing_remaining_ns, spec.swing);
    EXPECT_EQ(next.vitals.energy, 0);
}

TEST(StepMeleeTest, MeleePressedWithLessThanTheCostBankedNeitherCommitsNorStartsACooldown) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = shockLanceState();
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_shock_lance);
    ASSERT_GT(spec.energy_cost, 0);
    state.vitals.energy = spec.energy_cost - 1;

    PlayerInputState input;
    input.intents.melee_pressed = true;

    AgentStep const next_step = step(state, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_FALSE(next_step.output.melee_committed);
    EXPECT_EQ(next.melee.swing_remaining_ns, 0 * ns);
    EXPECT_EQ(next.melee.cooldown_remaining, 0 * ns);
}

// The cost, once paid at commit, is never refunded by a swing that goes on to miss --
// resolveMeleeHits runs afterward and never writes to the attacker's own PlayerState at all.
TEST(StepMeleeTest, MeleeEnergyCostIsPaidAtCommitRegardlessOfWhetherTheSwingLaterMisses) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = shockLanceState();
    state.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_shock_lance);

    PlayerInputState input;
    input.intents.melee_pressed = true;
    PlayerState const next = step(state, input, k_step_now, map).state;
    ASSERT_EQ(next.vitals.energy,
              suit::describe(suit::SuitType::k_light).energy - spec.energy_cost);

    // A target well outside range: the swing must miss.
    double const far_mm = spec.range.numerical_value_in(mm) * 3.0;
    std::vector<PlayerState> agents = {
        next, meleeTargetAt(2, Vec3Point<ExactLength>{static_cast<Millimeters>(far_mm) * mm, 0 * mm,
                                                      0 * mm})};
    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    EXPECT_TRUE(dmg.empty()) << "test setup: the swing must actually miss";
    EXPECT_EQ(agents[0].vitals.energy,
              suit::describe(suit::SuitType::k_light).energy - spec.energy_cost)
        << "a miss must not refund the energy cost already paid at commit";
}

// End-to-end smoke test (PLAN-night8-shock-lance): the same entry points the app uses -- step()
// commits the swing and pays its cost, then resolveMeleeHits lands the hit and overcharges the
// target.
TEST(StepMeleeTest, ShockLanceEndToEndSwingCommitsPaysCostAndLandsAnOverchargingHit) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = shockLanceState();
    state.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_shock_lance);

    PlayerInputState input;
    input.intents.melee_pressed = true;
    input.controls.view_yaw = 0;  // decodes to +x -- the same convention ResolveMeleeHitsTest's own
                                  // section comment establishes and verifies.
    AgentStep const attacker_step = step(state, input, k_step_now, map);
    PlayerState const attacker = attacker_step.state;
    ASSERT_EQ(attacker.vitals.energy,
              suit::describe(suit::SuitType::k_light).energy - spec.energy_cost);
    ASSERT_TRUE(attacker_step.output.melee_committed);

    PlayerState const target = meleeTargetAt(2, Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm});
    std::int32_t const starting_energy = target.vitals.energy;
    std::vector<PlayerState> agents = {attacker, target};
    std::vector<DamageEvent> dmg;
    resolveMeleeHits(&agents, firstAgentSwings(agents.size()), tickFromNanos(0), &dmg, false);

    std::int32_t const expected_damage =
        shockHitpoints(starting_energy, 1.0) +
        meleePushDamage(meleeOf(weapon::WeaponType::k_shock_lance));
    ASSERT_GT(shockHitpoints(starting_energy, 1.0), 0)
        << "test setup: a full light's energy must yield a positive hit";
    EXPECT_EQ(agents[1].vitals.armor, 500 - expected_damage);
    EXPECT_EQ(agents[1].vitals.overcharge_remaining_ns, k_overcharge_ns);
}

// ---------------------------------------------------------------------------
// PLAN-weapons-balance: the stepArm rewrite's own bug fix -- E (melee) with
// throw_held FALSE the entire time must never commit an arm charge or throw a
// grenade (step()'s melee commit rule only sets release_locked, which
// stepArm's own \detail says withholds a LAUNCH, never commits one). This is
// the regression test for ISSUES "Melee throws a grenade": before the
// rewrite, step() passed held = melee_locks_other_weapons || input.throw_held,
// so a melee swing alone (with throw_held == false) still primed the arm.
// ---------------------------------------------------------------------------

TEST(StepMeleeTest, MeleeAloneWithThrowHeldFalseNeverCommitsAChargeOrThrowsForAFullSwingAndAfter) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    PlayerInputState commit;
    commit.intents.melee_pressed = true;  // E -- throw_held stays false the whole test
    AgentStep const state_step = step(state, commit, k_step_now, map);
    state = state_step.state;
    ASSERT_GT(state.melee.swing_remaining_ns, 0 * ns)
        << "test setup: the swing must have committed";
    EXPECT_EQ(state.arm.charge_ns, 0 * ns) << "the commit tick itself must not prime the arm";
    EXPECT_FALSE(state_step.output.throw_released);

    PlayerInputState idle;  // throw_held false, melee_pressed false: just let the swing run out
    while (state.melee.swing_remaining_ns > 0 * ns) {
        AgentStep const state_step_2 = step(state, idle, k_step_now, map);
        state = state_step_2.state;
        EXPECT_EQ(state.arm.charge_ns, 0 * ns) << "arm_charge_ns must stay 0 for the whole swing";
        EXPECT_FALSE(state_step_2.output.throw_released) << "no throw during the swing";
    }
    // Five ticks after the swing ends too -- the arm was never charged, so
    // there is nothing left to deferred-launch.
    for (int t = 0; t < 5; ++t) {
        AgentStep const state_step_3 = step(state, idle, k_step_now, map);
        state = state_step_3.state;
        EXPECT_EQ(state.arm.charge_ns, 0 * ns) << "tick " << t << " after the swing ended";
        EXPECT_FALSE(state_step_3.output.throw_released)
            << "tick " << t << " after the swing ended";
    }
}

// ---------------------------------------------------------------------------
// PLAN-weapons-balance: PlayerState::arm.items_ready/arm.refill_remaining_ns
// -- a launch decrements the pouch; refill is k_grenade_reload_ns per grenade,
// sequential (one at a time, not all in parallel).
// ---------------------------------------------------------------------------

TEST(StepArmIntegrationTest,
     ThreeThrowsInSuccessionOnALightDrainThePouchThenTheFourthPressDoesNothing) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState input = armInput();
    ASSERT_EQ(state.arm.items_ready, suit::describe(suit::SuitType::k_light).grenades);
    std::int64_t const spinup_ticks = armSpinupTicks();

    AgentStepOutput last_output;
    auto const throw_one = [&] {
        input.intents.throw_held = true;
        for (std::int64_t t = 0; t < spinup_ticks; ++t)
            state = step(state, input, k_step_now, map).state;
        input.intents.throw_held = false;
        for (std::int64_t t = 0; t <= armSwingTicksAfterCommit(); ++t) {
            AgentStep const stepped = step(state, input, k_step_now, map);
            state = stepped.state;
            last_output = stepped.output;
        }
    };

    std::uint8_t const start = state.arm.items_ready;
    throw_one();
    ASSERT_TRUE(last_output.throw_released) << "the first throw never launched";
    EXPECT_EQ(state.arm.items_ready, start - 1);

    // Run out this throw's own arm cooldown before priming the next one.
    while (state.arm.cooldown_remaining > 0 * ns) state = step(state, input, k_step_now, map).state;
    throw_one();
    ASSERT_TRUE(last_output.throw_released) << "the second throw never launched";
    EXPECT_EQ(state.arm.items_ready, start - 2);

    while (state.arm.cooldown_remaining > 0 * ns) state = step(state, input, k_step_now, map).state;
    throw_one();
    ASSERT_TRUE(last_output.throw_released) << "the third throw never launched";
    EXPECT_EQ(state.arm.items_ready, 0);

    // The pouch is now empty: a fourth press never even commits a charge.
    while (state.arm.cooldown_remaining > 0 * ns) state = step(state, input, k_step_now, map).state;
    input.intents.throw_held = true;
    state = step(state, input, k_step_now, map).state;
    EXPECT_EQ(state.arm.charge_ns, 0 * ns) << "an empty pouch must not commit a charge";
    input.intents.throw_held = false;
}

TEST(StepArmIntegrationTest, RefillGrantsOneGrenadePerKGrenadeReloadNsSequentially) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    // Start with an empty pouch (as if every grenade had just been thrown) so
    // the refill timer starts immediately.
    state.arm.items_ready = 0;
    PlayerInputState const idle;  // never touches the arm -- only the refill rule under test

    std::int64_t const ticks_per_reload =
        k_grenade_reload_ns.numerical_value_in(ns) / k_physics_tick_ns;

    // "10 s ± 1 tick" per the plan's own test contract -- the per-tick refill
    // rule arms the timer on one tick without decrementing it that same tick
    // (state.hpp's own doc comment), so the exact boundary tick is allowed a
    // one-tick margin either way; this checks well clear of it on both sides.
    for (std::int64_t t = 0; t < ticks_per_reload - 2; ++t)
        state = step(state, idle, k_step_now, map).state;
    EXPECT_EQ(state.arm.items_ready, 0)
        << "must not grant a grenade well before the reload elapses";

    for (int t = 0; t < 4; ++t) state = step(state, idle, k_step_now, map).state;
    EXPECT_EQ(state.arm.items_ready, 1)
        << "the first grenade must arrive at k_grenade_reload_ns +/- 1 tick";

    for (std::int64_t t = 0; t < ticks_per_reload + 4; ++t)
        state = step(state, idle, k_step_now, map).state;
    EXPECT_EQ(state.arm.items_ready, 2)
        << "a second k_grenade_reload_ns later, sequentially, grants the next one";
}

// ---------------------------------------------------------------------------
// physics_world.hpp step()'s live_owned_placed_count parameter (PLAN-protector-arm-mines-findings
// finding 4, "do not regenerate mines that are placed but cross out those fields"): a mine
// loadout's pouch refill treats the carry capacity as reduced by the caller's own count of that
// agent's still-live mines. Uses the 7-argument overload directly, with an empty solids span --
// this parameter's own contract does not depend on any actual world geometry.
// ---------------------------------------------------------------------------

TEST(StepLiveOwnedMinesTest, MineLoadoutRefillStopsAtCapacityMinusLiveMinesCount) {
    GameMap const map = makeFlatTestMap();
    std::vector<StructurePrimitive> const no_solids;
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_grenade;
    state.arm.weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive);
    state.arm.items_ready = 0;
    PlayerInputState const idle;

    std::uint8_t const capacity = armCapacity(state.suit_type, state.arm.item);
    ASSERT_GE(capacity, 2) << "test needs room for a live-mine count below full capacity";
    std::uint8_t const live_mines = static_cast<std::uint8_t>(capacity - 1);

    std::int64_t const ticks_per_reload =
        k_grenade_reload_ns.numerical_value_in(ns) / k_physics_tick_ns;
    // Comfortably enough ticks to fill every slot the (uncapped) capacity allows several times
    // over -- if the cap were not honoured this would overfill past capacity - live_mines.
    for (std::int64_t t = 0; t < ticks_per_reload * (capacity + 2); ++t) {
        state =
            step(state, idle, k_step_now, map, MovementConstraint{}, no_solids, live_mines).state;
    }
    EXPECT_EQ(state.arm.items_ready, capacity - live_mines);
}

TEST(StepLiveOwnedMinesTest, MineLoadoutNeverRefillsWhenLiveMinesCountIsAtOrAboveCapacity) {
    GameMap const map = makeFlatTestMap();
    std::vector<StructurePrimitive> const no_solids;
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_grenade;
    state.arm.weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);
    state.arm.items_ready = 0;
    PlayerInputState const idle;

    std::uint8_t const capacity = armCapacity(state.suit_type, state.arm.item);
    std::int64_t const ticks_per_reload =
        k_grenade_reload_ns.numerical_value_in(ns) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < ticks_per_reload * (capacity + 2); ++t) {
        state = step(state, idle, k_step_now, map, MovementConstraint{}, no_solids, capacity).state;
    }
    EXPECT_EQ(state.arm.items_ready, 0) << "floored at 0, per step().state's own doc";
}

TEST(StepLiveOwnedMinesTest, NonMineArmItemIgnoresTheLiveOwnedMinesCountEntirely) {
    GameMap const map = makeFlatTestMap();
    std::vector<StructurePrimitive> const no_solids;
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_grenade;
    state.arm.weapon = weapon::armThrowWeapon(
        weapon::ImpactBehavior::k_bouncy, weapon::PayloadType::k_explosive);  // not a mine loadout
    state.arm.items_ready = 0;
    PlayerInputState const idle;

    std::uint8_t const capacity = armCapacity(state.suit_type, state.arm.item);
    std::int64_t const ticks_per_reload =
        k_grenade_reload_ns.numerical_value_in(ns) / k_physics_tick_ns;
    // A live_owned_placed_count as large as the whole capacity must have no effect at all for a
    // loadout that does not carry mines.
    for (std::int64_t t = 0; t < ticks_per_reload * (capacity + 2); ++t) {
        state = step(state, idle, k_step_now, map, MovementConstraint{}, no_solids, capacity).state;
    }
    EXPECT_EQ(state.arm.items_ready, capacity);
}

// "resumes when one is destroyed": a mine loadout capped below full capacity by a nonzero
// live_owned_placed_count refills further once the caller reports fewer live mines (as it would
// the tick after one of them is destroyed).
TEST(StepLiveOwnedMinesTest, RefillResumesFurtherWhenTheLiveMinesCountDrops) {
    GameMap const map = makeFlatTestMap();
    std::vector<StructurePrimitive> const no_solids;
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_grenade;
    state.arm.weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive);
    state.arm.items_ready = 0;
    PlayerInputState const idle;

    std::uint8_t const capacity = armCapacity(state.suit_type, state.arm.item);
    ASSERT_GE(capacity, 2);
    std::uint8_t const live_mines = static_cast<std::uint8_t>(capacity - 1);
    std::int64_t const ticks_per_reload =
        k_grenade_reload_ns.numerical_value_in(ns) / k_physics_tick_ns;

    for (std::int64_t t = 0; t < ticks_per_reload * (capacity + 2); ++t) {
        state =
            step(state, idle, k_step_now, map, MovementConstraint{}, no_solids, live_mines).state;
    }
    ASSERT_EQ(state.arm.items_ready, capacity - live_mines) << "test setup: must be capped first";

    // One fewer live mine now (as if the earlier one had just been destroyed): the pouch must be
    // able to refill one slot further.
    for (std::int64_t t = 0; t < ticks_per_reload + 4; ++t) {
        state = step(state, idle, k_step_now, map, MovementConstraint{}, no_solids,
                     static_cast<std::uint8_t>(live_mines - 1))
                    .state;
    }
    EXPECT_EQ(state.arm.items_ready, capacity - live_mines + 1);
}

// ---------------------------------------------------------------------------
// PLAN-melee-slot: stepWorld's own resolveMeleeHits call -- damage, the
// melee_swings event, and the existing death path all flow through the same
// step() -> stepWorld() path the app uses.
// ---------------------------------------------------------------------------

TEST(StepWorldMeleeTest, OneAgentSwingingFacingAnotherDamagesItAndEmitsOneOfEachEvent) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState attacker = freshAgent();
    attacker.agent_id = 1;
    attacker.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerState target = freshAgent();
    target.agent_id = 2;
    target.body.position = Vec3Point<ExactLength>{1500 * mm, 0 * mm, 0 * mm};
    world.agents = {attacker, target};

    PlayerInputState attacker_input;
    attacker_input.intents.melee_pressed = true;  // view_yaw defaults to 0 -- +x, toward the target
    WorldInput input_msg;
    input_msg.agent_inputs = {attacker_input, PlayerInputState{}};

    WorldStepEvents events;
    WorldState const next = stepWorld(world, input_msg, map, nullptr, &events);

    ASSERT_EQ(next.agents.size(), 2u);
    std::int32_t target_armor_after = -1;
    for (PlayerState const& a : next.agents) {
        if (a.agent_id == 2) target_armor_after = a.vitals.armor;
    }
    EXPECT_LT(target_armor_after, 500);
    EXPECT_EQ(events.damage.size(), 1u);
    EXPECT_EQ(events.melee_swings.size(), 1u);
}

TEST(StepWorldMeleeTest, LightTargetAtExactlyTheSwingsDamageDies) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState attacker = freshAgent();
    attacker.agent_id = 1;
    attacker.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerState target = freshAgent();
    target.agent_id = 2;
    target.body.position = Vec3Point<ExactLength>{1500 * mm, 0 * mm, 0 * mm};
    target.vitals.armor =
        meleePushDamage(meleeOf(weapon::WeaponType::k_melee));  // exactly lethal for this one hit
    world.agents = {attacker, target};

    PlayerInputState attacker_input;
    attacker_input.intents.melee_pressed = true;
    WorldInput input_msg;
    input_msg.agent_inputs = {attacker_input, PlayerInputState{}};

    WorldStepEvents events;
    WorldState const next = stepWorld(world, input_msg, map, nullptr, &events);

    bool target_still_present = false;
    for (PlayerState const& a : next.agents) {
        if (a.agent_id == 2) target_still_present = true;
    }
    EXPECT_FALSE(target_still_present) << "a target at exactly the swing's damage must die";

    ASSERT_EQ(events.deaths.size(), 1u);
    EXPECT_EQ(events.deaths.front().killer, 1u);
    EXPECT_EQ(events.deaths.front().victim, 2u);
}

// ---------------------------------------------------------------------------
// PLAN-deployables: stepWorld's own deployable integration -- solids (block/
// stand), direct-hit damage/destroy events, shield regen, and the
// friendly-fire rule (with no owner self-exemption).
// ---------------------------------------------------------------------------

namespace {

DeployableState makeTestDeployable(std::uint64_t id, double cx, double cy, double cz, double hx,
                                   double hy, double hz) {
    DeployableState d;
    d.id = id;
    d.center =
        Vec3Point<ExactLength>{static_cast<Millimeters>(cx) * mm, static_cast<Millimeters>(cy) * mm,
                               static_cast<Millimeters>(cz) * mm};
    d.half_extents =
        Vec3<ExactLength>{static_cast<Millimeters>(hx) * mm, static_cast<Millimeters>(hy) * mm,
                          static_cast<Millimeters>(hz) * mm};
    d.hitpoints = 100;
    d.hitpoints_max = 100;
    return d;
}

// A chaingun round, spawned right at the edge of the given deployable's near
// (-x) face, guaranteed to cross into it in one tick.
ProjectileState makeChainguRoundInto(DeployableState const& target, std::uint64_t owner) {
    double const near_face_mm =
        toMillimeters(target.center.x) - toMillimeters(target.half_extents.x);
    ProjectileState round;
    round.weapon = weapon::WeaponType::k_chaingun_s;
    round.owner = owner;
    round.position = Vec3Point<ExactLength>{static_cast<Millimeters>(near_face_mm - 100.0) * mm,
                                            target.center.y, target.center.z};
    round.prev_position = round.position;
    round.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    return round;
}

}  // namespace

TEST(StepWorldDeployablesTest, WalkingAgentIsStoppedByADeployableBox) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    world.deployables = {makeTestDeployable(1, 5000, 0, 1000, 1000, 1000, 1000)};  // -x face x=4000
    world.agents = {freshAgent()};

    PlayerInputState move_right;
    move_right.controls.move_right = true;
    WorldInput input_msg;
    input_msg.agent_inputs = {move_right};
    for (int t = 0; t < 300; ++t) world = stepWorld(world, input_msg, map);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_LT(toMillimeters(world.agents[0].body.position.x), 4000);
    EXPECT_GT(toMillimeters(world.agents[0].body.position.x), 3000);  // did move up against it
}

TEST(StepWorldDeployablesTest, AnAgentFallingOntoADeployableStandsOnItsTop) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    world.deployables = {makeTestDeployable(1, 0, 0, 500, 1000, 1000, 500)};  // top at z=1000
    PlayerState agent = freshAgent();
    agent.body.position.z = 1400 * mm;  // a hair above the top
    agent.body.prev_position = agent.body.position;
    world.agents = {agent};

    WorldInput const idle;  // no input: just falls onto it and settles
    for (int t = 0; t < 150; ++t) world = stepWorld(world, idle, map);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_TRUE(world.agents[0].body.grounded);
    EXPECT_NEAR(toMillimeters(world.agents[0].body.position.z), 1000, 50);
}

TEST(StepWorldDeployablesTest, ChaingunRoundDestroysAOneHpZeroShieldDeployableInOneTick) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    DeployableState d = makeTestDeployable(5, 3000, 0, 1000, 500, 2000, 2000);
    d.hitpoints = 1;
    d.hitpoints_max = 1;
    world.deployables = {d};
    world.projectiles = {makeChainguRoundInto(d, /*owner=*/99)};

    WorldStepEvents events;
    WorldState next = stepWorld(world, WorldInput{}, map, nullptr, &events);

    ASSERT_EQ(events.deployable_damage.size(), 1u);
    EXPECT_EQ(events.deployable_damage.front().deployable_id, 5u);
    EXPECT_GT(events.deployable_damage.front().amount, 0);
    ASSERT_EQ(events.deployable_destroyed.size(), 1u);
    EXPECT_EQ(events.deployable_destroyed.front().deployable_id, 5u);
    EXPECT_TRUE(next.deployables.empty());

    // The round is flagged should_despawn the instant it hits -- exactly the
    // same signal a plain structure hit sets -- but stepWorld only prunes an
    // already-should_despawn projectile from the vector on the FOLLOWING
    // tick (true for a plain map structure too, not a deployables-specific
    // lag).
    ASSERT_EQ(next.projectiles.size(), 1u);
    EXPECT_TRUE(next.projectiles.front().should_despawn)
        << "the round should despawn just like on a structure";
    next = stepWorld(next, WorldInput{}, map);
    EXPECT_TRUE(next.projectiles.empty()) << "a should_despawn round is pruned by the next tick";
}

TEST(StepWorldDeployablesTest, UndamagedShieldRegeneratesToMaxThenStops) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    DeployableState d = makeTestDeployable(1, 50'000, 0, 1000, 500, 500, 500);  // far, untouched
    d.shield = 0;
    d.shield_max = 500;
    world.deployables = {d};

    for (int t = 0; t < 2000; ++t) world = stepWorld(world, WorldInput{}, map);

    ASSERT_EQ(world.deployables.size(), 1u);
    EXPECT_EQ(world.deployables[0].shield, 500);
}

TEST(StepWorldDeployablesTest, ZeroShieldMaxNeverGainsAShield) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    DeployableState d = makeTestDeployable(1, 50'000, 0, 1000, 500, 500, 500);
    d.shield = 0;
    d.shield_max = 0;
    world.deployables = {d};

    for (int t = 0; t < 500; ++t) world = stepWorld(world, WorldInput{}, map);

    ASSERT_EQ(world.deployables.size(), 1u);
    EXPECT_EQ(world.deployables[0].shield, 0);
}

TEST(StepWorldDeployablesTest, DamageClosesTheShieldRegenGateForTheFullDelay) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    DeployableState d = makeTestDeployable(5, 3000, 0, 1000, 500, 2000, 2000);
    d.hitpoints = 1000;
    d.hitpoints_max = 1000;
    d.shield = 500;
    d.shield_max = 500;
    world.deployables = {d};
    world.projectiles = {makeChainguRoundInto(d, /*owner=*/99)};

    world = stepWorld(world, WorldInput{}, map);  // the hit tick
    ASSERT_EQ(world.deployables.size(), 1u);
    std::int32_t const shield_right_after_hit = world.deployables[0].shield;
    ASSERT_LT(shield_right_after_hit, 500) << "test setup: the round must have actually hit";

    std::int64_t const gate_ticks = toNanos(k_shield_regen_delay) / k_physics_tick_ns;
    WorldInput const idle;
    for (std::int64_t t = 0; t < gate_ticks - 1; ++t) world = stepWorld(world, idle, map);
    EXPECT_EQ(world.deployables[0].shield, shield_right_after_hit)
        << "shield moved before the regen gate elapsed";
}

// The friendly-fire rule, and the deployable-target overload's explicit LACK
// of a self-exemption: a same-team hit is suppressed with friendly fire off
// EVEN WHEN the shooter is the deployable's own owner (contrast the
// agent-target rule, where self-damage always lands regardless of team/FF).
TEST(StepWorldDeployablesTest, FriendlyFireRuleAppliesWithNoOwnerSelfExemption) {
    GameMap const map = makeFlatTestMap();
    auto const hitpoints_after_one_shot = [&](std::uint8_t owner_team, std::uint8_t deployable_team,
                                              bool friendly_fire) {
        WorldState world;
        world.friendly_fire = friendly_fire;
        PlayerState owner = freshAgent();
        owner.agent_id = 1;
        owner.team_id = owner_team;
        owner.body.position =
            Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far, uninvolved
        owner.body.prev_position = owner.body.position;
        world.agents = {owner};

        DeployableState d = makeTestDeployable(5, 3000, 0, 1000, 500, 2000, 2000);
        d.owner = owner.agent_id;
        d.team_id = deployable_team;
        world.deployables = {d};
        // The shot is the OWNER's own.
        world.projectiles = {makeChainguRoundInto(d, /*owner=*/owner.agent_id)};

        WorldState const next = stepWorld(world, WorldInput{}, map);
        return next.deployables.empty() ? 0 : next.deployables.front().hitpoints;
    };

    EXPECT_EQ(hitpoints_after_one_shot(1, 1, /*friendly_fire=*/false), 100)
        << "same team, FF off: suppressed even for the owner's own placed deployable";
    EXPECT_LT(hitpoints_after_one_shot(1, 1, /*friendly_fire=*/true), 100);
    EXPECT_LT(hitpoints_after_one_shot(1, 0, /*friendly_fire=*/false),
              100);  // team 0: always lands
    EXPECT_LT(hitpoints_after_one_shot(1, 2, /*friendly_fire=*/false), 100);  // different teams
}

// A mine driven to 0 hitpoints by ordinary direct-hit damage (a chaingun round, exactly like the
// plain-box case above) explodes with the grenade yield: an ExplosionEvent flagged with the
// deployable id space, splash damage on a nearby agent, and the mine itself pruned -- all within
// the SAME tick the round lands.
TEST(StepWorldDeployablesTest, MineDrivenToZeroHitpointsExplodesDamagesNearbyAgentsAndIsPruned) {
    GameMap const map = makeFlatTestMap();
    WorldState world;

    DeployableState mine;
    mine.id = 7;
    mine.kind = DeployableKind::k_mine;
    mine.center = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1000 * mm};
    mine.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine.hitpoints = k_mine_hitpoints;
    mine.hitpoints_max = k_mine_hitpoints;
    world.deployables = {mine};
    world.projectiles = {makeChainguRoundInto(mine, /*owner=*/42)};

    // Off the round's own flight line (which runs along y = mine.center.y), so any damage it takes
    // can only be the mine's splash, never a direct hit from the round itself.
    PlayerState nearby = freshAgent();
    nearby.agent_id = 1;
    nearby.body.position = Vec3Point<ExactLength>{3000 * mm, 2000 * mm, 0 * mm};
    nearby.body.prev_position = nearby.body.position;
    world.agents = {nearby};

    WorldStepEvents events;
    WorldState const next = stepWorld(world, WorldInput{}, map, nullptr, &events);

    ASSERT_EQ(events.explosions.size(), 1u);
    EXPECT_EQ(weapon::projectile(events.explosions.front().weapon), weapon::ProjectileType::k_mine);
    EXPECT_EQ(events.explosions.front().projectile_id, deployableProjectileId(mine.id, 0));

    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_LT(next.agents[0].vitals.shield + next.agents[0].vitals.armor,
              nearby.vitals.shield + nearby.vitals.armor)
        << "the nearby agent must take splash damage from the mine's blast";

    EXPECT_TRUE(next.deployables.empty()) << "the mine must be pruned the same tick it explodes";
}

// PLAN-night5-mines-neutral test contract: "a teammate's ... shot ... destroys a mine" -- a mine
// has no team of its own (DeployableState::team_id is always 0 for k_mine, regardless of its
// placer's own team), so a direct hit from a fellow team member destroys it exactly like an
// enemy's, even with friendly fire off.
TEST(StepWorldDeployablesTest, TeammatesChaingunRoundDestroysATeammatesMineWithFriendlyFireOff) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    world.friendly_fire = false;

    DeployableState mine;
    mine.id = 7;
    mine.kind = DeployableKind::k_mine;
    mine.owner = 1;
    mine.team_id = 0;  // PLAN-night5-mines-neutral: the only value placedDeployable ever gives it
    mine.center = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1000 * mm};
    mine.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine.hitpoints = k_mine_hitpoints;
    mine.hitpoints_max = k_mine_hitpoints;
    world.deployables = {mine};

    PlayerState teammate = freshAgent();
    teammate.agent_id = 2;
    teammate.team_id = 2;  // shares a team with the mine's own (absent) placer
    teammate.body.position =
        Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far, uninvolved
    teammate.body.prev_position = teammate.body.position;
    world.agents = {teammate};

    ProjectileState round = makeChainguRoundInto(mine, /*owner=*/teammate.agent_id);
    round.owner_team = teammate.team_id;
    world.projectiles = {round};

    WorldStepEvents events;
    WorldState const next = stepWorld(world, WorldInput{}, map, nullptr, &events);

    ASSERT_EQ(events.deployable_damage.size(), 1u);
    EXPECT_EQ(events.deployable_damage.front().deployable_id, mine.id);
    EXPECT_TRUE(next.deployables.empty())
        << "a mine has no team to shield it from a teammate's own shot";
}

// Same rule through the splash-damage path instead of a direct hit: a bolt_ex exploding after
// sticking to the ground near the mine (never touching it directly -- see the x offset below, well
// within the ex-tip bolt's own 3000mm blast radius per projectile_properties.hpp) still destroys it
// via its blast, fired by a fellow team member, with friendly fire off.
TEST(StepWorldDeployablesTest, TeammatesBlastDestroysATeammatesMineWithFriendlyFireOff) {
    GameMap const map = makeFlatTestMap();
    ASSERT_TRUE(yieldPropertiesForWeapon(weapon::WeaponType::k_impaler_ex_s).has_explosion);
    WorldState world;
    world.friendly_fire = false;

    DeployableState mine;
    mine.id = 7;
    mine.kind = DeployableKind::k_mine;
    mine.owner = 1;
    mine.team_id = 0;
    // Off the bolt's own straight-down flight line (x=y=0), so any damage it takes is splash,
    // never a direct hit from the bolt itself.
    mine.center = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 50 * mm};
    mine.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine.hitpoints = k_mine_hitpoints;
    mine.hitpoints_max = k_mine_hitpoints;
    world.deployables = {mine};

    PlayerState teammate = freshAgent();
    teammate.agent_id = 2;
    teammate.team_id = 2;
    teammate.body.position = Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};
    teammate.body.prev_position = teammate.body.position;
    world.agents = {teammate};

    ProjectileState blast;
    blast.weapon = weapon::WeaponType::k_impaler_ex_s;
    blast.owner = teammate.agent_id;
    blast.owner_team = teammate.team_id;
    blast.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    blast.prev_position = blast.position;
    blast.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};
    world.projectiles = {blast};

    WorldStepEvents events;
    WorldState next = world;
    std::int64_t const fuse_ticks =
        extension<weapon::Fuse>(blast.weapon)->fuse_after_impact.numerical_value_in(ns) /
        k_physics_tick_ns;
    for (std::int64_t t = 0; t <= fuse_ticks + 2 && events.explosions.empty(); ++t) {
        events = WorldStepEvents{};
        next = stepWorld(next, WorldInput{}, map, nullptr, &events);
    }

    // Two explosions land on the blast tick: the bolt_ex's own blast, and the mine's own
    // chain-reaction detonation once that blast drives it to 0 hitpoints (TwoMinesOneMeterApart-
    // ChainReactInTheSameTick below pins the same chain-reaction-within-a-tick behaviour).
    EXPECT_EQ(events.explosions.size(), 2u);
    ASSERT_EQ(events.deployable_damage.size(), 1u);
    EXPECT_EQ(events.deployable_damage.front().deployable_id, mine.id);
    EXPECT_TRUE(next.deployables.empty())
        << "a mine has no team to shield it from a teammate's own blast";
}

// Regression guard (test contract): PLAN-night5-mines-neutral only touches k_mine -- a
// k_protector_turret keeps the placer's own team and its friendly-fire protection, identical
// setup to the mine test above but for the deployable kind/team.
TEST(StepWorldDeployablesTest,
     SameTeamShotDoesNotDamageASameTeamProtectorTurretWithFriendlyFireOff) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    world.friendly_fire = false;

    DeployableState turret;
    turret.id = 9;
    turret.kind = DeployableKind::k_protector_turret;
    turret.owner = 1;
    turret.team_id = 2;
    turret.center = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1000 * mm};
    turret.half_extents = deployableHalfExtents(DeployableKind::k_protector_turret);
    turret.hitpoints = extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    turret.hitpoints_max = extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    world.deployables = {turret};

    PlayerState teammate = freshAgent();
    teammate.agent_id = 2;
    teammate.team_id = 2;  // same team as the turret
    teammate.body.position = Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};
    teammate.body.prev_position = teammate.body.position;
    world.agents = {teammate};

    ProjectileState round = makeChainguRoundInto(turret, /*owner=*/teammate.agent_id);
    round.owner_team = teammate.team_id;
    world.projectiles = {round};

    WorldState const next = stepWorld(world, WorldInput{}, map);

    ASSERT_EQ(next.deployables.size(), 1u);
    EXPECT_EQ(next.deployables[0].hitpoints, turret.hitpoints)
        << "a same-team shot with friendly fire off must not damage a team-owned turret";
}

// PLAN-night5-mines-neutral acceptance criterion: "a kill by a mine is still credited to its
// owner" -- the mine's OWN detonation still attributes the damage it deals to its placer, not to
// the outside shooter that destroyed the mine itself, and not to its own (now always 0) team_id.
TEST(StepWorldDeployablesTest, MinesSplashDamageIsCreditedToTheMinesOwnerNotItsDestroyer) {
    GameMap const map = makeFlatTestMap();
    WorldState world;

    DeployableState mine;
    mine.id = 7;
    mine.kind = DeployableKind::k_mine;
    mine.owner = 5;  // the mine's own placer
    mine.team_id = 0;
    mine.center = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1000 * mm};
    mine.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine.hitpoints = k_mine_hitpoints;
    mine.hitpoints_max = k_mine_hitpoints;
    world.deployables = {mine};
    // An outside shooter (not the mine's own owner) lands the hit that zeroes it.
    world.projectiles = {makeChainguRoundInto(mine, /*owner=*/42)};

    // Off the round's own flight line, so any damage it takes can only be the mine's own splash.
    PlayerState nearby = freshAgent();
    nearby.agent_id = 1;
    nearby.body.position = Vec3Point<ExactLength>{3000 * mm, 2000 * mm, 0 * mm};
    nearby.body.prev_position = nearby.body.position;
    world.agents = {nearby};

    WorldStepEvents events;
    WorldState const next = stepWorld(world, WorldInput{}, map, nullptr, &events);
    EXPECT_TRUE(next.deployables.empty());

    bool found_credited_splash = false;
    for (DamageEvent const& e : events.damage) {
        if (e.target_agent == nearby.agent_id && e.source == DamageSource::k_explosion) {
            EXPECT_EQ(e.source_owner, mine.owner)
                << "the mine's own blast must credit its placer (5), not the round's own owner "
                   "(42) that destroyed the mine, nor its team-less identity (0)";
            found_credited_splash = true;
        }
    }
    EXPECT_TRUE(found_credited_splash) << "test setup: the nearby agent must take a credited hit";
}

// \detail: "Chain reactions (a mine's blast zeroing another mine) resolve within the tick" -- one
// mine already at 0 hitpoints (as if just hit) sits 1m from a second, still-alive mine well within
// blast range; both must explode in the SAME stepWorld call, exactly once each.
TEST(StepWorldDeployablesTest, TwoMinesOneMeterApartChainReactInTheSameTick) {
    GameMap const map = makeFlatTestMap();
    WorldState world;

    DeployableState mine_a;
    mine_a.id = 1;
    mine_a.kind = DeployableKind::k_mine;
    mine_a.center = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1000 * mm};
    mine_a.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine_a.hitpoints = 0;  // already detonating this tick
    mine_a.hitpoints_max = k_mine_hitpoints;

    DeployableState mine_b;
    mine_b.id = 2;
    mine_b.kind = DeployableKind::k_mine;
    mine_b.center = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 1000 * mm};  // 1m away, well within R
    mine_b.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine_b.hitpoints = k_mine_hitpoints;  // still alive, but inside mine_a's blast
    mine_b.hitpoints_max = k_mine_hitpoints;

    world.deployables = {mine_a, mine_b};

    WorldStepEvents events;
    WorldState const next = stepWorld(world, WorldInput{}, map, nullptr, &events);

    EXPECT_TRUE(next.deployables.empty()) << "both mines must be pruned within the same tick";

    std::uint64_t const expected_a = deployableProjectileId(mine_a.id, 0);
    std::uint64_t const expected_b = deployableProjectileId(mine_b.id, 0);
    int count_a = 0;
    int count_b = 0;
    for (ExplosionEvent const& e : events.explosions) {
        if (e.projectile_id == expected_a) ++count_a;
        if (e.projectile_id == expected_b) ++count_b;
    }
    EXPECT_EQ(count_a, 1) << "mine_a must explode exactly once";
    EXPECT_EQ(count_b, 1) << "mine_b's chain-reaction explosion must fire exactly once";
    EXPECT_EQ(events.explosions.size(), 2u);
}

// PLAN-shock-payload-flag-drop: a mine's own blast payload (DeployableState::payload) switches its
// damage rule exactly like a thrown grenade's -- a k_shock mine's blast overcharges whoever it
// reaches, which an explosive/kinetic blast never does, distinguishing the two rules end to end
// through stepWorld.
TEST(StepWorldDeployablesTest, ShockMineBlastOverchargesTheNearbyAgentItDamages) {
    GameMap const map = makeFlatTestMap();
    WorldState world;

    DeployableState mine;
    mine.id = 9;
    mine.kind = DeployableKind::k_mine;
    mine.payload = weapon::PayloadType::k_shock;
    mine.center = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1000 * mm};
    mine.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine.hitpoints = k_mine_hitpoints;
    mine.hitpoints_max = k_mine_hitpoints;
    world.deployables = {mine};
    world.projectiles = {makeChainguRoundInto(mine, /*owner=*/42)};

    // Off the round's own flight line, so any damage it takes can only be the mine's splash.
    PlayerState nearby = freshAgent();
    nearby.agent_id = 1;
    nearby.vitals.energy = 1000;
    nearby.body.position = Vec3Point<ExactLength>{3000 * mm, 2000 * mm, 0 * mm};
    nearby.body.prev_position = nearby.body.position;
    world.agents = {nearby};

    WorldStepEvents events;
    WorldState const next = stepWorld(world, WorldInput{}, map, nullptr, &events);

    ASSERT_EQ(events.explosions.size(), 1u);
    ASSERT_EQ(next.agents.size(), 1u);
    EXPECT_LT(next.agents[0].vitals.shield + next.agents[0].vitals.armor,
              nearby.vitals.shield + nearby.vitals.armor)
        << "the nearby agent must take splash damage from the mine's blast";
    EXPECT_EQ(next.agents[0].vitals.overcharge_remaining_ns, k_overcharge_ns)
        << "a shock mine's blast must overcharge whoever it reaches -- an explosive/kinetic mine "
           "never does this";
}

// PLAN-mine-nearest-surface smoke test: through the SAME stepWorld() entry point the app uses --
// a fresh mine arms after its own delay, sets its alert once an agent closes to within the
// capture radius, and detonates on the tick the agent's own surface distance rises again
// (retreat-after-alert) -- never before (not while arming, not while still closing).
TEST(StepWorldDeployablesTest, MineArmsThenDetonatesOnTheRetreatTickAfterAlertingThroughStepWorld) {
    GameMap const map = makeFlatTestMap();
    WorldState world;

    double const heavy_center_z_mm =
        toMillimetersF64(suit::describe(suit::SuitType::k_heavy).height) * 0.5;
    DeployableState mine;
    mine.id = 1;
    mine.kind = DeployableKind::k_mine;
    mine.center =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, static_cast<Millimeters>(heavy_center_z_mm) * mm};
    mine.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine.hitpoints = k_mine_hitpoints;
    mine.hitpoints_max = k_mine_hitpoints;
    mine.mine_arm_remaining_ns = k_mine_arm_delay_ns;  // fresh and unarmed, like placedDeployable
    world.deployables = {mine};
    world.next_deployable_id = 2;

    PlayerState heavy = freshAgent();
    heavy.agent_id = 1;
    heavy.suit_type = suit::SuitType::k_heavy;
    heavy.body.position =
        Vec3Point<ExactLength>{30000 * mm, 0 * mm, 0 * mm};  // far outside any radius
    world.agents = {heavy};

    // Wait out the arm delay entirely through stepWorld -- the same tick loop the server runs.
    int const ticks_to_arm = static_cast<int>(toNanos(k_mine_arm_delay_ns) / k_physics_tick_ns) + 2;
    WorldStepEvents arming_events;
    for (int i = 0; i < ticks_to_arm; ++i) {
        world = stepWorld(world, WorldInput{}, map, nullptr, &arming_events);
    }
    ASSERT_EQ(world.deployables.size(), 1u);
    EXPECT_TRUE(world.deployables[0].mine_armed);
    EXPECT_FALSE(world.deployables[0].mine_alert) << "the agent is still far away";
    EXPECT_TRUE(arming_events.explosions.empty()) << "arming alone must never detonate the mine";

    // The capture radius stepMine's own doc gives (grenade blast radius * the arm fraction),
    // derived from the same tables the implementation reads rather than a pinned literal.
    double const heavy_radius_mm = toMillimetersF64(suit::describe(suit::SuitType::k_heavy).radius);
    double const capture_radius_mm =
        toMillimetersF64(
            yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_grenade))
                .explosion_radius_mm) *
        k_mine_arm_fraction_percent / 100.0;
    double const alert_ds_mm = capture_radius_mm * 0.5;
    ASSERT_GT(alert_ds_mm, toMillimetersF64(k_mine_radius_mm))
        << "the approach distance must land inside the capture radius but outside contact";

    // Walk the agent in to alert distance (a direct reposition rather than simulated movement --
    // this test's own concern is the mine's reaction to where the agent IS, not how it got there).
    world.agents[0].body.position.x = static_cast<Millimeters>(alert_ds_mm + heavy_radius_mm) * mm;
    WorldStepEvents approach_events;
    world = stepWorld(world, WorldInput{}, map, nullptr, &approach_events);
    ASSERT_EQ(world.deployables.size(), 1u) << "must not have detonated while still closing";
    EXPECT_TRUE(world.deployables[0].mine_alert);
    EXPECT_TRUE(approach_events.explosions.empty());

    // Pull back out, past the distance the mine just alerted at: retreat-after-alert must
    // detonate it on THIS tick.
    world.agents[0].body.position.x =
        static_cast<Millimeters>(alert_ds_mm + heavy_radius_mm + 2000.0) * mm;
    WorldStepEvents retreat_events;
    world = stepWorld(world, WorldInput{}, map, nullptr, &retreat_events);

    ASSERT_EQ(retreat_events.explosions.size(), 1u)
        << "the retreat tick must emit exactly one explosion event";
    EXPECT_EQ(retreat_events.explosions.front().projectile_id, deployableProjectileId(mine.id, 0));
    EXPECT_TRUE(world.deployables.empty()) << "the detonated mine must be pruned the same tick";
}

// ---------------------------------------------------------------------------
// PLAN-weapons-balance smoke test: a sticky grenade's payload through the
// SAME stepWorld() entry point runPhysicsThread drives every tick -- a
// {sticky, kinetic} grenade left to fuse near a Medium must deal HALF the
// damage and MORE knockback than the identical {sticky, explosive}
// fixture (each arm throwable's own weapon::Explosion row).
// ---------------------------------------------------------------------------

namespace {

struct StickyFuseResult {
    std::int32_t shield_lost = 0;
    double velocity_after_mm_s = 0.0;
};

StickyFuseResult runStickyGrenadeToFuse(GameMap const& map, weapon::PayloadType payload) {
    WorldState world;
    PlayerState owner = freshAgent();
    owner.agent_id = 1;
    owner.body.position = Vec3Point<ExactLength>{-5000 * mm, 0 * mm, 0 * mm};
    owner.body.prev_position = owner.body.position;
    PlayerState target = freshAgent();
    target.agent_id = 2;
    target.suit_type = suit::SuitType::k_medium;
    target.body.position = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};
    target.body.prev_position = target.body.position;
    world.agents = {owner, target};

    ProjectileState grenade;
    // A sticky chassis is thrown-only -- the arm throwable of this chassis and payload, whose own
    // table push the blast reads.
    grenade.weapon = weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky, payload);
    grenade.owner = owner.agent_id;
    grenade.spawn_timestamp = world.tick;
    grenade.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};  // about to hit the ground
    grenade.prev_position = grenade.position;
    grenade.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};
    world.projectiles = {grenade};

    WorldInput const input;  // no-op every tick -- the point is the fuse/explosion alone
    for (int t = 0; t < 400 && !world.projectiles.empty(); ++t) {
        world = stepWorld(world, input, map);
    }

    StickyFuseResult result;
    for (PlayerState const& a : world.agents) {
        if (a.agent_id != target.agent_id) continue;
        result.shield_lost = k_shield_max_hitpoints - a.vitals.shield;
        result.velocity_after_mm_s = speedMag(Vec3<Speed>{a.body.velocity});
    }
    return result;
}

TEST(SmokeTest, StickyGrenadeKineticPayloadHalvesDamageAndPushesHarderThanExplosive) {
    GameMap const map = makeFlatTestMap();

    StickyFuseResult const explosive =
        runStickyGrenadeToFuse(map, weapon::PayloadType::k_explosive);
    StickyFuseResult const kinetic = runStickyGrenadeToFuse(map, weapon::PayloadType::k_impulse);

    ASSERT_GT(explosive.shield_lost, 0) << "test setup: the explosive fixture must have exploded";
    EXPECT_EQ(kinetic.shield_lost, explosive.shield_lost / 2);

    ASSERT_GT(explosive.velocity_after_mm_s, 0.0)
        << "test setup: the explosive fixture must have knocked the target back";
    // The push comes from each weapon's own table row; only the ordering is the contract.
    EXPECT_GT(kinetic.velocity_after_mm_s, explosive.velocity_after_mm_s);
}

// ---------------------------------------------------------------------------
// PLAN-night1-launcher-kinetic Test contract (d): a FIRED kinetic round's blast push stays below a
// disc blast's -- checked through two full stepWorld() runs at the same blast location and the
// same target distance, never a constant.
// ---------------------------------------------------------------------------

namespace {

// Drops `kind` straight down (zero horizontal velocity throughout, so gravity/drag differences
// between kinds never move the detonation point sideways) from well above a flat floor onto
// (0, 0, ~0) -- the SAME blast location for every call. A stationary light suit sits at
// `target_x_mm` the whole time, clear of the round's own vertical fall path (the light suit's own
// 300mm radius, well under this test's 1500mm offset), so only the blast's SPLASH push is
// measured, never a direct hit. Every weapon it is called with detonates on its first contact
// (no bounce away first). Returns the target's own speed once the round has fully despawned.
double blastSpeedAtFixedDistance(GameMap const& map, weapon::WeaponType weapon,
                                 Millimeters target_x_mm) {
    WorldState world;
    PlayerState target = freshAgent();
    target.agent_id = 1;
    target.suit_type = suit::SuitType::k_light;
    target.body.position = Vec3Point<ExactLength>{target_x_mm * mm, 0 * mm, 0 * mm};
    target.body.prev_position = target.body.position;
    world.agents = {target};

    ProjectileState round;
    round.weapon = weapon;
    round.owner = 99;  // not the target, never in world.agents
    round.spawn_timestamp = world.tick;
    round.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    round.prev_position = round.position;
    round.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};
    world.projectiles = {round};

    WorldInput const input;
    for (int t = 0; t < 400 && !world.projectiles.empty(); ++t) {
        world = stepWorld(world, input, map);
    }

    return speedMag(Vec3<Speed>{world.agents[0].body.velocity});
}

}  // namespace

TEST(SmokeTest, FiredKineticGrenadeBlastPushIsBelowADiscBlastAtTheSameDistance) {
    GameMap const map = makeFlatTestMap();
    constexpr Millimeters k_target_x_mm = 1500;

    double const grenade_speed =
        blastSpeedAtFixedDistance(map, weapon::WeaponType::k_thumper, k_target_x_mm);
    double const disc_speed =
        blastSpeedAtFixedDistance(map, weapon::WeaponType::k_disc_launcher_s, k_target_x_mm);

    ASSERT_GT(disc_speed, 0.0) << "test setup: the disc blast must have pushed the target";
    EXPECT_GT(grenade_speed, 0.0) << "test setup: the fired kinetic round must still push some";
    EXPECT_LT(grenade_speed, disc_speed)
        << "a fired kinetic round's push must stay below a disc blast's own push at the same "
           "distance from the same blast location";
}

// ---------------------------------------------------------------------------
// PLAN-weapon-common-cleanup Test contract: the blast push comes from the source weapon's table
// row ("the source weapon's weapon::Explosion::peak_impulse"), and an
// ExplosionEvent carries the source weapon's payload. Relations only, never the percent values.
// ---------------------------------------------------------------------------

namespace {

struct BlastOutcome {
    double target_speed_mm_s = 0.0;
    double target_vx_mm_s = 0.0;
    std::int32_t target_hitpoints_lost = 0;
    std::vector<ExplosionEvent> explosions;
};

BlastOutcome readTarget(WorldState const& world, PlayerState const& before,
                        std::vector<ExplosionEvent> explosions) {
    BlastOutcome out;
    out.explosions = std::move(explosions);
    for (PlayerState const& a : world.agents) {
        if (a.agent_id != before.agent_id) continue;
        out.target_speed_mm_s = speedMag(Vec3<Speed>{a.body.velocity});
        out.target_vx_mm_s = toMillimetersF64(a.body.velocity.x * s);
        out.target_hitpoints_lost =
            (before.vitals.shield + before.vitals.armor) - (a.vitals.shield + a.vitals.armor);
    }
    return out;
}

// Drops the round `weapon` fires straight down onto (0, 0, ~0) of a flat floor; every weapon it is
// called with detonates on its first contact, so it detonates where it lands. A resting light suit
// waits at x = 1500 mm, clear of the fall line, so only the splash reaches it.
BlastOutcome dropRoundNextToRestingAgent(GameMap const& map, weapon::WeaponType w) {
    WorldState world;
    PlayerState target = freshAgent();
    target.agent_id = 1;
    target.suit_type = suit::SuitType::k_light;
    target.body.position = Vec3Point<ExactLength>{1500 * mm, 0 * mm, 0 * mm};
    target.body.prev_position = target.body.position;
    world.agents = {target};

    ProjectileState round;
    round.weapon = w;
    round.owner = 99;
    round.spawn_timestamp = world.tick;
    round.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2000 * mm};
    round.prev_position = round.position;
    round.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};
    world.projectiles = {round};

    std::vector<ExplosionEvent> explosions;
    for (int t = 0; t < 400 && !world.projectiles.empty(); ++t) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        explosions.insert(explosions.end(), events.explosions.begin(), events.explosions.end());
    }
    return readTarget(world, target, std::move(explosions));
}

// A mine of `payload` shot by a chaingun round; a resting agent sits beside it, off the round's
// flight line, so only the mine's splash reaches it.
BlastOutcome shootMineNextToRestingAgent(GameMap const& map, weapon::PayloadType payload) {
    WorldState world;
    DeployableState mine;
    mine.id = 9;
    mine.kind = DeployableKind::k_mine;
    mine.payload = payload;
    mine.center = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1000 * mm};
    mine.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine.hitpoints = k_mine_hitpoints;
    mine.hitpoints_max = k_mine_hitpoints;
    world.deployables = {mine};
    world.projectiles = {makeChainguRoundInto(mine, /*owner=*/42)};

    PlayerState target = freshAgent();
    target.agent_id = 1;
    target.vitals.energy = 1000;
    target.body.position = Vec3Point<ExactLength>{3000 * mm, 2000 * mm, 0 * mm};
    target.body.prev_position = target.body.position;
    world.agents = {target};

    std::vector<ExplosionEvent> explosions;
    for (int t = 0; t < 20 && !world.deployables.empty(); ++t) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        explosions.insert(explosions.end(), events.explosions.begin(), events.explosions.end());
    }
    return readTarget(world, target, std::move(explosions));
}

}  // namespace

TEST(BlastPushFromWeaponTest, ArmGrenadeImpulsePushesMoreAndShockLessThanExplosive) {
    GameMap const map = makeFlatTestMap();
    auto const push = [&](weapon::PayloadType p) {
        weapon::WeaponType const w = weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact, p);
        EXPECT_NE(w, weapon::WeaponType::k_none);
        return dropRoundNextToRestingAgent(map, w).target_speed_mm_s;
    };
    double const explosive = push(weapon::PayloadType::k_explosive);
    double const impulse = push(weapon::PayloadType::k_impulse);
    double const shock = push(weapon::PayloadType::k_shock);

    ASSERT_GT(shock, 0.0) << "test setup: every blast must reach the target";
    EXPECT_GT(impulse, explosive);
    EXPECT_LT(shock, explosive);
}

TEST(BlastPushFromWeaponTest, MineImpulsePushesMoreAndShockLessThanExplosive) {
    GameMap const map = makeFlatTestMap();
    BlastOutcome const explosive =
        shootMineNextToRestingAgent(map, weapon::PayloadType::k_explosive);
    BlastOutcome const impulse = shootMineNextToRestingAgent(map, weapon::PayloadType::k_impulse);
    BlastOutcome const shock = shootMineNextToRestingAgent(map, weapon::PayloadType::k_shock);

    ASSERT_EQ(explosive.explosions.size(), 1u) << "test setup: the mine must detonate";
    ASSERT_GT(shock.target_speed_mm_s, 0.0) << "test setup: every blast must reach the target";
    EXPECT_GT(impulse.target_speed_mm_s, explosive.target_speed_mm_s);
    EXPECT_LT(shock.target_speed_mm_s, explosive.target_speed_mm_s);
}

TEST(ExplosionEventPayloadTest, EveryExplodingRoundReportsItsWeaponsPayload) {
    GameMap const map = makeFlatTestMap();
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_impaler_ex_s,
          weapon::WeaponType::k_grenade_impact_shock, weapon::WeaponType::k_grenade_impact_impulse,
          weapon::WeaponType::k_mortar}) {
        BlastOutcome const out = dropRoundNextToRestingAgent(map, w);
        ASSERT_EQ(out.explosions.size(), 1u) << weapon::name(w);
        EXPECT_EQ(out.explosions.front().weapon, w) << weapon::name(w);
    }
}

TEST(ExplosionEventPayloadTest, EveryMineReportsItsOwnPayload) {
    GameMap const map = makeFlatTestMap();
    for (weapon::PayloadType const p :
         {weapon::PayloadType::k_explosive, weapon::PayloadType::k_impulse,
          weapon::PayloadType::k_shock}) {
        BlastOutcome const out = shootMineNextToRestingAgent(map, p);
        ASSERT_EQ(out.explosions.size(), 1u);
        EXPECT_EQ(weapon::payload(out.explosions.front().weapon), p);
        EXPECT_EQ(out.explosions.front().weapon,
                  weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, p));
    }
}

TEST(ExplosionEventPayloadTest, MineWithAPayloadOutsideTheGrenadeSetBlastsAsTheExplosiveHoverMine) {
    GameMap const map = makeFlatTestMap();
    weapon::WeaponType const explosive_mine =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive);
    BlastOutcome const reference =
        shootMineNextToRestingAgent(map, weapon::PayloadType::k_explosive);
    for (weapon::PayloadType const p :
         {weapon::PayloadType::k_none, weapon::PayloadType::k_kinetic}) {
        BlastOutcome const out = shootMineNextToRestingAgent(map, p);
        ASSERT_EQ(out.explosions.size(), 1u) << static_cast<int>(p);
        EXPECT_EQ(out.explosions.front().weapon, explosive_mine);
        EXPECT_DOUBLE_EQ(out.target_speed_mm_s, reference.target_speed_mm_s);
    }
}

// Smoke: an impulse arm grenade thrown at a standing bot through stepWorld pushes it away from the
// blast and hurts it less than an explosive one thrown the same way.
namespace {

BlastOutcome throwArmGrenadeAtBot(GameMap const& map, weapon::PayloadType payload) {
    WorldState world;
    PlayerState thrower = freshAgent();
    thrower.agent_id = 1;
    thrower.suit_type = suit::SuitType::k_heavy;
    thrower.arm.weapon = weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact, payload);
    thrower.arm.items_ready = suit::describe(suit::SuitType::k_heavy).grenades;
    PlayerState bot = freshAgent();
    bot.agent_id = 2;
    bot.suit_type = suit::SuitType::k_medium;
    bot.body.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 0 * mm};
    bot.body.prev_position = bot.body.position;
    world.agents = {thrower, bot};

    PlayerInputState held;
    held.intents.throw_held = true;
    held.controls.aim_target = Vec3Point<ExactLength>{3500 * mm, 0 * mm, 0 * mm};
    WorldInput held_input;
    held_input.agent_inputs = {held, PlayerInputState{}};
    for (int i = 0; i < 60; ++i) world = stepWorld(world, held_input, map);

    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_input;
    released_input.agent_inputs = {released, PlayerInputState{}};
    std::vector<ExplosionEvent> explosions;
    bool thrown = false;
    for (int t = 0; t < 600 && (!thrown || !world.projectiles.empty()); ++t) {
        WorldStepEvents events;
        world = stepWorld(world, released_input, map, nullptr, &events);
        thrown = thrown || !world.projectiles.empty();
        explosions.insert(explosions.end(), events.explosions.begin(), events.explosions.end());
    }
    return readTarget(world, bot, std::move(explosions));
}

}  // namespace

TEST(SmokeTest, ThrownImpulseGrenadePushesTheBotAwayAndHurtsLessThanAnExplosiveOne) {
    GameMap const map = makeFlatTestMap();
    BlastOutcome const impulse = throwArmGrenadeAtBot(map, weapon::PayloadType::k_impulse);
    BlastOutcome const explosive = throwArmGrenadeAtBot(map, weapon::PayloadType::k_explosive);

    ASSERT_EQ(impulse.explosions.size(), 1u) << "test setup: the thrown grenade must explode";
    ASSERT_EQ(explosive.explosions.size(), 1u) << "test setup: the thrown grenade must explode";
    EXPECT_GT(impulse.target_vx_mm_s, 0.0) << "the bot must move away from the blast (+x)";
    ASSERT_GT(explosive.target_hitpoints_lost, 0) << "test setup: the blast must reach the bot";
    EXPECT_LT(impulse.target_hitpoints_lost, explosive.target_hitpoints_lost);
}

// ---------------------------------------------------------------------------
// PLAN-arm-alternatives: the arm slot as a sixth weapon slot (the railgun) and
// as the grappling hook -- step()'s own doc deltas (physics_world.hpp).
// ---------------------------------------------------------------------------

namespace {

PlayerState makeRailgunnerAtOrigin() {
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_weapon;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    return state;
}

PlayerInputState railgunAimInput() {
    PlayerInputState in;
    in.controls.aim_target = Vec3Point<ExactLength>{10'000 * mm, 0 * mm, 0 * mm};
    return in;
}

PlayerState makeGrapplerAtOrigin() {
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_grapple;
    return state;
}

}  // namespace

TEST(ArmWeaponSlotTest, DesiredSlotFiveEquipsTheArmSlotAndStartsTheSwapAnimation) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeRailgunnerAtOrigin();
    ASSERT_EQ(state.slots.current, 0);

    PlayerInputState input = railgunAimInput();
    input.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
    state = step(state, input, k_step_now, map).state;

    EXPECT_EQ(state.slots.current, static_cast<std::uint8_t>(InventorySlot::k_arm));
    ASSERT_TRUE(state.slots.switched_at.has_value());
    EXPECT_EQ(*state.slots.switched_at, k_step_now);
}

TEST(ArmWeaponSlotTest, FiringWithThreeShotsReadyConsumesOneAndSetsTheRailgunsOwnCooldown) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeRailgunnerAtOrigin();
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    ASSERT_EQ(state.arm.items_ready, 3);  // PlayerState's own default pouch

    PlayerInputState input = railgunAimInput();
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;
    AgentStep const state_step = step(state, input, k_step_now, map);
    state = state_step.state;

    EXPECT_TRUE(state_step.output.fire_requested);
    EXPECT_EQ(state_step.output.fired_weapon, weapon::WeaponType::k_railgun);
    EXPECT_EQ(state.arm.items_ready, 2);
    EXPECT_EQ(state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::describe(weapon::WeaponType::k_railgun).cooldown);
}

TEST(ArmWeaponSlotTest, FiringWithAnEmptyPouchNeverFires) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeRailgunnerAtOrigin();
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    state.arm.items_ready = 0;

    PlayerInputState input = railgunAimInput();
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;
    AgentStep const state_step = step(state, input, k_step_now, map);
    state = state_step.state;

    EXPECT_FALSE(state_step.output.fire_requested);
    EXPECT_EQ(state.arm.items_ready, 0);
}

// armUsesThrowKey(k_weapon) is false, so `throw_held` never drives stepArm at all while the arm is
// a weapon slot -- arm.charge_ns must stay exactly 0 no matter how long the (would-be throw) key
// is held.
TEST(ArmWeaponSlotTest, ThrowHeldNeverChargesTheArmWhileItIsAWeaponSlot) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeRailgunnerAtOrigin();
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);

    PlayerInputState input = railgunAimInput();
    input.intents.select_slot = state.slots.current;
    input.intents.throw_held = true;
    AgentStepOutput last_output;
    for (int t = 0; t < 60; ++t) {
        AgentStep const stepped = step(state, input, k_step_now, map);
        state = stepped.state;
        last_output = stepped.output;
        ASSERT_EQ(state.arm.charge_ns, 0 * ns) << "tick " << t;
    }
    EXPECT_FALSE(last_output.throw_released);
}

TEST(ArmWeaponSlotTest, RefillGrantsOneRailgunPouchShotAfterKRailgunReloadNs) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeRailgunnerAtOrigin();
    state.arm.items_ready = 2;  // one shot missing out of Light's own 3

    PlayerInputState const idle;  // the pouch refill rule runs regardless of the equipped slot
    std::int64_t const ticks_per_reload =
        k_railgun_reload_ns.numerical_value_in(ns) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < ticks_per_reload + 4; ++t) {
        state = step(state, idle, k_step_now, map).state;
    }

    EXPECT_EQ(state.arm.items_ready, 3);
}

// Release after a single held tick: armSpinupNs(k_grapple) is 0, so the very next tick (already
// past "spin-up") launches on release -- consumes the pouch and sets the grapple's own 1.5s
// cooldown (armFireCooldownNs(k_grapple)), never the grenade/protector arm-throw cooldown.
TEST(ArmGrappleTest, ReleaseAfterOneHeldTickLaunchesConsumesThePouchAndSetsTheGrappleCooldown) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeGrapplerAtOrigin();
    ASSERT_EQ(state.arm.items_ready, 3);

    PlayerInputState held = armInput();  // aim_target 10m ahead (StepArm section's own helper)
    held.intents.throw_held = true;
    AgentStep const state_step = step(state, held, k_step_now, map);
    state = state_step.state;
    EXPECT_FALSE(state_step.output.grapple_launched) << "still held -- must not launch yet";

    PlayerInputState released = held;
    released.intents.throw_held = false;
    AgentStep const state_step_2 = step(state, released, k_step_now, map);
    state = state_step_2.state;

    EXPECT_TRUE(state_step_2.output.grapple_launched);
    EXPECT_EQ(state.arm.items_ready, 2);
    EXPECT_EQ(state.arm.cooldown_remaining,
              weapon::describe(weapon::WeaponType::k_grapple).cooldown);
}

TEST(ArmGrappleTest, HoldingFiftyTicksNeverLaunchesUntilRelease) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeGrapplerAtOrigin();

    PlayerInputState held = armInput();
    held.intents.throw_held = true;
    for (int t = 0; t < 50; ++t) {
        AgentStep const state_step = step(state, held, k_step_now, map);
        state = state_step.state;
        ASSERT_FALSE(state_step.output.grapple_launched) << "tick " << t;
    }

    PlayerInputState released = held;
    released.intents.throw_held = false;
    AgentStep const state_step_2 = step(state, released, k_step_now, map);
    state = state_step_2.state;
    EXPECT_TRUE(state_step_2.output.grapple_launched);
}

TEST(ArmGrappleTest, GrappleRemainingDecaysToZeroAndNeverBelow) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeGrapplerAtOrigin();
    state.grapple.remaining_ns = weapon::describe(weapon::WeaponType::k_grapple).lifetime;

    PlayerInputState const idle;  // never touches the arm
    std::int64_t const ticks_to_expire =
        weapon::describe(weapon::WeaponType::k_grapple).lifetime.numerical_value_in(ns) /
        k_physics_tick_ns;
    for (std::int64_t t = 0; t < ticks_to_expire; ++t) {
        ASSERT_GE(state.grapple.remaining_ns, 0 * ns) << "tick " << t;
        state = step(state, idle, k_step_now, map).state;
    }
    EXPECT_EQ(state.grapple.remaining_ns, 0 * ns);

    state = step(state, idle, k_step_now, map).state;  // one more tick past expiry
    EXPECT_EQ(state.grapple.remaining_ns, 0 * ns) << "must floor at 0, never negative";
}

TEST(ArmGrappleTest, RefillGrantsOneGrapplePouchShotAfterKGrappleReloadNs) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeGrapplerAtOrigin();
    state.arm.items_ready = 2;

    PlayerInputState const idle;
    std::int64_t const ticks_per_reload = extension<weapon::Grapple>(weapon::WeaponType::k_grapple)
                                              ->pouch_reload.numerical_value_in(ns) /
                                          k_physics_tick_ns;
    for (std::int64_t t = 0; t < ticks_per_reload + 4; ++t) {
        state = step(state, idle, k_step_now, map).state;
    }

    EXPECT_EQ(state.arm.items_ready, 3);
}

// stepWorld level: a grapple cast's own line duration (independent of hit/miss) and a railgun
// fire's own event/muzzle/speed.
TEST(StepWorldGrappleTest, ReleaseTickSetsGrappleRemainingToTheDocumentedLineDuration) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = makeGrapplerAtOrigin();
    agent.agent_id = 5;
    world.agents = {agent};

    PlayerInputState held = armInput();
    // Straight up (matching StepWorldGrappleSmokeTest's own MissIntoOpenAirLeaves... fixture):
    // armInput()'s own default aim_target sits at ground level, which PLAN-grapple-rope's
    // ground-outcome check now legitimately stops on (a k_ground cast, its own
    // Grapple::retract timer) -- this test is
    // about the k_miss/k_flying_off duration, so it aims somewhere the flat floor can never
    // intercept.
    held.controls.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 40'000 * mm};
    held.intents.throw_held = true;
    WorldInput held_msg;
    held_msg.agent_inputs = {held};
    world = stepWorld(world, held_msg, map);
    ASSERT_EQ(world.agents.front().grapple.remaining_ns, 0 * ns)
        << "test setup: still held, must not have cast yet";

    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_msg;
    released_msg.agent_inputs = {released};
    world = stepWorld(world, released_msg, map);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents.front().grapple.remaining_ns,
              weapon::describe(weapon::WeaponType::k_grapple).lifetime);
}

// ---------------------------------------------------------------------------
// PLAN-grapple-physics: step()'s cut rule -- a throw_held tick while attached
// (prev.arm.item == k_grapple, prev.grapple.target != k_none) cuts the cord
// instead of charging a new cast.
// ---------------------------------------------------------------------------

namespace {

PlayerState makeAttachedGrapplerAtOrigin() {
    PlayerState state = makeGrapplerAtOrigin();
    state.grapple.target = GrappleTargetKind::k_world;
    state.grapple.target_id = 0;
    state.grapple.rest_length_mm = 5000;
    state.grapple.anchor = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 0 * mm};
    return state;
}

}  // namespace

TEST(StepGrappleCutTest, ThrowHeldWhileAttachedCutsTheCordAndSetsTheGrappleCooldown) {
    GameMap const map = makeFlatTestMap();
    PlayerState const prev = makeAttachedGrapplerAtOrigin();
    ASSERT_EQ(prev.arm.items_ready, 3);

    PlayerInputState input;
    input.intents.throw_held = true;
    AgentStep const next_step = step(prev, input, k_step_now, map);
    PlayerState const next = next_step.state;

    EXPECT_EQ(next.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(next.grapple.target_id, 0u);
    EXPECT_EQ(next.grapple.rest_length_mm, 0);
    EXPECT_EQ(next.grapple.remaining_ns, 0 * ns);
    EXPECT_EQ(next.arm.charge_ns, 0 * ns);
    EXPECT_GE(next.arm.cooldown_remaining,
              weapon::describe(weapon::WeaponType::k_grapple).cooldown);
    EXPECT_EQ(next.arm.items_ready, prev.arm.items_ready) << "the cut spends no shot";
    EXPECT_FALSE(next_step.output.grapple_launched);
}

// The cut tick's own held press never commits a new cast, even holding well past it: the cooldown
// the cut itself set (>= weapon::describe(weapon::WeaponType::k_grapple).cooldown, 1.5s) still
// blocks a same-press recast a few ticks later.
TEST(StepGrappleCutTest, HoldingPastTheCutNeverCommitsANewCastWhileTheCooldownBlocksIt) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeAttachedGrapplerAtOrigin();

    PlayerInputState input = armInput();
    input.intents.throw_held = true;
    state = step(state, input, k_step_now, map).state;  // the cut tick itself
    ASSERT_EQ(state.grapple.target, GrappleTargetKind::k_none) << "test setup: must have cut";

    for (int t = 0; t < 3; ++t) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        ASSERT_FALSE(state_step.output.grapple_launched) << "tick " << t;
    }
    input.intents.throw_held = false;
    AgentStep const state_step_2 = step(state, input, k_step_now, map);
    state = state_step_2.state;
    EXPECT_FALSE(state_step_2.output.grapple_launched)
        << "the cooldown the cut set must still block a same-press recast";
}

// The cut rule is gated on arm_item == k_grapple; a grenade arm carrying the same (inert) tether
// fields is untouched by a throw_held tick.
TEST(StepGrappleCutTest, AGrenadeArmWithTheSameTetherFieldsNeverCuts) {
    GameMap const map = makeFlatTestMap();
    PlayerState prev = makeAttachedGrapplerAtOrigin();
    prev.arm.item = ArmItem::k_grenade;

    PlayerInputState input;
    input.intents.throw_held = true;
    PlayerState const next = step(prev, input, k_step_now, map).state;

    EXPECT_EQ(next.grapple.target, GrappleTargetKind::k_world) << "fields must be carried, not cut";
    EXPECT_EQ(next.grapple.target_id, prev.grapple.target_id);
    EXPECT_EQ(next.grapple.rest_length_mm, prev.grapple.rest_length_mm);
}

TEST(StepGrappleCutTest, ThrowNotHeldCarriesEveryTetherFieldUnchanged) {
    GameMap const map = makeFlatTestMap();
    PlayerState const prev = makeAttachedGrapplerAtOrigin();

    PlayerInputState const input;  // throw_held defaults to false
    PlayerState const next = step(prev, input, k_step_now, map).state;

    EXPECT_EQ(next.grapple.target, prev.grapple.target);
    EXPECT_EQ(next.grapple.target_id, prev.grapple.target_id);
    EXPECT_EQ(next.grapple.rest_length_mm, prev.grapple.rest_length_mm);
}

// ---------------------------------------------------------------------------
// PLAN-overcharge-state: step()'s own arm gate -- isOvercharged(prev) (read at the START of the
// tick) makes the arm inert for the whole tick: no charge commit/progress, no throw/grapple
// request, an attached grapple is cut, an arm-slot weapon fire is refused without touching its
// cooldown (state.hpp's isOvercharged doc). Weapon slots 1-4/melee are unaffected (untested here --
// nothing in this gate reads current_slot for those).
// ---------------------------------------------------------------------------

// Test contract (b): "grenade throw, mine, ... flag throw" all commit through the same
// arm.charge_ns/throw_released mechanism regardless of WHAT arm_item names (mine vs.
// grenade is a weapon::ImpactBehavior choice step() never inspects) -- so every throwable ArmItem
// is one data point of the identical step()-level rule.
TEST(StepArmOverchargeGateTest,
     HeldChargeNeverAdvancesOrRequestsAThrowWhileOverchargedForEveryThrowableArmItem) {
    GameMap const map = makeFlatTestMap();
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_flag}) {
        PlayerState state = freshAgent();
        state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        state.arm.item = item;
        state.arm.items_ready = 1;
        state.vitals.overcharge_remaining_ns = k_overcharge_ns;
        PlayerInputState in = armInput();
        in.intents.throw_held = true;

        for (int t = 0; t < 50; ++t) {
            AgentStep const state_step = step(state, in, k_step_now, map);
            state = state_step.state;
            EXPECT_EQ(state.arm.charge_ns, 0 * ns)
                << "item " << static_cast<int>(item) << " tick " << t;
            EXPECT_FALSE(state_step.output.throw_released)
                << "item " << static_cast<int>(item) << " tick " << t;
        }
    }
}

// The non-overcharged twin: the identical held press commits a charge right away.
TEST(StepArmOverchargeGateTest, TheSameHeldPressCommitsAChargeWithoutOvercharge) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_grenade;
    state.arm.items_ready = 1;
    PlayerInputState in = armInput();
    in.intents.throw_held = true;

    state = step(state, in, k_step_now, map).state;
    EXPECT_GT(state.arm.charge_ns, 0 * ns) << "test setup: an ordinary held press must commit";
}

// Design: "any charge in progress resets exactly as a cancelled charge does today" -- a charge
// already building when overcharge lands (e.g. a shock hit between ticks) is wiped outright, not
// merely frozen.
TEST(StepArmOverchargeGateTest, AChargeAlreadyInProgressIsCancelledTheTickOverchargeBegins) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_grenade;
    state.arm.items_ready = 1;
    PlayerInputState in = armInput();
    in.intents.throw_held = true;

    state = step(state, in, k_step_now, map).state;
    ASSERT_GT(state.arm.charge_ns, 0 * ns) << "test setup: a charge must actually be building";

    state.vitals.overcharge_remaining_ns =
        k_overcharge_ns;  // e.g. a shock hit landed between ticks
    AgentStep const state_step = step(state, in, k_step_now, map);
    state = state_step.state;

    EXPECT_EQ(state.arm.charge_ns, 0 * ns) << "an in-progress charge must be cancelled outright";
    EXPECT_FALSE(state_step.output.throw_released);
}

// isOvercharged's own doc, case (b): a charge already COMMITTED (and released) on an earlier,
// not-yet-overcharged tick, now mid-swing, has its own release suppressed too if overcharge lands
// before the swing's own end -- distinct from (a) above (a charge still building/waiting, which
// is cancelled outright): here the pouch cost was already paid at the commit and is never
// refunded, and the cooldown keeps counting down on its own schedule regardless.
TEST(
    StepArmOverchargeGateTest,
    ACommittedThrowsReleaseIsSuppressedByOverchargeThePouchNeverRefundedTheCooldownRunsOnSchedule) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    PlayerInputState input = armInput();
    input.intents.throw_held = true;

    std::int64_t const hold_ticks = armSpinupTicks() + 30;
    for (std::int64_t t = 0; t < hold_ticks; ++t) state = step(state, input, k_step_now, map).state;

    input.intents.throw_held = false;  // the commit tick: cooldown starts, the pouch is spent here
    state = step(state, input, k_step_now, map).state;
    ASSERT_EQ(state.arm.cooldown_remaining, weapon::describe(weapon::k_default_arm_throw).cooldown)
        << "test setup: must actually have committed";
    std::uint8_t const ready_after_commit = state.arm.items_ready;

    // Run the swing to exactly one tick short of its own natural end -- still mid-swing, never
    // overcharged, so none of these ticks would have released anyway (contrast the non-
    // overcharged twin, StepArmIntegrationTest.HoldingPastSpinupThenReleasingLaunchesOnlyOnRelease
    // above, where the identical sequence DOES release on this exact tick).
    std::int64_t const swing_ticks = armSwingTicksAfterCommit();
    for (std::int64_t t = 1; t < swing_ticks; ++t) {
        AgentStep const state_step = step(state, input, k_step_now, map);
        state = state_step.state;
        EXPECT_FALSE(state_step.output.throw_released) << "tick " << t;
    }

    // Overcharged right before the swing's own end -- e.g. a shock hit landed mid-swing.
    state.vitals.overcharge_remaining_ns = k_overcharge_ns;
    AgentStep const state_step_2 =
        step(state, input, k_step_now, map);  // the swing's own end -- would have released
    state = state_step_2.state;

    EXPECT_FALSE(state_step_2.output.throw_released)
        << "overcharge must suppress the release itself, not just a fresh commit";
    EXPECT_EQ(state.arm.items_ready, ready_after_commit)
        << "the pouch cost already paid at commit is never refunded";
    EXPECT_EQ(state.arm.cooldown_remaining, weapon::describe(weapon::k_default_arm_throw).cooldown -
                                                swing_ticks * k_physics_tick_ns * ns)
        << "the cooldown keeps decaying on schedule despite the missed release";
}

// The arm is usable again only once BOTH the cooldown and the overcharge have cleared -- with
// the cooldown already satisfied from the start, overcharge alone is what keeps a held press
// from committing, right up to (and including) its own last overcharged tick.
TEST(StepArmOverchargeGateTest, ArmIsUsableAgainOnlyOnceBothCooldownAndOverchargeHaveCleared) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_grenade;
    state.arm.items_ready = 1;
    state.arm.cooldown_remaining = 0 * ns;  // cooldown already clear from the start
    state.vitals.overcharge_remaining_ns = k_overcharge_ns;
    PlayerInputState in = armInput();
    in.intents.throw_held = true;

    std::int64_t const ticks_to_expiry = toNanos(k_overcharge_ns) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < ticks_to_expiry - 1; ++t) {
        state = step(state, in, k_step_now, map).state;
        ASSERT_EQ(state.arm.charge_ns, 0 * ns) << "tick " << t;
    }
    ASSERT_GT(state.vitals.overcharge_remaining_ns, 0 * ns)
        << "test setup: still overcharged one tick out";

    state =
        step(state, in, k_step_now, map).state;  // the last overcharged tick (prev still positive)
    EXPECT_EQ(state.vitals.overcharge_remaining_ns, 0 * ns);
    EXPECT_EQ(state.arm.charge_ns, 0 * ns)
        << "cooldown was never the blocker here (already 0) -- overcharge (read from prev) was";

    state = step(state, in, k_step_now, map).state;  // prev now reads not-overcharged
    EXPECT_GT(state.arm.charge_ns, 0 * ns)
        << "the held press commits the instant overcharge also clears";
}

// Test contract (c): the gate reads `prev`, so a tick that ITSELF triggers a dash (and so sets
// `out.vitals.overcharge_remaining_ns`) is not yet gated -- its own arm press still commits.
TEST(StepArmOverchargeGateTest, ArmActionOnTheSameTickADashTriggersIsNotYetGated) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_grenade;
    state.arm.items_ready = 1;
    PlayerInputState in = armInput();
    in.intents.throw_held = true;
    in.controls.jet_held = true;
    in.intents.dash_pressed = true;
    in.controls.move_right = true;

    PlayerState const next = step(state, in, k_step_now, map).state;

    ASSERT_EQ(next.vitals.overcharge_remaining_ns, dashOverchargeNs(suit::SuitType::k_light))
        << "test setup: the dash must overcharge this same tick";
    EXPECT_GT(next.arm.charge_ns, 0 * ns)
        << "the gate reads prev (not yet overcharged), so this tick's own press still commits";
}

// Test contract (c): blocked on the last overcharged tick (prev still positive at its start),
// allowed the very next tick (prev now reads zero).
TEST(StepArmOverchargeGateTest, ArmIsBlockedOnTheLastOverchargedTickAndAllowedTheTickAfter) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = freshAgent();
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_grenade;
    state.arm.items_ready = 1;
    state.vitals.overcharge_remaining_ns = k_overcharge_ns;
    PlayerInputState in = armInput();
    in.intents.throw_held = true;

    std::int64_t const ticks_to_expiry = toNanos(k_overcharge_ns) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < ticks_to_expiry - 1; ++t)
        state = step(state, in, k_step_now, map).state;
    ASSERT_GT(state.vitals.overcharge_remaining_ns, 0 * ns)
        << "test setup: still overcharged one tick out";

    state =
        step(state, in, k_step_now, map).state;  // the last overcharged tick (prev still positive)
    EXPECT_EQ(state.vitals.overcharge_remaining_ns, 0 * ns)
        << "test setup: this tick's own decay hits 0";
    EXPECT_EQ(state.arm.charge_ns, 0 * ns) << "the gate read prev, which was still overcharged";

    state = step(state, in, k_step_now, map).state;  // prev now reads not-overcharged
    EXPECT_GT(state.arm.charge_ns, 0 * ns) << "the arm must be free again once prev reads zero";
}

// Grapple cast: a tap (hold one tick, release the next) never requests a cast while overcharged.
TEST(StepArmOverchargeGateTest, GrappleCastNeverRequestedWhileOvercharged) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeGrapplerAtOrigin();
    state.vitals.overcharge_remaining_ns = k_overcharge_ns;
    PlayerInputState held = armInput();
    held.intents.throw_held = true;
    PlayerInputState released = held;
    released.intents.throw_held = false;

    state = step(state, held, k_step_now, map).state;
    AgentStep const state_step =
        step(state, released, k_step_now, map);  // an ordinary tap would cast here
    state = state_step.state;

    EXPECT_FALSE(state_step.output.grapple_launched);
    EXPECT_EQ(state.arm.items_ready, 3) << "no shot spent on a refused cast";
}

// The non-overcharged twin is ArmGrappleTest.ReleaseAfterOneHeldTickLaunchesConsumesThePouchAnd
// SetsTheGrappleCooldown above -- the identical hold-then-release DOES cast.

// Design: "an attached grapple is released" -- overcharge alone cuts an attached cord, with no
// throw_held press needed at all (unlike the ordinary cut rule, StepGrappleCutTest above).
TEST(StepArmOverchargeGateTest, AttachedGrappleIsCutTheTickItsOwnerIsOvercharged) {
    GameMap const map = makeFlatTestMap();
    PlayerState prev = makeAttachedGrapplerAtOrigin();
    prev.vitals.overcharge_remaining_ns = k_overcharge_ns;

    PlayerInputState const input;  // throw_held is false: not the ordinary cut path
    PlayerState const next = step(prev, input, k_step_now, map).state;

    EXPECT_EQ(next.grapple.target, GrappleTargetKind::k_none);
    EXPECT_EQ(next.grapple.remaining_ns, 0 * ns);
}

// Arm-slot (railgun) fire: refused like an empty-cooldown press -- no FireEvent-triggering flag,
// no shot spent, and the cooldown itself untouched (contrast ArmWeaponSlotTest.FiringWithThree
// ShotsReadyConsumesOneAndSetsTheRailgunsOwnCooldown, the non-overcharged twin).
TEST(StepArmOverchargeGateTest, ArmSlotFireIsRefusedWhileOverchargedWithoutTouchingItsCooldown) {
    GameMap const map = makeFlatTestMap();
    PlayerState state = makeRailgunnerAtOrigin();
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    state.vitals.overcharge_remaining_ns = k_overcharge_ns;
    ASSERT_EQ(state.arm.items_ready, 3);

    PlayerInputState input = railgunAimInput();
    input.intents.select_slot = state.slots.current;
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;
    AgentStep const state_step = step(state, input, k_step_now, map);
    state = state_step.state;

    EXPECT_FALSE(state_step.output.fire_requested);
    EXPECT_EQ(state.arm.items_ready, 3) << "no shot consumed";
    EXPECT_EQ(state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_arm)],
              0 * ns)
        << "refused like an empty-cooldown press: the cooldown itself is untouched";
}

// ---------------------------------------------------------------------------
// PLAN-grapple-physics: state.hpp's grappleCordVisible -- the single predicate
// both renderers gate the cord's draw on.
// ---------------------------------------------------------------------------

TEST(GrappleCordVisibleTest, AttachedIsVisibleEvenWithNoMissTimerLeft) {
    PlayerState state = freshAgent();
    state.grapple.target = GrappleTargetKind::k_world;
    state.grapple.remaining_ns = 0 * ns;
    EXPECT_TRUE(grappleCordVisible(state));
}

TEST(GrappleCordVisibleTest, UnattachedWithTimeLeftOnTheMissLineIsVisible) {
    PlayerState state = freshAgent();
    state.grapple.target = GrappleTargetKind::k_none;
    state.grapple.remaining_ns = weapon::describe(weapon::WeaponType::k_grapple).lifetime;
    EXPECT_TRUE(grappleCordVisible(state));
}

TEST(GrappleCordVisibleTest, UnattachedWithNoMissTimeLeftIsNotVisible) {
    PlayerState state = freshAgent();
    state.grapple.target = GrappleTargetKind::k_none;
    state.grapple.remaining_ns = 0 * ns;
    EXPECT_FALSE(grappleCordVisible(state));
}

TEST(StepWorldRailgunTest, FiringEmitsOneRailSlugFireEventFromAboveEyeHeightAtTheTablesOwnSpeed) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState agent = makeRailgunnerAtOrigin();
    agent.agent_id = 3;
    agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    world.agents = {agent};

    PlayerInputState input = railgunAimInput();
    input.intents.select_slot = agent.slots.current;
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;
    WorldInput input_msg;
    input_msg.agent_inputs = {input};

    WorldStepEvents events;
    world = stepWorld(world, input_msg, map, nullptr, &events);

    ASSERT_EQ(events.fires.size(), 1u);
    FireEvent const& fire = events.fires.front();
    EXPECT_EQ(weapon::projectile(fire.weapon), weapon::ProjectileType::k_rail_slug);
    EXPECT_EQ(fire.owner, agent.agent_id);

    double const speed_mm_s =
        magnitude(Vec3<double>{static_cast<double>(fire.velocity.x.numerical_value_in(mm / s)),
                               static_cast<double>(fire.velocity.y.numerical_value_in(mm / s)),
                               static_cast<double>(fire.velocity.z.numerical_value_in(mm / s))});
    EXPECT_NEAR(speed_mm_s, launchSpeedMmPerSecond(weapon::WeaponType::k_railgun), 1.0);

    // The right-shoulder mount sits ABOVE eye height (mirrors the shoulder mount's own "+up"
    // offset) -- unlike the hand mount, which sits below it -- so the muzzle the slug left from
    // must read higher than the firer's own eye.
    double const fire_z_mm = static_cast<double>(toMillimeters(fire.position.z));
    EXPECT_GT(fire_z_mm, eyeHeightMm(agent.suit_type).numerical_value_in(mm));
}

// Acceptance criteria: "a direct hit on a light removes ~= 250 hp (shield first)" -- decision 1's
// own finisher-tier figure, checked as a documented band [240, 265] rather than the exact number
// (which is itself derived from the row's hit_impulse, retunable).
TEST(StepWorldRailgunTest, ADirectHitOnALightTwentyMetersAwayDealsAFinisherTierDamage) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState shooter = makeRailgunnerAtOrigin();
    shooter.agent_id = 1;
    shooter.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);

    PlayerState target = freshAgent();
    target.agent_id = 2;
    target.suit_type = suit::SuitType::k_light;
    target.body.position = Vec3Point<ExactLength>{20'000 * mm, 0 * mm, 0 * mm};
    target.body.prev_position = target.body.position;
    world.agents = {shooter, target};

    PlayerInputState input;
    // Aim at chest height, not the target's own feet -- an aim_target exactly at ground level
    // would let the (re-derived, straight-line) shot graze the flat terrain just short of the
    // capsule instead of actually entering its body.
    input.controls.aim_target = Vec3Point<ExactLength>{20'000 * mm, 0 * mm, 900 * mm};
    input.intents.select_slot = shooter.slots.current;
    input.controls.fire_held = true;
    input.intents.fire_pressed = true;
    WorldInput input_msg;
    input_msg.agent_inputs = {input, PlayerInputState{}};

    WorldStepEvents events;
    world = stepWorld(world, input_msg, map, nullptr, &events);
    // At 5000 m/s the slug crosses 20m in well under one 10ms tick's worth of travel distance, so
    // the swept collision test should already catch it the very next tick or two.
    for (int t = 0; t < 4 && events.damage.empty(); ++t) {
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
    }

    ASSERT_FALSE(events.damage.empty()) << "the slug never registered a hit on the target";
    std::int32_t const amount = events.damage.front().amount;
    EXPECT_GE(amount, 240);
    EXPECT_LE(amount, 265);
}

// PLAN-projectile-weapon-identity smoke: agent A (arm: sticky shock grenade) throws at the ground
// next to agent B through stepWorld; the projectile reads as that throwable on every tick of its
// flight, sticks before it detonates, the detonation's one ExplosionEvent names that throwable,
// and B is overcharged afterwards.
TEST(ProjectileWeaponIdentitySmokeTest, StickyShockGrenadeSticksDetonatesAndOverchargesItsTarget) {
    GameMap const map = makeFlatTestMap();
    weapon::WeaponType const sticky_shock =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky, weapon::PayloadType::k_shock);
    ASSERT_NE(sticky_shock, weapon::WeaponType::k_none);

    WorldState world;
    PlayerState a = freshAgent();
    a.agent_id = 1;
    a.suit_type = suit::SuitType::k_light;
    a.arm.weapon = sticky_shock;
    a.arm.item = armItemForWeapon(sticky_shock);
    a.arm.items_ready = suit::describe(suit::SuitType::k_light).grenades;
    a.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 3000 * mm};
    PlayerState b = freshAgent();
    b.agent_id = 2;
    b.suit_type = suit::SuitType::k_light;
    b.body.position = Vec3Point<ExactLength>{4000 * mm, 0 * mm, 0 * mm};
    world.agents = {a, b};

    PlayerInputState held;
    held.intents.throw_held = true;
    held.controls.aim_target = Vec3Point<ExactLength>{3500 * mm, 0 * mm, 0 * mm};
    WorldInput held_input;
    held_input.agent_inputs = {held, PlayerInputState{}};
    for (int i = 0; i < 60; ++i) world = stepWorld(world, held_input, map);
    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput released_input;
    released_input.agent_inputs = {released, PlayerInputState{}};
    world = stepWorld(world, released_input, map);
    for (std::int64_t i = 0; i < deployableArmSwingTicksAfterCommit(); ++i) {
        world = stepWorld(world, released_input, map);
    }
    ASSERT_EQ(world.projectiles.size(), 1u) << "the throw left A's arm";

    bool stuck_seen = false;
    std::vector<ExplosionEvent> explosions;
    WorldInput idle_input;
    idle_input.agent_inputs = {PlayerInputState{}, PlayerInputState{}};
    for (int tick = 0; tick < 2000 && explosions.empty(); ++tick) {
        for (ProjectileState const& p : world.projectiles) {
            EXPECT_EQ(p.weapon, sticky_shock) << "tick " << tick;
            EXPECT_EQ(projectileBody(p), weapon::projectile(sticky_shock));
            EXPECT_EQ(projectileBehavior(p), weapon::ImpactBehavior::k_sticky);
            EXPECT_EQ(projectilePayload(p), weapon::PayloadType::k_shock);
            if (p.motion == ProjectileMotion::k_stuck) stuck_seen = true;
        }
        WorldStepEvents events;
        world = stepWorld(world, idle_input, map, nullptr, &events);
        explosions.insert(explosions.end(), events.explosions.begin(), events.explosions.end());
    }

    EXPECT_TRUE(stuck_seen) << "the sticky grenade reaches k_stuck before it detonates";
    ASSERT_EQ(explosions.size(), 1u);
    EXPECT_EQ(explosions[0].weapon, sticky_shock);
    PlayerState const* b_after = nullptr;
    for (PlayerState const& agent : world.agents) {
        if (agent.agent_id == 2) b_after = &agent;
    }
    ASSERT_NE(b_after, nullptr);
    EXPECT_TRUE(isOvercharged(*b_after));
}

// PLAN-suit-common-table: step reads the suit from prev.suit_type alone. step's doc: a directed
// jet accelerates by the unit jet direction times thrustAccel(prev.suit_type) (times the same
// ground-effect gain for both states here, which differ only in suit), and every jetting tick
// drains k_energy_drain_per_second.

PlayerInputState jetStraightUpInput() {
    PlayerInputState input;
    input.controls.jet_held = true;
    input.controls.thrust_z = 1;
    return input;
}

TEST(StepSuitTypeTest, LightSuitGainsMoreUpwardSpeedThanHeavyFromOneJetTick) {
    GameMap const map = makeFlatTestMap();
    PlayerState const light = airborneAtRestWithFullEnergy(suit::SuitType::k_light);
    PlayerState const heavy = airborneAtRestWithFullEnergy(suit::SuitType::k_heavy);
    ASSERT_GT(thrustAccel(suit::SuitType::k_light), thrustAccel(suit::SuitType::k_heavy))
        << "test setup: the light suit has more thrust per kg";

    PlayerState const light_next = step(light, jetStraightUpInput(), k_step_now, map).state;
    PlayerState const heavy_next = step(heavy, jetStraightUpInput(), k_step_now, map).state;
    EXPECT_GT(light_next.body.velocity.z - light.body.velocity.z,
              heavy_next.body.velocity.z - heavy.body.velocity.z);
}

TEST(StepSuitTypeTest, AJetTickDrainsEnergyForEverySuit) {
    GameMap const map = makeFlatTestMap();
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const state = airborneAtRestWithFullEnergy(t);
        PlayerState const next = step(state, jetStraightUpInput(), k_step_now, map).state;
        EXPECT_LT(next.vitals.energy, state.vitals.energy) << suit::name(t);
    }
}

// Smoke: one agent per suit, all jetting and firing through stepWorld for 100 ticks; no suit is
// passed anywhere, and each agent's energy stays within its own suit's pool.
TEST(StepWorldTest, ThreeSuitsJettingAndFiringStayWithinTheirOwnEnergyPools) {
    GameMap const map = makeFlatTestMap();
    std::array<suit::SuitType, 3> const suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                              suit::SuitType::k_heavy};
    WorldState world;
    WorldInput input;
    for (std::size_t i = 0; i < suits.size(); ++i) {
        PlayerState agent = airborneAtRestWithFullEnergy(suits[i]);
        agent.agent_id = i + 1;
        agent.body.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(i) * 10'000 * mm, 0 * mm, 5000 * mm};
        agent.body.prev_position = agent.body.position;
        agent.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
            weapon::WeaponType::k_chaingun_s;
        agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        world.agents.push_back(agent);

        PlayerInputState agent_input = jetStraightUpInput();
        agent_input.controls.fire_held = true;
        agent_input.intents.select_slot = agent.slots.current;
        input.agent_inputs.push_back(agent_input);
    }

    std::array<int, 3> fired{};
    for (int tick = 0; tick < 100; ++tick) {
        std::vector<AgentStepOutput> outputs;
        for (std::size_t i = 0; i < world.agents.size(); ++i) {
            outputs.push_back(stepOutputOf(world, i, input.agent_inputs[i], map));
        }
        world = stepWorld(world, input, map);
        ASSERT_EQ(world.agents.size(), suits.size());
        for (std::size_t i = 0; i < suits.size(); ++i) {
            EXPECT_LE(world.agents[i].vitals.energy, suit::describe(suits[i]).energy)
                << suit::name(suits[i]) << " tick " << tick;
            if (outputs[i].fire_requested) ++fired[i];
        }
    }
    for (std::size_t i = 0; i < suits.size(); ++i) {
        EXPECT_EQ(world.agents[i].suit_type, suits[i]);
        EXPECT_GT(fired[i], 0) << suit::name(suits[i]);
    }
}

// ---------------------------------------------------------------------------
// PLAN-arm-aim-aids: the marker arm's pouch is tied to its live markers (step()'s
// live_owned_placed_count), the protector's is not; and the stepWorld smoke of the plan's own
// test contract.
// ---------------------------------------------------------------------------

TEST(StepLiveOwnedPlacedTest, MarkerArmRefillStopsAtCapacityMinusLiveMarkers) {
    GameMap const map = makeFlatTestMap();
    std::vector<StructurePrimitive> const no_solids;
    PlayerState state = freshAgent();
    state.suit_type = suit::SuitType::k_medium;
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_marker_turret;
    state.arm.weapon = weapon::WeaponType::k_marker;
    state.arm.items_ready = 0;
    PlayerInputState const idle;

    std::uint8_t const capacity = armCapacity(state.suit_type, state.arm.item);
    ASSERT_GE(capacity, 2) << "test needs room for a live count below full capacity";
    std::uint8_t const live = static_cast<std::uint8_t>(capacity - 1);
    std::int64_t const ticks_per_reload =
        armReloadNs(ArmItem::k_marker_turret).numerical_value_in(ns) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < ticks_per_reload * (capacity + 2); ++t) {
        state = step(state, idle, k_step_now, map, MovementConstraint{}, no_solids, live).state;
    }
    EXPECT_EQ(state.arm.items_ready, capacity - live);
}

TEST(StepLiveOwnedPlacedTest, ProtectorArmIgnoresTheLiveOwnedPlacedCount) {
    GameMap const map = makeFlatTestMap();
    std::vector<StructurePrimitive> const no_solids;
    PlayerState state = freshAgent();
    state.suit_type = suit::SuitType::k_heavy;
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.arm.item = ArmItem::k_protector_turret;
    state.arm.weapon = weapon::WeaponType::k_protector;
    state.arm.items_ready = 0;
    PlayerInputState const idle;

    std::uint8_t const capacity = armCapacity(state.suit_type, state.arm.item);
    ASSERT_GE(capacity, 1);
    std::int64_t const ticks_per_reload =
        armReloadNs(ArmItem::k_protector_turret).numerical_value_in(ns) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < ticks_per_reload * (capacity + 2); ++t) {
        state = step(state, idle, k_step_now, map, MovementConstraint{}, no_solids, capacity).state;
    }
    EXPECT_EQ(state.arm.items_ready, capacity);
}

// Holds the placer's (agents[0]) throw key `ticks` ticks aimed 5 m ahead along +x, then releases
// it through the arm swing; every other agent idles.
WorldState placeWithFirstAgent(WorldState world, GameMap const& map, int ticks) {
    Vec3Point<ExactLength> const& p = world.agents[0].body.position;
    PlayerInputState held;
    held.intents.throw_held = true;
    held.controls.aim_target = Vec3Point<ExactLength>{p.x + 5000 * mm, p.y, p.z + 900 * mm};
    PlayerInputState released = held;
    released.intents.throw_held = false;
    WorldInput held_input;
    WorldInput released_input;
    held_input.agent_inputs.push_back(held);
    released_input.agent_inputs.push_back(released);
    for (std::size_t i = 1; i < world.agents.size(); ++i) {
        held_input.agent_inputs.push_back(PlayerInputState{});
        released_input.agent_inputs.push_back(PlayerInputState{});
    }
    for (int i = 0; i < ticks; ++i) world = stepWorld(world, held_input, map);
    for (std::int64_t i = 0; i <= deployableArmSwingTicksAfterCommit(); ++i) {
        world = stepWorld(world, released_input, map);
    }
    return world;
}

WorldInput idleInputs(std::size_t agents) {
    WorldInput in;
    in.agent_inputs.assign(agents, AgentInput{PlayerInputState{}});
    return in;
}

DeployableState const* firstMarker(WorldState const& world) {
    for (DeployableState const& d : world.deployables) {
        if (d.kind == DeployableKind::k_marker_turret) return &d;
    }
    return nullptr;
}

// The plan's smoke: a light-suit marker is placed, marks an enemy 50 m away in the open, holds
// its pouch slot while it lives, and the slot refills one pouch reload after it is destroyed.
TEST(StepWorldMarkerSmokeTest, PlaceMarkHoldTheSlotAndRefillAfterDestruction) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState placer = freshAgent();
    placer.agent_id = 1;
    placer.team_id = 1;
    placer.suit_type = suit::SuitType::k_light;
    placer.arm.item = ArmItem::k_marker_turret;
    placer.arm.weapon = weapon::WeaponType::k_marker;
    placer.arm.items_ready = armCapacity(suit::SuitType::k_light, ArmItem::k_marker_turret);
    placer.body.position = Vec3Point<ExactLength>{-20'000 * mm, 0 * mm, 0 * mm};
    PlayerState enemy = freshAgent();
    enemy.agent_id = 2;
    enemy.team_id = 2;
    enemy.body.position = Vec3Point<ExactLength>{30'000 * mm, 0 * mm, 0 * mm};
    world.agents = {placer, enemy};
    ASSERT_EQ(placer.arm.items_ready, 1) << "a light suit carries one marker";

    world = placeWithFirstAgent(world, map, 60);
    ASSERT_NE(firstMarker(world), nullptr) << "no marker placed";
    EXPECT_EQ(world.agents[0].arm.items_ready, 0);

    weapon::Marker const& marker = *extension<weapon::Marker>(weapon::WeaponType::k_marker);
    WorldInput const idle = idleInputs(world.agents.size());
    int const mark_bound_ticks = static_cast<int>(2'000'000'000 / k_physics_tick_ns);
    for (int i = 0; i < mark_bound_ticks && !firstMarker(world)->marked_agent.has_value(); ++i) {
        world = stepWorld(world, idle, map);
    }
    ASSERT_EQ(firstMarker(world)->marked_agent, std::optional<std::uint64_t>{2u});

    std::int64_t const reload_ticks =
        marker.pouch_reload.numerical_value_in(ns) / k_physics_tick_ns;
    std::int64_t const margin_ticks = 100;
    for (std::int64_t i = 0; i < reload_ticks + margin_ticks; ++i) {
        world = stepWorld(world, idle, map);
    }
    ASSERT_NE(firstMarker(world), nullptr) << "the marker died on its own";
    EXPECT_EQ(world.agents[0].arm.items_ready, 0) << "a live marker must not refill its slot";

    for (DeployableState& d : world.deployables) {
        if (d.kind == DeployableKind::k_marker_turret) {
            (void)applyDeployableDamage(d, d.hitpoints + d.shield, world.tick);
        }
    }
    bool refilled = false;
    for (std::int64_t i = 0; i < reload_ticks + margin_ticks && !refilled; ++i) {
        world = stepWorld(world, idle, map);
        refilled = world.agents[0].arm.items_ready == 1;
    }
    EXPECT_EQ(firstMarker(world), nullptr);
    EXPECT_TRUE(refilled) << "the slot did not refill within a pouch reload of the destruction";
}

// Criterion 4: placing a second marker never destroys the first.
TEST(StepWorldMarkerSmokeTest, ASecondMarkerLeavesTheFirstStanding) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    PlayerState placer = freshAgent();
    placer.agent_id = 1;
    placer.team_id = 1;
    placer.suit_type = suit::SuitType::k_medium;
    placer.arm.item = ArmItem::k_marker_turret;
    placer.arm.weapon = weapon::WeaponType::k_marker;
    placer.arm.items_ready = armCapacity(suit::SuitType::k_medium, ArmItem::k_marker_turret);
    placer.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    ASSERT_GE(placer.arm.items_ready, 2) << "a medium suit carries two markers";
    world.agents = {placer};

    world = placeWithFirstAgent(world, map, 60);
    ASSERT_EQ(world.deployables.size(), 1u);
    std::uint64_t const first_id = world.deployables[0].id;
    // Move the placer along the plane for the second one so the two do not share a spot (an
    // overlapping placement is refused).
    world.agents[0].body.position = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 0 * mm};
    world.agents[0].body.prev_position = world.agents[0].body.position;
    // Let the arm's own reload after the first launch run out.
    std::int64_t const cooldown_ticks =
        armFireCooldownNs(ArmItem::k_marker_turret).numerical_value_in(ns) / k_physics_tick_ns + 10;
    for (std::int64_t i = 0; i < cooldown_ticks; ++i) world = stepWorld(world, idleInputs(1), map);
    ASSERT_GE(world.agents[0].arm.items_ready, 1);
    WorldState const after = placeWithFirstAgent(world, map, 60);
    EXPECT_EQ(liveDeployableCountForOwner(after.deployables, 1, DeployableKind::k_marker_turret),
              2u);
    bool first_alive = false;
    for (DeployableState const& d : after.deployables) first_alive |= d.id == first_id;
    EXPECT_TRUE(first_alive);
}

// PLAN-marker-turret-fixes: one agent places twice at the same aim; the second placement overlaps
// the first, so it places nothing, leaves the first standing, and refunds its pouch slot (the
// pouch reads no lower than before the second throw). The protector's same-spot second placement
// replaces instead (its own protector does not block): see
// StepWorldDeployablesTest.HeavyWithProtectorPlacesOneTurretAndCapReplacesOnASecondPlacement.
void expectSecondPlacementAtTheSameSpotIsRefused(PlayerState placer, DeployableKind kind) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    placer.agent_id = 1;
    placer.team_id = 1;
    placer.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    world.agents = {placer};
    ASSERT_GE(placer.arm.items_ready, 2) << "test needs two items in the pouch";

    world = placeWithFirstAgent(world, map, 60);
    ASSERT_EQ(world.deployables.size(), 1u) << "first placement";
    ASSERT_EQ(world.deployables[0].kind, kind);
    std::uint64_t const first_id = world.deployables[0].id;
    std::int64_t const cooldown_ticks =
        armFireCooldownNs(placer.arm.item).numerical_value_in(ns) / k_physics_tick_ns + 10;
    for (std::int64_t i = 0; i < cooldown_ticks; ++i) world = stepWorld(world, idleInputs(1), map);
    std::uint8_t const ready_before = world.agents[0].arm.items_ready;
    ASSERT_GE(ready_before, 1);

    WorldState const after = placeWithFirstAgent(world, map, 60);
    ASSERT_EQ(after.deployables.size(), 1u) << "the overlapping placement was not refused";
    EXPECT_EQ(after.deployables[0].id, first_id) << "the first deployable did not survive";
    EXPECT_GT(after.deployables[0].hitpoints, 0);
    EXPECT_GE(after.agents[0].arm.items_ready, ready_before) << "the refused slot was spent";
}

// One tick of the placer's throw schedule (placeWithFirstAgent's: held `held_ticks`, then
// released through the swing), with that tick's world and events.
struct PlacementTick {
    WorldState world;
    WorldStepEvents events;
};

std::vector<PlacementTick> recordPlacement(WorldState world, GameMap const& map, int held_ticks) {
    Vec3Point<ExactLength> const p = world.agents[0].body.position;
    PlayerInputState held;
    held.intents.throw_held = true;
    held.controls.aim_target = Vec3Point<ExactLength>{p.x + 5000 * mm, p.y, p.z + 900 * mm};
    PlayerInputState released = held;
    released.intents.throw_held = false;
    std::vector<PlacementTick> out;
    std::int64_t const total = held_ticks + deployableArmSwingTicksAfterCommit() + 1;
    for (std::int64_t i = 0; i < total; ++i) {
        WorldInput in;
        in.agent_inputs.push_back(i < held_ticks ? held : released);
        for (std::size_t a = 1; a < world.agents.size(); ++a) {
            in.agent_inputs.push_back(PlayerInputState{});
        }
        WorldStepEvents events;
        world = stepWorld(world, in, map, nullptr, &events);
        out.push_back(PlacementTick{world, events});
    }
    return out;
}

PlayerState heavyProtectorPlacer() {
    PlayerState placer = freshAgent();
    placer.agent_id = 1;
    placer.team_id = 1;
    placer.suit_type = suit::SuitType::k_heavy;
    placer.arm.item = ArmItem::k_protector_turret;
    placer.arm.weapon = weapon::WeaponType::k_protector;
    placer.arm.items_ready = armCapacity(suit::SuitType::k_heavy, ArmItem::k_protector_turret);
    placer.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    return placer;
}

// A live, same-team (so it never fires at or triggers on the placer) deployable owned by agent 7
// (not in the world), centred at `center`.
DeployableState foreignDeployable(DeployableKind kind, std::uint64_t id,
                                  Vec3Point<ExactLength> center) {
    DeployableState d;
    d.id = id;
    d.kind = kind;
    d.owner = 7;
    d.team_id = 1;
    d.half_extents = deployableHalfExtents(kind);
    d.center = center;
    d.hitpoints = 100;
    d.hitpoints_max = 100;
    return d;
}

// The free run (nothing in the way) gives the spot and the placement tick; the blocked run is the
// same world plus `blockers`. On the placement tick the blocked run must have placed nothing,
// destroyed nothing, kept the k_arm_throw action in events->actions, kept the arm cooldown and
// refill_remaining_ns the free run's commit set, and refunded the pouch slot.
struct BlockedPlacement {
    PlacementTick free_tick;
    PlacementTick blocked_tick;
    std::vector<DeployableState> before;
};

BlockedPlacement runBlockedPlacement(WorldState const& world, GameMap const& map,
                                     DeployableKind blocker_kind) {
    std::vector<PlacementTick> const free_run = recordPlacement(world, map, 60);
    std::size_t placed_at = free_run.size();
    Vec3Point<ExactLength> spot{};
    for (std::size_t i = 0; i < free_run.size() && placed_at == free_run.size(); ++i) {
        for (DeployableState const& d : free_run[i].world.deployables) {
            if (d.owner == world.agents[0].agent_id && d.hitpoints > 0 &&
                std::ranges::none_of(world.deployables,
                                     [&](DeployableState const& w) { return w.id == d.id; })) {
                placed_at = i;
                spot = d.center;
            }
        }
    }
    EXPECT_LT(placed_at, free_run.size()) << "test setup: the free run placed nothing";
    if (placed_at == free_run.size()) return {};
    WorldState blocked = world;
    blocked.deployables.push_back(foreignDeployable(blocker_kind, 900, spot));
    blocked.next_deployable_id = 1000;
    std::vector<PlacementTick> const blocked_run = recordPlacement(blocked, map, 60);
    return BlockedPlacement{free_run[placed_at], blocked_run[placed_at],
                            blocked_run[placed_at - 1].world.deployables};
}

void expectRefusedWithActionTimersAndRefund(BlockedPlacement const& r, char const* label) {
    PlayerState const& free_agent = r.free_tick.world.agents[0];
    PlayerState const& blocked_agent = r.blocked_tick.world.agents[0];
    std::vector<DeployableState> const& after = r.blocked_tick.world.deployables;
    ASSERT_EQ(after.size(), r.before.size()) << label << ": the blocked placement placed something";
    for (std::size_t i = 0; i < after.size(); ++i) {
        EXPECT_EQ(after[i].id, r.before[i].id) << label;
        EXPECT_GT(after[i].hitpoints, 0) << label << ": a deployable was destroyed";
    }
    EXPECT_TRUE(r.blocked_tick.events.deployable_destroyed.empty()) << label;
    bool throw_recorded = false;
    for (AgentActionRecord const& a : r.blocked_tick.events.actions) {
        throw_recorded |=
            a.agent_id == blocked_agent.agent_id && a.action.kind == ActionKind::k_arm_throw;
    }
    EXPECT_TRUE(throw_recorded) << label << ": the refused k_arm_throw left events->actions";
    EXPECT_EQ(blocked_agent.arm.cooldown_remaining, free_agent.arm.cooldown_remaining) << label;
    EXPECT_EQ(blocked_agent.arm.refill_remaining_ns, free_agent.arm.refill_remaining_ns) << label;
    std::uint8_t const cap = armCapacity(free_agent.suit_type, free_agent.arm.item);
    EXPECT_EQ(blocked_agent.arm.items_ready, std::min<int>(free_agent.arm.items_ready + 1, cap))
        << label << ": the refused slot was not refunded";
}

// Criterion 5 and F2: a protector placement whose solid overlaps any live deployable of another
// owner -- a protector, a marker, a mine -- places nothing and refunds.
TEST(StepWorldPlacementBlockedTest, AProtectorOverlappingAnotherOwnersDeployableIsRefused) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    world.agents = {heavyProtectorPlacer()};
    for (DeployableKind const kind : {DeployableKind::k_protector_turret,
                                      DeployableKind::k_marker_turret, DeployableKind::k_mine}) {
        BlockedPlacement const r = runBlockedPlacement(world, map, kind);
        expectRefusedWithActionTimersAndRefund(
            r, kind == DeployableKind::k_protector_turret ? "another owner's protector"
               : kind == DeployableKind::k_marker_turret  ? "a marker"
                                                          : "a mine");
    }
}

// "destroys nothing (not even the placer's own protector)": the placer's live protector stands
// elsewhere; the new placement is blocked by another owner's marker, so the own protector is
// neither replaced nor destroyed.
TEST(StepWorldPlacementBlockedTest, ARefusedProtectorPlacementKeepsThePlacersOwnProtector) {
    GameMap const map = makeFlatTestMap();
    WorldState world;
    world.agents = {heavyProtectorPlacer()};
    DeployableState own = foreignDeployable(DeployableKind::k_protector_turret, 800,
                                            Vec3Point<ExactLength>{-30'000 * mm, 0 * mm, 0 * mm});
    own.center.z = own.half_extents.z;
    own.owner = world.agents[0].agent_id;
    world.deployables = {own};
    world.next_deployable_id = 801;
    BlockedPlacement const r = runBlockedPlacement(world, map, DeployableKind::k_marker_turret);
    expectRefusedWithActionTimersAndRefund(r, "own protector elsewhere");
    bool own_alive = false;
    for (DeployableState const& d : r.blocked_tick.world.deployables) {
        own_alive |= d.id == own.id && d.hitpoints > 0;
    }
    EXPECT_TRUE(own_alive) << "the refused placement destroyed the placer's own protector";
}

TEST(StepWorldPlacementBlockedTest, ASecondMarkerAtTheSameSpotIsRefusedAndRefunded) {
    PlayerState placer = freshAgent();
    placer.suit_type = suit::SuitType::k_medium;
    placer.arm.item = ArmItem::k_marker_turret;
    placer.arm.weapon = weapon::WeaponType::k_marker;
    placer.arm.items_ready = armCapacity(suit::SuitType::k_medium, ArmItem::k_marker_turret);
    expectSecondPlacementAtTheSameSpotIsRefused(placer, DeployableKind::k_marker_turret);
}

TEST(StepWorldPlacementBlockedTest, ASecondMineAtTheSameSpotIsRefusedAndRefunded) {
    PlayerState placer = freshAgent();
    placer.suit_type = suit::SuitType::k_light;
    placer.arm.weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);
    placer.arm.items_ready = suit::describe(suit::SuitType::k_light).grenades;
    expectSecondPlacementAtTheSameSpotIsRefused(placer, DeployableKind::k_mine);
}

}  // namespace

}  // namespace unbound
