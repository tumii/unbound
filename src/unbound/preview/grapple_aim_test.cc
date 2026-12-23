/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/preview/grapple_aim.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/grapple.hpp"
#include "src/unbound/physics/grapple_state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// grapple_aim.hpp's contract: previewGrappleAim's hit is where the hook a stepWorld tick
// releasing the throw key launches ends its flight, for an agent that does not move meanwhile.
// The equivalence is asserted, never coordinates.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

PlayerState standingAgent(std::uint64_t id, std::int64_t x_mm, std::int64_t y_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit::SuitType::k_light;
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.position = pointAt(x_mm, y_mm, 0);
    p.live.body.prev_position = p.live.body.position;
    return p;
}

PlayerState grappler() {
    PlayerState p = standingAgent(1, 0, 0);
    p.live.arm.item = ArmItem::k_grapple;
    p.spawn.arm_weapon = weapon::WeaponType::k_grapple;
    p.live.arm.items_ready = armCapacity(p.spawn.suit_type, ArmItem::k_grapple);
    return p;
}

// A 100 m flat plane (the same shape grapple_step_test.cc's own bigFlatMap uses).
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

bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

WorldInput inputFor(std::size_t agents, std::optional<Vec3Point<ExactLength>> aim,
                    bool throw_held) {
    WorldInput in;
    for (std::size_t i = 0; i < agents; ++i) {
        PlayerInputState state;
        if (i == 0) {
            state.controls.aim_target = aim;
            state.intents.throw_held = throw_held;
        }
        in.agent_inputs.push_back(state);
    }
    return in;
}

// Charges the grapple until its charge reaches the spin-up (armSpinupNs(k_grapple)), then compares
// the preview of the charged state with what the release tick does. The agent must not move in
// the release tick (the exact-equivalence case).
void expectPreviewMatchesRelease(WorldState world, GameMap const& map, Vec3Point<ExactLength> aim,
                                 GrappleCastOutcome expected_outcome, std::string const& label) {
    SCOPED_TRACE(label);
    std::size_t const n = world.agents.size();
    WorldState charging = world;
    std::int64_t const spinup_ticks = toNanos(armSpinupNs(ArmItem::k_grapple)) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < spinup_ticks; ++t) {
        charging = stepWorld(charging, inputFor(n, aim, true), map);
    }
    PlayerState const& ego = charging.agents[0];
    ASSERT_GE(ego.live.arm.charge_ns, armSpinupNs(ArmItem::k_grapple))
        << "the hold must reach the spin-up";

    std::optional<GrappleAimPreview> const preview = previewGrappleAim(charging, map, ego, aim);
    ASSERT_TRUE(preview.has_value());
    EXPECT_EQ(preview->hit.outcome, expected_outcome);
    Vec3Point<ExactLength> const basis_origin = grappleLaunchBasis(ego, aim).origin;
    EXPECT_QUANTITY_EQ(preview->origin.x, Length{basis_origin.x});
    EXPECT_QUANTITY_EQ(preview->origin.y, Length{basis_origin.y});
    EXPECT_QUANTITY_EQ(preview->origin.z, Length{basis_origin.z});
    EXPECT_QUANTITY_EQ(preview->range,
                       extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->range);

    WorldState released = stepWorld(charging, inputFor(n, aim, false), map);
    ASSERT_TRUE(samePoint(released.agents[0].live.body.position, ego.live.body.position))
        << "the ego moved in the release tick";
    std::int64_t const flight_ticks =
        toNanos(weapon::describe(weapon::WeaponType::k_grapple).lifetime) / k_physics_tick_ns + 2;
    for (std::int64_t t = 0;
         t < flight_ticks && released.agents[0].live.grapple.phase == GrapplePhase::k_flying; ++t) {
        released = stepWorld(released, inputFor(n, aim, false), map);
    }

    AgentGrapple const& g = released.agents[0].live.grapple;
    switch (preview->hit.outcome) {
        case GrappleCastOutcome::k_attached:
            EXPECT_EQ(g.phase, GrapplePhase::k_attached);
            if (preview->hit.kind == GrappleTargetKind::k_world &&
                preview->hit.target_id >= map.structures.size()) {
                // The cast reports a deployable by its index in the solids, the rope by its id.
                std::size_t const k = preview->hit.target_id - map.structures.size();
                ASSERT_LT(k, charging.deployables.size());
                EXPECT_EQ(g.target, GrappleTargetKind::k_deployable);
                EXPECT_EQ(g.target_id, charging.deployables[k].spawn.id);
            } else {
                EXPECT_EQ(g.target, preview->hit.kind);
                EXPECT_EQ(g.target_id, preview->hit.target_id);
            }
            if (preview->hit.kind == GrappleTargetKind::k_world) {
                EXPECT_TRUE(samePoint(g.anchor, preview->hit.anchor));
            }
            break;
        case GrappleCastOutcome::k_ground:
            EXPECT_EQ(g.phase, GrapplePhase::k_retracting);
            EXPECT_TRUE(samePoint(g.anchor, preview->hit.anchor));
            break;
        case GrappleCastOutcome::k_miss: {
            EXPECT_EQ(g.phase, GrapplePhase::k_retracting);
            Vec3<ExactLength> const apart = g.anchor - preview->hit.anchor;
            double const dx = static_cast<double>(apart.x.numerical_value_in(mm));
            double const dy = static_cast<double>(apart.y.numerical_value_in(mm));
            double const dz = static_cast<double>(apart.z.numerical_value_in(mm));
            EXPECT_LT(std::sqrt(dx * dx + dy * dy + dz * dz), 1000.0)
                << "the flight turns back within about a tick of the preview's miss point";
            break;
        }
    }
}

WorldState worldOf(std::vector<PlayerState> agents) {
    WorldState w;
    w.agents = std::move(agents);
    return w;
}

TEST(PreviewGrappleAimTest, AMapBoxMatchesTheReleaseTick) {
    GameMap map = bigFlatMap();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 8000.0;
    box.center_z_mm = 2000.0;
    box.half_x_mm = 1000.0;
    box.half_y_mm = 1000.0;
    box.half_z_mm = 2000.0;
    map.structures.push_back(box);
    expectPreviewMatchesRelease(worldOf({grappler()}), map, pointAt(8000, 0, 1500),
                                GrappleCastOutcome::k_attached, "box");
}

TEST(PreviewGrappleAimTest, ADeployableMatchesTheReleaseTick) {
    GameMap const map = bigFlatMap();
    WorldState world = worldOf({grappler()});
    DeployableState d;
    d.spawn.id = 5;
    d.spawn.kind = DeployableKind::k_box;
    d.live.center = pointAt(8000, 0, 1000);
    d.spawn.half_extents = Vec3<ExactLength>{1000 * mm, 1000 * mm, 1000 * mm};
    d.live.hitpoints = 100;
    d.spawn.hitpoints_max = 100;
    world.deployables.push_back(d);
    world.next_deployable_id = 6;
    expectPreviewMatchesRelease(world, map, pointAt(8000, 0, 1000), GrappleCastOutcome::k_attached,
                                "deployable");
}

// The cast's own report: `k_world` with the index in the solids, past the map's structures, where
// the rope of the same throw holds the deployable's id.
TEST(PreviewGrappleAimTest, TheSecondDeployableIsReportedByItsIndexAndHeldByItsId) {
    GameMap map = bigFlatMap();
    StructurePrimitive aside;
    aside.kind = StructureKind::k_box;
    aside.center_x_mm = 8000.0;
    aside.center_y_mm = 6000.0;
    aside.center_z_mm = 1000.0;
    aside.half_x_mm = 1000.0;
    aside.half_y_mm = 1000.0;
    aside.half_z_mm = 1000.0;
    map.structures.push_back(aside);
    WorldState world = worldOf({grappler()});
    for (auto const& [id, y_mm] : {std::pair<std::uint64_t, std::int64_t>{40, -6000}, {23, 0}}) {
        DeployableState d;
        d.spawn.id = id;
        d.spawn.kind = DeployableKind::k_box;
        d.spawn.half_extents = Vec3<ExactLength>{1000 * mm, 1000 * mm, 1000 * mm};
        d.spawn.hitpoints_max = 100;
        d.live.hitpoints = 100;
        d.live.center = pointAt(8000, y_mm, 1000);
        world.deployables.push_back(d);
    }
    world.next_deployable_id = 41;
    Vec3Point<ExactLength> const aim = pointAt(8000, 0, 1000);

    PlayerState charged = world.agents[0];
    charged.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple);
    std::optional<GrappleAimPreview> const preview = previewGrappleAim(world, map, charged, aim);
    ASSERT_TRUE(preview.has_value());
    EXPECT_EQ(preview->hit.kind, GrappleTargetKind::k_world);
    EXPECT_EQ(preview->hit.target_id, map.structures.size() + 1);
    expectPreviewMatchesRelease(world, map, aim, GrappleCastOutcome::k_attached,
                                "second deployable");
}

TEST(PreviewGrappleAimTest, AnotherAgentMatchesTheReleaseTick) {
    GameMap const map = bigFlatMap();
    PlayerState const other = standingAgent(2, 8000, 0);
    expectPreviewMatchesRelease(
        worldOf({grappler(), other}), map,
        pointAt(8000, 0,
                static_cast<std::int64_t>(
                    suit::describe(other.spawn.suit_type).height.numerical_value_in(mm) / 2)),
        GrappleCastOutcome::k_attached, "agent");
}

TEST(PreviewGrappleAimTest, ADroppedFlagMatchesTheReleaseTick) {
    GameMap const map = bigFlatMap();
    WorldState world = worldOf({grappler()});
    FlagState flag;
    flag.spawn.team_id = 2;
    flag.live.phase = FlagPhase::k_dropped;
    flag.spawn.stand = pointAt(20000, 20000, 0);
    flag.live.position = pointAt(8000, 0, 0);
    // Stays dropped through both ticks.
    flag.live.return_remaining_ns = 30'000'000'000 * ns;
    world.flags.push_back(flag);
    expectPreviewMatchesRelease(world, map, pointAt(8000, 0, 800), GrappleCastOutcome::k_attached,
                                "flag");
}

TEST(PreviewGrappleAimTest, OpenSkyIsAMissThatMatchesTheReleaseTick) {
    GameMap const map = bigFlatMap();
    expectPreviewMatchesRelease(worldOf({grappler()}), map, pointAt(1000, 0, 100'000),
                                GrappleCastOutcome::k_miss, "sky");
}

TEST(PreviewGrappleAimTest, TheGroundMatchesTheReleaseTick) {
    GameMap const map = bigFlatMap();
    expectPreviewMatchesRelease(worldOf({grappler()}), map, pointAt(6000, 0, 0),
                                GrappleCastOutcome::k_ground, "ground");
}

TEST(PreviewGrappleAimTest, NulloptWhenNotChargingOrNotTheGrapple) {
    GameMap const map = bigFlatMap();
    WorldState const world = worldOf({grappler()});
    PlayerState idle = world.agents[0];
    idle.live.arm.charge_ns = 0 * ns;
    EXPECT_FALSE(previewGrappleAim(world, map, idle, pointAt(8000, 0, 1000)).has_value());

    PlayerState grenade = world.agents[0];
    grenade.live.arm.item = ArmItem::k_grenade;
    grenade.live.arm.charge_ns = 100'000'000 * ns;
    EXPECT_FALSE(previewGrappleAim(world, map, grenade, pointAt(8000, 0, 1000)).has_value());

    PlayerState charging = world.agents[0];
    charging.live.arm.charge_ns = 100'000'000 * ns;
    EXPECT_TRUE(previewGrappleAim(world, map, charging, pointAt(8000, 0, 1000)).has_value());
}

// --- GrappleAimPreview::path ---

Vec3<Length> asLength(Vec3Point<ExactLength> const& p) {
    return Vec3<Length>{Length{p.x}, Length{p.y}, Length{p.z}};
}

void expectSamePoint(Vec3<Length> const& a, Vec3<Length> const& b) {
    EXPECT_QUANTITY_NEAR(a.x, b.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(a.y, b.y, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(a.z, b.z, 1e-6 * mm);
}

// A charged grappler: the preview's ego.
PlayerState chargedGrappler() {
    PlayerState p = grappler();
    p.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple);
    return p;
}

// How far the hook flies in one step at launch (hookLaunchVelocity times one physics tick).
Length oneStepAtLaunch(PlayerState const& ego, Vec3Point<ExactLength> aim) {
    Vec3<ExactSpeed> const v = hookLaunchVelocity(grappleLaunchBasis(ego, aim));
    Vec3<Length> const step{Length{v.x * k_physics_tick}, Length{v.y * k_physics_tick},
                            Length{v.z * k_physics_tick}};
    return magnitude(step);
}

TEST(PreviewGrappleAimPathTest, AnAttachingCastRunsFromTheOriginToTheAnchorInFlightOrder) {
    GameMap map = bigFlatMap();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 20000.0;
    box.center_z_mm = 2000.0;
    box.half_x_mm = 1000.0;
    box.half_y_mm = 3000.0;
    box.half_z_mm = 2000.0;
    map.structures.push_back(box);
    WorldState const world = worldOf({chargedGrappler()});
    Vec3Point<ExactLength> const aim = pointAt(19000, 0, 1500);
    std::optional<GrappleAimPreview> const preview =
        previewGrappleAim(world, map, world.agents[0], aim);
    ASSERT_TRUE(preview.has_value());
    ASSERT_EQ(preview->hit.outcome, GrappleCastOutcome::k_attached);
    std::vector<Vec3<Length>> const& path = preview->path;
    ASSERT_GE(path.size(), 3u) << "a 20 m flight spans several samples";
    expectSamePoint(path.front(), preview->origin);
    expectSamePoint(path.back(), asLength(preview->hit.anchor));

    // Flight order: every point is further along the cast than the one before.
    for (std::size_t i = 1; i < path.size(); ++i) {
        EXPECT_GT(path[i].x, path[i - 1].x) << i;
    }
    // Falling arc: past its highest point the path never climbs again.
    std::size_t apex = 0;
    for (std::size_t i = 1; i < path.size(); ++i) {
        if (path[i].z > path[apex].z) apex = i;
    }
    for (std::size_t i = apex + 1; i < path.size(); ++i) {
        EXPECT_LE(path[i].z, path[i - 1].z) << i;
    }
}

// The sampling rule: one interior point every k_grapple_aim_path_sample_ticks steps, so each
// interior segment is that many steps of flight long, and the end segment no longer.
TEST(PreviewGrappleAimPathTest, InteriorPointsAreOneSamplePeriodOfFlightApart) {
    GameMap map = bigFlatMap();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 20000.0;
    box.center_z_mm = 2000.0;
    box.half_x_mm = 1000.0;
    box.half_y_mm = 3000.0;
    box.half_z_mm = 2000.0;
    map.structures.push_back(box);
    WorldState const world = worldOf({chargedGrappler()});
    Vec3Point<ExactLength> const aim = pointAt(19000, 0, 1500);
    std::optional<GrappleAimPreview> const preview =
        previewGrappleAim(world, map, world.agents[0], aim);
    ASSERT_TRUE(preview.has_value());
    std::vector<Vec3<Length>> const& path = preview->path;
    ASSERT_GE(path.size(), 3u);
    Length const period = oneStepAtLaunch(world.agents[0], aim) *
                          static_cast<double>(k_grapple_aim_path_sample_ticks);
    // The arc is nearly straight over a sample period: within 5 % of the launch speed's reach.
    for (std::size_t i = 1; i + 1 < path.size(); ++i) {
        EXPECT_QUANTITY_NEAR(magnitude(path[i] - path[i - 1]), period, period * 0.05) << i;
    }
    EXPECT_LE(magnitude(path.back() - path[path.size() - 2]), period * 1.05);
    // The whole flight: floor(steps / period) samples plus origin and end, so the straight span
    // is about (size - 2) to (size - 1) periods.
    Length const span = magnitude(path.back() - path.front());
    EXPECT_GE(span, period * static_cast<double>(path.size() - 2) * 0.95);
    EXPECT_LE(span, period * static_cast<double>(path.size() - 1) * 1.05);
}

TEST(PreviewGrappleAimPathTest, AnOpenSkyMissEndsAtTheLastPositionAboutTheRangeAway) {
    GameMap const map = bigFlatMap();
    WorldState const world = worldOf({chargedGrappler()});
    Vec3Point<ExactLength> const aim = pointAt(1000, 0, 100'000);
    std::optional<GrappleAimPreview> const preview =
        previewGrappleAim(world, map, world.agents[0], aim);
    ASSERT_TRUE(preview.has_value());
    ASSERT_EQ(preview->hit.outcome, GrappleCastOutcome::k_miss);
    ASSERT_GE(preview->path.size(), 2u);
    expectSamePoint(preview->path.front(), preview->origin);
    expectSamePoint(preview->path.back(), asLength(preview->hit.anchor));
    Length const step = oneStepAtLaunch(world.agents[0], aim);
    EXPECT_QUANTITY_NEAR(magnitude(preview->path.back() - preview->origin), preview->range,
                         step * 1.05);
}

TEST(PreviewGrappleAimPathTest, AFirstStepHitGivesExactlyTheOriginAndTheAnchor) {
    WorldState const world = worldOf({chargedGrappler()});
    PlayerState const& ego = world.agents[0];
    GameMap open = bigFlatMap();
    // Find the cast origin with nothing in the way, then put a wall a hand's width ahead of it.
    Vec3Point<ExactLength> const aim_far = pointAt(8000, 0, 1500);
    Vec3Point<ExactLength> const origin = grappleLaunchBasis(ego, aim_far).origin;
    double const ox = static_cast<double>(origin.x.numerical_value_in(mm));
    double const oz = static_cast<double>(origin.z.numerical_value_in(mm));
    Vec3Point<ExactLength> const aim =
        pointAt(static_cast<std::int64_t>(ox) + 8000, origin.y.numerical_value_in(mm),
                static_cast<std::int64_t>(oz));
    ASSERT_GT(oneStepAtLaunch(ego, aim), 200.0 * mm) << "the wall must be within one step";
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = ox + 100.0 + 500.0;
    wall.center_z_mm = oz;
    wall.half_x_mm = 500.0;
    wall.half_y_mm = 3000.0;
    wall.half_z_mm = 1000.0;
    open.structures.push_back(wall);

    std::optional<GrappleAimPreview> const preview = previewGrappleAim(world, open, ego, aim);
    ASSERT_TRUE(preview.has_value());
    ASSERT_EQ(preview->hit.outcome, GrappleCastOutcome::k_attached);
    ASSERT_EQ(preview->path.size(), 2u);
    expectSamePoint(preview->path[0], preview->origin);
    expectSamePoint(preview->path[1], asLength(preview->hit.anchor));
}

// --- the end of the range ---

// The hook touches a wall about as far from the launcher as the wall stands: the shot is lobbed so
// that it meets the wall near the launcher's height.
TEST(PreviewGrappleAimTest, AWallJustInsideTheRangeIsHookedAndOneJustBeyondItIsNotInBoth) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        WorldState world = worldOf({chargedGrappler()});
        PlayerState& ego = world.agents[0];
        ego.spawn.suit_type = suit;
        ego.live.vitals.energy = suit::describe(suit).energy;
        ego.live.vitals.armor = suit::describe(suit).armor;
        ego.live.arm.charge_ns = 0 * ns;
        ego.live.arm.items_ready = armCapacity(suit, ArmItem::k_grapple);
        Vec3Point<ExactLength> const muzzle =
            grappleLaunchBasis(ego, pointAt(40'000, 0, 3000)).origin;
        double const x = static_cast<double>(muzzle.x.numerical_value_in(mm));
        Vec3Point<ExactLength> const aim =
            pointAt(40'000, 0, muzzle.z.numerical_value_in(mm) + 1500);
        double const range =
            extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->range.numerical_value_in(mm);
        double const hook_radius =
            weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
        double const step = oneStepAtLaunch(ego, aim).numerical_value_in(mm);
        for (double const past : {-1500.0, -400.0, -100.0, step + 100.0, step + 900.0}) {
            GameMap map = bigFlatMap();
            StructurePrimitive wall;
            wall.kind = StructureKind::k_box;
            wall.half_x_mm = 500.0;
            wall.half_y_mm = 5000.0;
            wall.half_z_mm = 10'000.0;
            wall.center_x_mm = x + range + past + hook_radius + wall.half_x_mm;
            map.structures.push_back(wall);
            expectPreviewMatchesRelease(
                world, map, aim,
                past < 0.0 ? GrappleCastOutcome::k_attached : GrappleCastOutcome::k_miss,
                "suit " + std::to_string(static_cast<int>(suit)) + " wall " + std::to_string(past) +
                    " mm past the range");
        }
    }
}

// --- grappleAimOrbRadiusMm: max(min radius, distance * angular radius) ---

TEST(GrappleAimOrbRadiusMmTest, BelowTheCrossoverItIsTheMinimumRadius) {
    double const crossover = k_grapple_aim_orb_min_radius_mm / k_grapple_aim_orb_angular_radius;
    EXPECT_DOUBLE_EQ(grappleAimOrbRadiusMm(0.0), k_grapple_aim_orb_min_radius_mm);
    EXPECT_DOUBLE_EQ(grappleAimOrbRadiusMm(crossover * 0.5), k_grapple_aim_orb_min_radius_mm);
}

TEST(GrappleAimOrbRadiusMmTest, AboveTheCrossoverItGrowsInProportionToDistance) {
    double const crossover = k_grapple_aim_orb_min_radius_mm / k_grapple_aim_orb_angular_radius;
    double const near = grappleAimOrbRadiusMm(crossover * 2.0);
    double const far = grappleAimOrbRadiusMm(crossover * 4.0);
    EXPECT_GT(near, k_grapple_aim_orb_min_radius_mm);
    EXPECT_DOUBLE_EQ(far, 2.0 * near);
    EXPECT_DOUBLE_EQ(near, crossover * 2.0 * k_grapple_aim_orb_angular_radius);
}

// A clamped world whose slice runs off both axes, the ego in the plane charging the grapple and
// aiming steeply up behind itself: the path starts at the cast basis taken with the world's plane.
TEST(PreviewGrappleAimTest, ASteepAimInAClampedWorldStartsAtTheBasisUnderTheWorldsPlane) {
    GameMap const map = bigFlatMap();
    double const yaw = 30.0 * std::numbers::pi / 180.0;
    for (double const deg : {80.0, 89.0}) {
        WorldState world = worldOf({grappler()});
        world.rules.slice.direction = Vec3d{std::cos(yaw), std::sin(yaw), 0.0};
        world.rules.constraint = clampedTo(world.rules.slice);
        PlayerState& ego = world.agents[0];
        ego.live.look.view_yaw = yawToQuantum(yaw);
        ego.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple);
        double const e = deg * std::numbers::pi / 180.0;
        double const h = -50'000.0 * std::cos(e);
        Vec3<Length> const eye = eyePoint(ego);
        Vec3Point<ExactLength> const aim =
            pointAt(std::llround(eye.x.numerical_value_in(mm) + h * std::cos(yaw)),
                    std::llround(eye.y.numerical_value_in(mm) + h * std::sin(yaw)),
                    std::llround(eye.z.numerical_value_in(mm) + 50'000.0 * std::sin(e)));
        std::optional<GrappleAimPreview> const preview = previewGrappleAim(world, map, ego, aim);
        ASSERT_TRUE(preview.has_value()) << deg;
        ASSERT_FALSE(preview->path.empty()) << deg;
        Vec3Point<ExactLength> const origin =
            grappleLaunchBasis(ego, effectiveAimTarget(ego, aim), effectiveConstraint(world).plane)
                .origin;
        EXPECT_QUANTITY_EQ(preview->path.front().x, Length{origin.x}) << deg;
        EXPECT_QUANTITY_EQ(preview->path.front().y, Length{origin.y}) << deg;
        EXPECT_QUANTITY_EQ(preview->path.front().z, Length{origin.z}) << deg;
    }
}

}  // namespace
}  // namespace unbound
