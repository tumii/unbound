// Falling placed deployables through stepWorld: a placement in flight starts falling with the
// placer's velocity, falling turrets are inert, landings damage, and the end-to-end smoke of a mine
// placed in flight.

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <vector>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_placer = 1;
constexpr std::uint64_t k_other = 2;

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

PlayerState agentAt(std::uint64_t id, suit::SuitType suit_type, Vec3Point<ExactLength> feet) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = static_cast<std::uint8_t>(id);
    p.spawn.suit_type = suit_type;
    p.live.vitals.energy = suit::describe(suit_type).energy;
    p.live.vitals.armor = suit::describe(suit_type).armor;
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.grounded = feet.z == 0 * mm;
    return p;
}

// The suit and arm weapon that place `kind`.
struct PlacerKit {
    suit::SuitType suit;
    WeaponType weapon;
};

PlacerKit kitFor(DeployableKind kind) {
    switch (kind) {
        case DeployableKind::k_protector_turret:
            return {suit::SuitType::k_heavy, WeaponType::k_protector};
        case DeployableKind::k_marker_turret:
            return {suit::SuitType::k_light, WeaponType::k_marker};
        default:
            return {suit::SuitType::k_medium,
                    weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed,
                                           weapon::PayloadType::k_impulse)};
    }
}

PlayerState placerFor(DeployableKind kind, Vec3Point<ExactLength> feet) {
    PlacerKit const kit = kitFor(kind);
    PlayerState p = agentAt(k_placer, kit.suit, feet);
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = kit.weapon;
    p.spawn.arm_weapon = kit.weapon;
    p.live.arm.item = armItemForWeapon(kit.weapon);
    p.live.arm.items_ready = armCapacity(kit.suit, p.live.arm.item);
    return p;
}

// The placer's (agents[0]) input aiming 5 m ahead along +x at its own feet height.
WorldInput placerInput(WorldState const& w, bool held) {
    Vec3Point<ExactLength> const feet = w.agents.front().live.body.position;
    PlayerInputState in;
    in.controls.tick = w.tick + k_physics_tick_ns * ns;
    in.controls.aim_target = Vec3Point<ExactLength>{feet.x + 5000 * mm, feet.y, feet.z};
    in.intents.throw_held = held;
    WorldInput wi;
    wi.agent_inputs.push_back(in);
    for (std::size_t i = 1; i < w.agents.size(); ++i) wi.agent_inputs.push_back(PlayerInputState{});
    return wi;
}

// Presses and releases the arm key until a deployable appears; `w` is left right after the
// placement tick.
void placeOne(WorldState& w, GameMap const& map) {
    std::size_t const before = w.deployables.size();
    for (int t = 0; t < 400 && w.deployables.size() == before; ++t) {
        w = stepWorld(w, placerInput(w, t < 30), map);
    }
}

WorldInput idle(std::size_t agents) {
    WorldInput in;
    in.agent_inputs.assign(agents, AgentInput{PlayerInputState{}});
    return in;
}

// A placed deployable of `kind` owned by k_placer (team 1), falling at `center` with `vel` mm/s.
DeployableState fallingDeployable(DeployableKind kind, Vec3Point<ExactLength> center,
                                  Vec3<ExactSpeed> vel, std::uint64_t id = 5) {
    PlayerState const placer = placerFor(kind, pointAt(0, 0, 0));
    DeployableState d = placedDeployable(kind, placer, 0, center, id);
    d.live.falling = true;
    d.live.fall_velocity = vel;
    return d;
}

std::int64_t halfZMm(DeployableKind kind) { return toMillimeters(deployableHalfExtents(kind).z); }

// --- Placement in flight ---

TEST(DeployableFallWorldTest, EveryKindPlacedHighInFlightFallsAndComesToRestOnTheGround) {
    GameMap const map = wideFlatFloor();
    for (DeployableKind const kind : {DeployableKind::k_protector_turret,
                                      DeployableKind::k_marker_turret, DeployableKind::k_mine}) {
        WorldState w;
        w.agents = {placerFor(kind, pointAt(-6000, 0, 20'000))};
        placeOne(w, map);
        ASSERT_EQ(w.deployables.size(), 1U) << "never placed, kind " << static_cast<int>(kind);
        ASSERT_GT(w.agents.front().live.body.position.z, 4000 * mm) << "placer not high up";
        DeployableState const placed = w.deployables.front();
        EXPECT_EQ(placed.spawn.kind, kind);
        EXPECT_TRUE(placed.live.falling) << static_cast<int>(kind);
        EXPECT_GT(placed.spawn.center.z, 4000 * mm + deployableHalfExtents(kind).z);

        for (int t = 0; t < 1000 && !w.deployables.empty() && w.deployables.front().live.falling;
             ++t) {
            w = stepWorld(w, idle(w.agents.size()), map);
        }
        ASSERT_EQ(w.deployables.size(), 1U)
            << "a 20 m drop destroyed kind " << static_cast<int>(kind);
        EXPECT_FALSE(w.deployables.front().live.falling);
        EXPECT_QUANTITY_EQ(0 * mm + deployableHalfExtents(kind).z,
                           w.deployables.front().spawn.center.z)
            << static_cast<int>(kind);
    }
}

// The placement tick: `falling` with the placer's velocity (after the same tick's first fall step:
// gravity and drag over one tick, so compared within that change).
TEST(DeployableFallWorldTest, AProtectorPlacedInFlightStartsWithThePlacersVelocity) {
    GameMap const map = wideFlatFloor();
    WorldState w;
    PlayerState placer = placerFor(DeployableKind::k_protector_turret, pointAt(-20'000, 0, 20'000));
    placer.live.body.velocity = Vec3<ExactSpeed>{12'000 * mm / s, 3000 * mm / s, 0 * mm / s};
    w.agents = {placer};

    std::optional<PlayerState> before;
    for (int t = 0; t < 400 && w.deployables.empty(); ++t) {
        before = w.agents.front();
        w = stepWorld(w, placerInput(w, t < 30), map);
    }
    ASSERT_EQ(w.deployables.size(), 1U);
    ASSERT_TRUE(before.has_value());
    DeployableState const d = w.deployables.front();
    EXPECT_TRUE(d.live.falling);

    Vec3<ExactSpeed> const v_before = before->live.body.velocity;
    Vec3<ExactSpeed> const v_after = w.agents.front().live.body.velocity;
    ASSERT_GT(v_before.x, 5000 * mm / s) << "the placer must still be moving";
    // One tick of gravity, both for the deployable's own fall step and the placer's own step.
    ExactSpeed const tick_change = (std::llround(2.0 * k_gravity.numerical_value_in(mm / (s * s)) *
                                                 static_cast<double>(k_physics_tick_ns) * 1e-9) +
                                    200) *
                                   mm / s;
    auto const between = [&](ExactSpeed v, ExactSpeed a, ExactSpeed b) {
        ExactSpeed const lo = (a < b ? a : b) - tick_change;
        ExactSpeed const hi = (a < b ? b : a) + tick_change;
        return lo <= v && v <= hi;
    };
    EXPECT_TRUE(between(d.live.fall_velocity.x, v_before.x, v_after.x));
    EXPECT_TRUE(between(d.live.fall_velocity.y, v_before.y, v_after.y));
    EXPECT_TRUE(between(d.live.fall_velocity.z, v_before.z, v_after.z));
}

// --- Falling turrets are inert ---

TEST(DeployableFallWorldTest, AFallingProtectorNeverFiresAtAHostileRoundAndFiresAfterLanding) {
    GameMap const map = wideFlatFloor();
    DeployableKind const kind = DeployableKind::k_protector_turret;
    WorldState w;
    w.deployables = {
        fallingDeployable(kind, pointAt(0, 0, 3000 + halfZMm(kind)), Vec3<ExactSpeed>{})};
    w.next_deployable_id = 6;

    // A hostile disc 5 m off the turret, renewed every tick.
    auto const disc_beside = [](DeployableState const& turret) {
        ProjectileState disc;
        disc.spawn.id = 42;
        disc.spawn.owner = 99;
        disc.spawn.owner_team = 2;
        disc.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
        disc.live.motion = ProjectileMotion::k_free;
        disc.live.position = Vec3Point<ExactLength>{turret.spawn.center.x + 5000 * mm,
                                                    turret.spawn.center.y, turret.spawn.center.z};
        disc.live.prev_position = disc.live.position;
        return disc;
    };
    bool landed = false;
    bool fired_after_landing = false;
    int ticks_falling = 0;
    for (int t = 0; t < 600 && !fired_after_landing; ++t) {
        ASSERT_EQ(w.deployables.size(), 1U);
        w.projectiles = {disc_beside(w.deployables.front())};
        WorldStepEvents events;
        w = stepWorld(w, WorldInput{}, map, nullptr, &events);
        ASSERT_EQ(w.deployables.size(), 1U);
        bool fired = false;
        for (FireEvent const& e : events.fires) fired = fired || e.owner == k_placer;
        if (w.deployables.front().live.falling) {
            ++ticks_falling;
            EXPECT_FALSE(fired) << "a falling protector fired on tick " << t;
        } else if (landed) {
            fired_after_landing = fired_after_landing || fired;
        }
        landed = !w.deployables.front().live.falling;
    }
    EXPECT_GT(ticks_falling, 5) << "the turret must spend some ticks in flight";
    EXPECT_TRUE(fired_after_landing) << "the landed protector never fired";
}

TEST(DeployableFallWorldTest, AFallingMarkerNeitherTracksNorMarksAndMarksAfterLanding) {
    GameMap const map = wideFlatFloor();
    DeployableKind const kind = DeployableKind::k_marker_turret;
    WorldState w;
    w.agents = {agentAt(k_other, suit::SuitType::k_medium, pointAt(20'000, 0, 0))};
    w.deployables = {
        fallingDeployable(kind, pointAt(0, 0, 3000 + halfZMm(kind)), Vec3<ExactSpeed>{})};
    w.next_deployable_id = 6;
    int ticks_falling = 0;
    bool marked_after_landing = false;
    for (int t = 0; t < 800 && !marked_after_landing; ++t) {
        w = stepWorld(w, idle(1), map);
        ASSERT_EQ(w.deployables.size(), 1U);
        DeployableState const& d = w.deployables.front();
        if (d.live.falling) {
            ++ticks_falling;
            EXPECT_FALSE(d.live.marked_agent.has_value()) << "tick " << t;
            EXPECT_FALSE(d.live.tracked_agent.has_value()) << "tick " << t;
        } else {
            marked_after_landing = d.live.marked_agent == std::optional<std::uint64_t>{k_other};
        }
    }
    EXPECT_GT(ticks_falling, 5);
    EXPECT_TRUE(marked_after_landing) << "the landed marker never marked the enemy in the open";
}

// --- Landing damage through the world ---

TEST(DeployableFallWorldTest, AMineLandingFarAboveItsLimitExplodesOnceAtItsLandedCentre) {
    GameMap const map = wideFlatFloor();
    DeployableKind const kind = DeployableKind::k_mine;
    WorldState w;
    w.deployables = {fallingDeployable(kind, pointAt(1000, 2000, 500 + halfZMm(kind)),
                                       Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -90'000 * mm / s})};
    w.next_deployable_id = 6;
    WorldStepEvents events;
    w = stepWorld(w, WorldInput{}, map, nullptr, &events);
    ASSERT_EQ(events.explosions.size(), 1U);
    EXPECT_EQ(events.explosions.front().owner, k_placer);
    EXPECT_QUANTITY_EQ(0 * mm + deployableHalfExtents(kind).z,
                       events.explosions.front().position.z);
    EXPECT_QUANTITY_EQ(1000 * mm, events.explosions.front().position.x);
    EXPECT_TRUE(w.deployables.empty()) << "the mine is pruned";
}

TEST(DeployableFallWorldTest, AMineLandingWellBelowItsLimitSurvives) {
    GameMap const map = wideFlatFloor();
    DeployableKind const kind = DeployableKind::k_mine;
    WorldState w;
    w.deployables = {fallingDeployable(kind, pointAt(0, 0, 500 + halfZMm(kind)),
                                       Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -20'000 * mm / s})};
    w.next_deployable_id = 6;
    bool exploded = false;
    for (int t = 0; t < 100 && !w.deployables.empty() && w.deployables.front().live.falling; ++t) {
        WorldStepEvents events;
        w = stepWorld(w, WorldInput{}, map, nullptr, &events);
        exploded = exploded || !events.explosions.empty();
    }
    EXPECT_FALSE(exploded);
    ASSERT_EQ(w.deployables.size(), 1U);
    EXPECT_FALSE(w.deployables.front().live.falling);
    EXPECT_GT(w.deployables.front().live.hitpoints, 0);
}

TEST(DeployableFallWorldTest, ATurretDestroyedByItsLandingNamesKillerZero) {
    GameMap const map = wideFlatFloor();
    DeployableKind const kind = DeployableKind::k_marker_turret;
    WorldState w;
    w.deployables = {fallingDeployable(kind, pointAt(0, 0, 500 + halfZMm(kind)),
                                       Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -200'000 * mm / s},
                                       9)};
    w.next_deployable_id = 10;
    WorldStepEvents events;
    w = stepWorld(w, WorldInput{}, map, nullptr, &events);
    EXPECT_TRUE(w.deployables.empty());
    ASSERT_EQ(events.deployable_destroyed.size(), 1U);
    EXPECT_EQ(events.deployable_destroyed.front().deployable_id, 9U);
    EXPECT_EQ(events.deployable_destroyed.front().killer, 0U);
}

TEST(DeployableFallWorldTest, AFallingMineLeavingThePlayBoundsIsCulledWithoutABlast) {
    GameMap const map = flatFloor();
    DeployableKind const kind = DeployableKind::k_mine;
    WorldState w;
    w.deployables = {fallingDeployable(kind, pointAt(7000, 0, 30'000),
                                       Vec3<ExactSpeed>{60'000 * mm / s, 0 * mm / s, 0 * mm / s})};
    w.next_deployable_id = 6;
    bool exploded = false;
    for (int t = 0; t < 300 && !w.deployables.empty(); ++t) {
        WorldStepEvents events;
        w = stepWorld(w, WorldInput{}, map, nullptr, &events);
        exploded = exploded || !events.explosions.empty();
    }
    EXPECT_TRUE(w.deployables.empty()) << "the mine was never culled";
    EXPECT_FALSE(exploded);
}

// An armed mine still in flight goes off on contact with an agent.
TEST(DeployableFallWorldTest, AnArmedFallingMineDetonatesOnContactInFlight) {
    GameMap const map = wideFlatFloor();
    DeployableKind const kind = DeployableKind::k_mine;
    WorldState w;
    w.agents = {agentAt(k_other, suit::SuitType::k_medium, pointAt(0, 0, 10'000))};
    DeployableState mine = fallingDeployable(kind, pointAt(0, 0, 10'900), Vec3<ExactSpeed>{});
    mine.live.mine_armed = true;
    mine.live.mine_arm_remaining_ns = 0 * ns;
    w.deployables = {mine};
    w.next_deployable_id = 6;
    WorldStepEvents events;
    w = stepWorld(w, idle(1), map, nullptr, &events);
    ASSERT_EQ(events.explosions.size(), 1U);
    EXPECT_GT(events.explosions.front().position.z, 5000 * mm) << "it went off in the air";
    EXPECT_TRUE(w.deployables.empty());
}

// --- Smoke ---

// End to end through stepWorld: an agent about 20 m up, moving along +x, places a ground mine. It
// lands ahead of the spot, alive; once armed, a walking agent sets it off.
TEST(DeployableFallSmokeTest, AMinePlacedInFlightLandsAheadAndAWalkerSetsItOff) {
    GameMap const map = wideFlatFloor();
    PlayerState placer = placerFor(DeployableKind::k_mine, pointAt(-25'000, 0, 20'000));
    placer.live.body.velocity = Vec3<ExactSpeed>{10'000 * mm / s, 0 * mm / s, 0 * mm / s};
    WorldState w;
    w.agents = {placer};
    placeOne(w, map);
    ASSERT_EQ(w.deployables.size(), 1U) << "the mine was never placed";
    ASSERT_GT(w.agents.front().live.body.position.z, 10'000 * mm) << "the placer was not high up";
    DeployableState const placed = w.deployables.front();
    ASSERT_EQ(placed.spawn.kind, DeployableKind::k_mine);
    ASSERT_TRUE(placed.live.falling);
    TickPoint const placed_at = w.tick;

    // The placer leaves the scene.
    w.agents.clear();
    for (int t = 0; t < 1000 && w.deployables.front().live.falling; ++t) {
        w = stepWorld(w, WorldInput{}, map);
        ASSERT_EQ(w.deployables.size(), 1U) << "the mine died in flight";
    }
    DeployableState const landed = w.deployables.front();
    ASSERT_FALSE(landed.live.falling);
    EXPECT_GT(landed.live.hitpoints, 0);
    EXPECT_QUANTITY_EQ(0 * mm + deployableHalfExtents(DeployableKind::k_mine).z,
                       landed.spawn.center.z);
    EXPECT_GT(landed.spawn.center.x, placed.spawn.center.x) << "it should land ahead of the spot";

    std::int64_t const mine_x = toMillimeters(landed.spawn.center.x);
    std::int64_t const mine_y = toMillimeters(landed.spawn.center.y);
    w.agents.push_back(
        agentAt(k_other, suit::SuitType::k_medium, pointAt(mine_x - 8000, mine_y, 0)));
    auto const input = [mine_x, mine_y](WorldState const& at, bool walk) {
        PlayerInputState in;
        in.controls.tick = at.tick + k_physics_tick_ns * ns;
        in.controls.move_right = walk;
        in.controls.aim_target =
            pointAt(mine_x + 20'000, mine_y, toMillimeters(at.agents.front().live.body.position.z));
        WorldInput wi;
        wi.agent_inputs.push_back(in);
        return wi;
    };
    while (toNanos(w.tick) - toNanos(placed_at) <=
           toNanos(k_mine_arm_delay_ns) + 2 * k_physics_tick_ns) {
        w = stepWorld(w, input(w, false), map);
        ASSERT_EQ(w.deployables.size(), 1U) << "the mine went off before anyone came near";
    }
    EXPECT_TRUE(w.deployables.front().live.mine_armed);

    bool detonated = false;
    for (int t = 0; t < 1200 && !detonated; ++t) {
        WorldStepEvents events;
        w = stepWorld(w, input(w, true), map, nullptr, &events);
        detonated = !events.explosions.empty();
    }
    EXPECT_TRUE(detonated) << "the walker never set the mine off";
    EXPECT_TRUE(w.deployables.empty());
}

}  // namespace
}  // namespace unbound
