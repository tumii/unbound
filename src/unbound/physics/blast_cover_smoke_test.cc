/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld as the server and client run it, on a flat floor with a box
// wall standing across x = 0:
//   1. A disc driven into the floor on the firer's side of the wall bursts; an agent and a
//      deployable standing on the far side are untouched. The same burst on the same floor
//      without the wall hurts both.
//   2. A disc bursting at the firer's own feet on open ground reaches the firer's whole column
//      and pushes it away.
// Relations only: no hitpoint, speed or radius literal is pinned.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/explosion_cover.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_firer = 1;
constexpr std::uint64_t k_target = 2;
constexpr WeaponType k_round = WeaponType::k_disc_launcher_s;

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

double blastRadiusMm() {
    Explosion e;
    e.source_weapon = k_round;
    return toMillimetersF64(explosionRadius(e));
}

// Burst point and target sit this far either side of the wall at x = 0.
double sideOffsetMm() { return 0.2 * blastRadiusMm(); }

PlayerState bot(std::uint64_t id, suit::SuitType suit, double x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.shield = k_shield_max_hitpoints;
    p.live.body.position = pointAt(x_mm, 0.0, 0.0);
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = true;
    return p;
}

GameMap floorMap(bool with_wall) {
    GameMap map = flatFloor();
    if (with_wall) {
        StructurePrimitive wall;
        wall.kind = StructureKind::k_box;
        wall.half_x_mm = 150.0;
        wall.half_y_mm = 4000.0;
        wall.half_z_mm = 2000.0;
        wall.center_z_mm = 2000.0;
        map.structures.push_back(wall);
    }
    return map;
}

PlayerState const* agent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

WorldState stepOnce(WorldState const& w, GameMap const& map, WorldStepEvents* events) {
    WorldInput input;
    for (std::size_t i = 0; i < w.agents.size(); ++i) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        input.agent_inputs.push_back(AgentInput(in));
    }
    return stepWorld(w, input, map, nullptr, events);
}

WorldState settled(WorldState w, GameMap const& map) {
    for (int t = 0; t < 50; ++t) w = stepOnce(w, map, nullptr);
    return w;
}

ProjectileState discDown(double x_mm, double z_mm, TickPoint now, std::uint64_t id) {
    auto const speed = static_cast<std::int64_t>(std::llround(
                           weapon::describe(k_round).launch_speed.numerical_value_in(mm / s))) *
                       mm / s;
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = k_firer;
    p.spawn.weapon = k_round;
    p.spawn.spawn_timestamp = now - 20 * k_physics_tick_ns * ns;
    p.live.position = pointAt(x_mm, 0.0, z_mm);
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -speed};
    return p;
}

std::int32_t hitpoints(PlayerState const& p) { return p.live.vitals.shield + p.live.vitals.armor; }

struct BurstResult {
    bool exploded = false;
    std::int32_t target_lost = 0;
    std::int32_t deployable_lost = 0;
    double target_dv_mm_s = 0.0;
    std::size_t deployable_events = 0;
};

// The firer far back on the near side, the target and a marker on the far side of x = 0, and a
// disc driven into the floor on the near side.
BurstResult burstBesideTheWall(bool with_wall) {
    GameMap const map = floorMap(with_wall);
    double const off = sideOffsetMm();
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents = {bot(k_firer, suit::SuitType::k_medium, -7000.0),
                bot(k_target, suit::SuitType::k_light, off)};
    DeployableState marker = placedDeployable(
        DeployableKind::k_marker_turret, w.agents[1], 0,
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(off)), exactLengthFromMm(-600),
                               deployableHalfExtents(DeployableKind::k_marker_turret).z},
        w.next_deployable_id++);
    w.deployables.push_back(marker);
    w = settled(w, map);
    PlayerState const target0 = *agent(w, k_target);
    auto const marker_hp = [](DeployableState const& d) {
        return d.live.hitpoints + d.live.shield;
    };
    std::int32_t const marker0 = marker_hp(w.deployables.at(0));

    w.projectiles = {discDown(-off, 300.0, w.tick, 31)};
    BurstResult r;
    for (int t = 0; t < 5 && !r.exploded; ++t) {
        WorldStepEvents events;
        w = stepOnce(w, map, &events);
        r.exploded = !events.explosions.empty();
        r.deployable_events += events.deployable_damage.size();
    }
    PlayerState const* target1 = agent(w, k_target);
    if (target1 == nullptr) {
        r.target_lost = hitpoints(target0);
    } else {
        r.target_lost = hitpoints(target0) - hitpoints(*target1);
        Vec3<ExactSpeed> const dv = target1->live.body.velocity - target0.live.body.velocity;
        double const x = static_cast<double>(dv.x.numerical_value_in(mm / s));
        double const z = static_cast<double>(dv.z.numerical_value_in(mm / s));
        r.target_dv_mm_s = std::hypot(x, z);
    }
    r.deployable_lost = w.deployables.empty() ? marker0 : marker0 - marker_hp(w.deployables.at(0));
    return r;
}

TEST(BlastCoverSmokeTest, WallShieldsTheFarSideFromABurstOnTheNearSide) {
    ASSERT_GT(sideOffsetMm(), 600.0) << "setup: room for the target beside the wall";
    BurstResult const open = burstBesideTheWall(/*with_wall=*/false);
    ASSERT_TRUE(open.exploded);
    EXPECT_GT(open.target_lost, 0) << "without the wall the burst hurts the target";
    EXPECT_GT(open.deployable_events, 0u) << "without the wall the burst hits the marker";

    BurstResult const walled = burstBesideTheWall(/*with_wall=*/true);
    ASSERT_TRUE(walled.exploded);
    EXPECT_EQ(walled.target_lost, 0);
    EXPECT_LT(walled.target_dv_mm_s, 1.0) << "no push through the wall";
    EXPECT_EQ(walled.deployable_lost, 0);
    EXPECT_EQ(walled.deployable_events, 0u);
}

TEST(BlastCoverSmokeTest, SelfBlastAtTheFeetOnOpenGroundStillPushes) {
    GameMap const map = floorMap(/*with_wall=*/false);
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents = {bot(k_firer, suit::SuitType::k_medium, 0.0)};
    w = settled(w, map);
    PlayerState const firer0 = *agent(w, k_firer);
    double const beside = toMillimetersF64(suit::describe(suit::SuitType::k_medium).radius) + 200.0;
    w.projectiles = {discDown(beside, 300.0, w.tick, 41)};

    std::vector<ExplosionEvent> bursts;
    for (int t = 0; t < 5 && bursts.empty(); ++t) {
        WorldStepEvents events;
        w = stepOnce(w, map, &events);
        bursts = events.explosions;
    }
    ASSERT_EQ(bursts.size(), 1u);
    Vec3<double> const centre{static_cast<double>(toMillimeters(bursts[0].position.x)),
                              static_cast<double>(toMillimeters(bursts[0].position.y)),
                              static_cast<double>(toMillimeters(bursts[0].position.z))};
    EXPECT_DOUBLE_EQ(blastCoverage(map, centre, agentCoverColumn(firer0)), 1.0)
        << "open ground hides nothing of the firer";
    PlayerState const* firer1 = agent(w, k_firer);
    ASSERT_NE(firer1, nullptr);
    Vec3<ExactSpeed> const dv = firer1->live.body.velocity - firer0.live.body.velocity;
    EXPECT_LT(dv.x, 0 * mm / s) << "the burst pushes the firer away from it";
}

}  // namespace
}  // namespace unbound
