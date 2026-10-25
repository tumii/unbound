#include "src/unbound/preview/grapple_aim.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/grapple_state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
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
            EXPECT_EQ(g.target, preview->hit.kind);
            EXPECT_EQ(g.target_id, preview->hit.target_id);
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
    d.spawn.center = pointAt(8000, 0, 1000);
    d.spawn.half_extents = Vec3<ExactLength>{1000 * mm, 1000 * mm, 1000 * mm};
    d.live.hitpoints = 100;
    d.spawn.hitpoints_max = 100;
    world.deployables.push_back(d);
    world.next_deployable_id = 6;
    expectPreviewMatchesRelease(world, map, pointAt(8000, 0, 1000), GrappleCastOutcome::k_attached,
                                "deployable");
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

// --- grappleAimOrbRadiusMm: max(min radius, distance * angular radius) ---

TEST(GrappleAimOrbRadiusMmTest, AtZeroItIsTheMinimumRadius) {
    EXPECT_DOUBLE_EQ(grappleAimOrbRadiusMm(0.0), k_grapple_aim_orb_min_radius_mm);
}

TEST(GrappleAimOrbRadiusMmTest, BelowTheCrossoverItIsTheMinimumRadius) {
    double const crossover = k_grapple_aim_orb_min_radius_mm / k_grapple_aim_orb_angular_radius;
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

}  // namespace
}  // namespace unbound
