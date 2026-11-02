// The armor reduction through stepWorld: disc S blasts at falloff 1 on a fresh suit, and landings,
// which stay unreduced.
#include <gtest/gtest.h>

#include <cstdint>
#include <string>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/armor_hit.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_ttk.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_target = 9;

PlayerState freshSuit(suit::SuitType s) {
    PlayerState a;
    a.spawn.agent_id = k_target;
    a.spawn.suit_type = s;
    a.spawn.team_id = 1;
    a.live.vitals.energy = suit::describe(s).energy;
    a.live.vitals.armor = suit::describe(s).armor;
    a.live.vitals.shield = k_shield_max_hitpoints;
    a.live.body.grounded = true;
    return a;
}

WorldInput idleInput(WorldState const& world) {
    PlayerInputState idle;
    idle.controls.tick = world.tick + k_physics_tick_ns * ns;
    WorldInput input;
    input.agent_inputs.push_back(AgentInput(idle));
    return input;
}

/// A disc S round just above the floor beside `target`, clear of its capsule and inside the
/// explosion's full-falloff band, falling onto the floor.
ProjectileState discBeside(PlayerState const& target, WorldState const& world, std::uint64_t id) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = 5;
    p.spawn.owner_team = 2;
    p.spawn.weapon = weapon::WeaponType::k_disc_launcher_s;
    p.spawn.spawn_timestamp = world.tick;
    p.live.position = target.live.body.position;
    p.live.position.x += suit::describe(target.spawn.suit_type).radius + 150 * mm;
    p.live.position.z += 100 * mm;
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -60'000 * mm / s};
    return p;
}

/// Blasts of `blast_hp` a fresh suit takes before armor reaches 0, by the header's rule.
int blastsByTheRule(suit::SuitDescription const& s, std::int32_t blast_hp) {
    std::int32_t shield = k_shield_max_hitpoints;
    std::int64_t armor = s.armor;
    int blasts = 0;
    while (armor > 0) {
        ArmorHit const hit = splitArmorHit(shield, blast_hp, s.armor_damage_reduction);
        shield -= hit.shield_absorbed;
        armor -= hit.armor_demand;
        ++blasts;
    }
    return blasts;
}

TEST(ArmorReductionSmokeTest, DiscSBlastsAtFalloffOneTakeOneShotMoreThanThePoolOverTheBlast) {
    GameMap const map = flatFloor();
    std::int32_t const blast_hp = directHit(weapon::WeaponType::k_disc_launcher_s)->blast_hp;
    for (suit::SuitDescription const& s : suit::k_suits) {
        SCOPED_TRACE(std::string(s.name));
        WorldState world;
        world.rules.constraint = freeHeading();
        PlayerState const start = freshSuit(s.type);
        world.agents = {start};
        int const expected = blastsByTheRule(s, blast_hp);
        std::int64_t const pool = killHitpoints(s.type);
        EXPECT_EQ(expected, (pool + blast_hp - 1) / blast_hp + 1)
            << "a fresh suit's pool is a whole number of unreduced blasts";

        int blasts = 0;
        bool dead = false;
        for (int shot = 1; shot <= 2 * expected && !dead; ++shot) {
            world.projectiles.push_back(discBeside(world.agents[0], world, shot));
            bool landed = false;
            for (int t = 0; t < 10 && !landed; ++t) {
                std::int64_t const before =
                    world.agents[0].live.vitals.shield + world.agents[0].live.vitals.armor;
                WorldStepEvents events;
                world = stepWorld(world, idleInput(world), map, nullptr, &events);
                std::int64_t amount = 0;
                for (DamageEvent const& d : events.damage) {
                    if (d.target_agent != k_target) continue;
                    EXPECT_EQ(d.source, DamageSource::k_explosion);
                    amount += d.amount;
                    landed = true;
                }
                if (!landed) continue;
                ++blasts;
                if (world.agents.empty() || world.agents[0].live.vitals.armor <= 0) {
                    dead = true;
                    break;
                }
                EXPECT_EQ(
                    before - world.agents[0].live.vitals.shield - world.agents[0].live.vitals.armor,
                    amount);
                world.agents[0].live.body = start.live.body;
            }
            ASSERT_TRUE(landed) << "shot " << shot << " never hurt the target";
        }
        EXPECT_TRUE(dead);
        EXPECT_EQ(blasts, expected);
    }
}

TEST(ArmorReductionSmokeTest, ALandingRemovesTheStepsImpactHitpointsUnreduced) {
    GameMap const map = flatFloor();
    for (suit::SuitDescription const& row : suit::k_suits) {
        SCOPED_TRACE(std::string(row.name));
        WorldState world;
        world.rules.constraint = freeHeading();
        PlayerState agent = freshSuit(row.type);
        agent.live.body.grounded = false;
        agent.live.body.position.z = 500 * mm;
        agent.live.body.velocity.z = -40'000 * mm / s;
        world.agents = {agent};

        bool landed = false;
        for (int t = 0; t < 30 && !landed; ++t) {
            WorldInput const input = idleInput(world);
            PlayerState const before = world.agents[0];
            std::int32_t const demand =
                step(before, input.agent_inputs[0], world.tick + k_physics_tick_ns * ns, map,
                     freeHeading())
                    .output.impact_hitpoints;
            world = stepWorld(world, input, map);
            if (demand == 0) continue;
            landed = true;
            ASSERT_GT(demand, row.armor_damage_reduction);
            ASSERT_LT(demand, before.live.vitals.armor);
            ASSERT_EQ(world.agents.size(), 1U);
            EXPECT_EQ(before.live.vitals.armor - world.agents[0].live.vitals.armor, demand);
            EXPECT_EQ(world.agents[0].live.vitals.shield, before.live.vitals.shield);
        }
        EXPECT_TRUE(landed);
    }
}

}  // namespace
}  // namespace unbound
