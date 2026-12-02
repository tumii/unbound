/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// resolveProjectileCollisions' direct-hit and bouncing-contact rules (projectile.hpp) against
// direct_hit.hpp, and one stepWorld smoke of a shuriken hitting a standing light. Every figure is
// read from direct_hit.hpp, the suit table or the weapon table, never written as a literal.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

// A stopping round: it despawns on the agent, no blast, no bounce.
constexpr WeaponType k_stopping = WeaponType::k_shuriken_launcher_l;
constexpr std::uint64_t k_owner = 7;
constexpr std::uint64_t k_target = 2;
// A test input, not a tuning value: well above the safe speed, below the one-shot contract speed.
constexpr std::int64_t k_strike_mm_s = 100'000;

TickPoint at(std::int64_t ns) { return tickFromNanos(ns); }

std::int64_t mmPerSecond(Speed v) { return std::llround(v.numerical_value_in(mm / s)); }

suit::SuitDescription const& suitOf(PlayerState const& a) {
    return suit::describe(a.spawn.suit_type);
}

std::int64_t hitpointsOf(PlayerState const& a) {
    return std::int64_t{a.live.vitals.shield} + a.live.vitals.armor;
}

// An agent of `suit` standing at the origin, no shield, deep armor.
PlayerState agentAtOrigin(suit::SuitType suit, Vec3<ExactSpeed> velocity = {}) {
    PlayerState a;
    a.spawn.agent_id = k_target;
    a.spawn.suit_type = suit;
    a.live.vitals.shield = 0;
    a.live.vitals.armor = 1'000'000;
    a.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    a.live.body.prev_position = a.live.body.position;
    a.live.body.velocity = velocity;
    return a;
}

// A round of `w` flying along -x at `speed_mm_s`, swept this tick from 3 m out to the agent's
// capsule axis plane at mid height, `lateral_mm` to the side (+y).
ProjectileState roundAlongMinusX(WeaponType w, PlayerState const& agent, std::int64_t speed_mm_s,
                                 Millimeters lateral_mm = 0) {
    auto const mid = static_cast<Millimeters>(toMillimetersF64(suitOf(agent).height) / 2);
    ProjectileState p;
    p.spawn.weapon = w;
    p.spawn.owner = k_owner;
    p.spawn.id = 99;
    p.spawn.spawn_timestamp = at(0);
    p.live.prev_position = Vec3Point<ExactLength>{3000 * mm, lateral_mm * mm, mid * mm};
    p.live.position = Vec3Point<ExactLength>{0 * mm, lateral_mm * mm, mid * mm};
    p.live.velocity = Vec3<ExactSpeed>{-speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};
    return p;
}

struct Strike {
    std::int64_t removed = 0;  ///< hitpoints the agent lost
    Vec3<Speed> dv{};          ///< the agent's velocity change
    std::vector<DamageEvent> events;
    ProjectileState round;
    Speed closing{};  ///< |round velocity - agent velocity| before the strike
};

Strike strike(PlayerState const& agent, ProjectileState const& round, bool friendly_fire = false,
              std::vector<PlayerState> others = {}) {
    std::vector<PlayerState> agents = {agent};
    agents.insert(agents.end(), others.begin(), others.end());
    std::vector<ProjectileState> rounds = {round};
    Strike out;
    resolveProjectileCollisions(&agents, at(0), &rounds, &out.events, friendly_fire);
    out.removed = hitpointsOf(agent) - hitpointsOf(agents[0]);
    out.dv = Vec3<Speed>{agents[0].live.body.velocity} - Vec3<Speed>{agent.live.body.velocity};
    out.round = rounds[0];
    out.closing =
        magnitude(Vec3<Speed>{round.live.velocity} - Vec3<Speed>{agent.live.body.velocity});
    return out;
}

// What a stopping hit removes from an agent with no shield: the demand less the suit's reduction.
std::int64_t expectedRemoved(WeaponType w, PlayerState const& agent, Speed closing) {
    return std::max<std::int64_t>(0, directImpactHitpoints(w, suitOf(agent).mass, closing) -
                                         suitOf(agent).armor_damage_reduction);
}

// --- stopping hits ---------------------------------------------------------------------------

TEST(DirectHitContactTest, HeadOnOnARestingLightPushesAlongTheFlightAndDealsTheDirectHit) {
    PlayerState const light = agentAtOrigin(suit::SuitType::k_light);
    Strike const hit = strike(light, roundAlongMinusX(k_stopping, light, k_strike_mm_s));
    ASSERT_TRUE(hit.round.live.should_despawn) << "setup: a stopping round despawns on the agent";
    KilogramF64 const m = suitOf(light).mass;
    Speed const expected{-directImpactImpulse(k_stopping, m, hit.closing) / m};
    ASSERT_LT(expected, Speed{});
    EXPECT_QUANTITY_NEAR(expected, hit.dv.x, 2.0 * mm / s);
    EXPECT_QUANTITY_NEAR(Speed{}, hit.dv.y, 2.0 * mm / s);
    EXPECT_QUANTITY_NEAR(Speed{}, hit.dv.z, 2.0 * mm / s);
    EXPECT_EQ(hit.removed, expectedRemoved(k_stopping, light, hit.closing));
    ASSERT_EQ(hit.events.size(), 1u);
    EXPECT_EQ(hit.events[0].amount, hit.removed);
}

TEST(DirectHitContactTest, TheSameRoundOnAHeavyPushesLessAndDemandsNoLess) {
    PlayerState const light = agentAtOrigin(suit::SuitType::k_light);
    PlayerState const heavy = agentAtOrigin(suit::SuitType::k_heavy);
    Strike const on_light = strike(light, roundAlongMinusX(k_stopping, light, k_strike_mm_s));
    Strike const on_heavy = strike(heavy, roundAlongMinusX(k_stopping, heavy, k_strike_mm_s));
    ASSERT_TRUE(on_heavy.round.live.should_despawn);
    EXPECT_LT(magnitude(on_heavy.dv), magnitude(on_light.dv));
    EXPECT_EQ(on_heavy.removed, expectedRemoved(k_stopping, heavy, on_heavy.closing));
    // Before each suit's own reduction, the heavy is asked for no less.
    EXPECT_GE(on_heavy.removed + suitOf(heavy).armor_damage_reduction,
              on_light.removed + suitOf(light).armor_damage_reduction);
}

TEST(DirectHitContactTest, AnOffCentreHitPushesSidewaysAwayFromThePassingSideAndLess) {
    PlayerState const light = agentAtOrigin(suit::SuitType::k_light);
    auto const half_radius = static_cast<Millimeters>(toMillimetersF64(suitOf(light).radius) / 2);
    Strike const head_on = strike(light, roundAlongMinusX(k_stopping, light, k_strike_mm_s));
    Strike const off =
        strike(light, roundAlongMinusX(k_stopping, light, k_strike_mm_s, half_radius));
    ASSERT_TRUE(off.round.live.should_despawn) << "setup: the off-centre round must connect";
    EXPECT_LT(off.dv.y, Speed{}) << "it passed on +y, so the agent is pushed toward -y";
    EXPECT_LT(off.dv.x, Speed{}) << "still pushed along the flight";
    EXPECT_LT(magnitude(off.dv), magnitude(head_on.dv));
    EXPECT_LE(off.removed, head_on.removed);
}

TEST(DirectHitContactTest, ATargetMovingTowardTheRoundTakesMoreAndOneMovingAwayLess) {
    Vec3<ExactSpeed> const toward{20'000 * mm / s, 0 * mm / s, 0 * mm / s};
    Vec3<ExactSpeed> const away{-20'000 * mm / s, 0 * mm / s, 0 * mm / s};
    PlayerState const rest = agentAtOrigin(suit::SuitType::k_light);
    PlayerState const coming = agentAtOrigin(suit::SuitType::k_light, toward);
    PlayerState const going = agentAtOrigin(suit::SuitType::k_light, away);
    Strike const at_rest = strike(rest, roundAlongMinusX(k_stopping, rest, k_strike_mm_s));
    Strike const closing = strike(coming, roundAlongMinusX(k_stopping, coming, k_strike_mm_s));
    Strike const fleeing = strike(going, roundAlongMinusX(k_stopping, going, k_strike_mm_s));
    ASSERT_TRUE(closing.round.live.should_despawn);
    ASSERT_TRUE(fleeing.round.live.should_despawn);
    EXPECT_GT(closing.removed, at_rest.removed);
    EXPECT_LT(fleeing.removed, at_rest.removed);
    EXPECT_GT(magnitude(closing.dv), magnitude(at_rest.dv));
    EXPECT_LT(magnitude(fleeing.dv), magnitude(at_rest.dv));
}

TEST(DirectHitContactTest, ATeammateWithFriendlyFireOffIsPushedUnhurtAndEmitsNoEvent) {
    PlayerState target = agentAtOrigin(suit::SuitType::k_light);
    target.spawn.team_id = 3;
    PlayerState firer = agentAtOrigin(suit::SuitType::k_light);
    firer.spawn.agent_id = k_owner;
    firer.spawn.team_id = 3;
    firer.live.body.position = Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};
    firer.live.body.prev_position = firer.live.body.position;
    ProjectileState round = roundAlongMinusX(k_stopping, target, k_strike_mm_s);
    round.spawn.owner_team = 3;
    Strike const hit = strike(target, round, /*friendly_fire=*/false, {firer});
    ASSERT_TRUE(hit.round.live.should_despawn);
    KilogramF64 const m = suitOf(target).mass;
    EXPECT_QUANTITY_NEAR(Speed{-directImpactImpulse(k_stopping, m, hit.closing) / m}, hit.dv.x,
                         2.0 * mm / s);
    EXPECT_EQ(hit.removed, 0);
    EXPECT_TRUE(hit.events.empty());
}

// direct_hit.hpp's one-shot contract, through the kernel: a fresh light survives a head-on
// shuriken L round just below the contract speed.
TEST(DirectHitContactTest, AFreshLightSurvivesAHeadOnHitJustBelowTheNoOneShotSpeed) {
    PlayerState light = agentAtOrigin(suit::SuitType::k_light);
    light.live.vitals.shield = k_shield_max_hitpoints;
    light.live.vitals.armor = suitOf(light).armor;
    std::int64_t const speed = mmPerSecond(k_no_one_shot_closing_speed) - 1;
    Strike const hit =
        strike(light, roundAlongMinusX(WeaponType::k_shuriken_launcher_l, light, speed));
    ASSERT_TRUE(hit.round.live.should_despawn) << "setup: the round must connect";
    ASSERT_GT(hit.removed, 0);
    EXPECT_LT(hit.removed, hitpointsOf(light));
}

// --- bouncing contacts -----------------------------------------------------------------------

TEST(DirectHitContactTest, ABouncingContactBelowTheSafeSpeedRemovesNothingAndStillBounces) {
    std::int64_t const speed = mmPerSecond(k_contact_safe_speed) - 1;
    for (WeaponType const w : {WeaponType::k_ball_launcher, WeaponType::k_mortar}) {
        PlayerState const light = agentAtOrigin(suit::SuitType::k_light);
        ProjectileState const round = roundAlongMinusX(w, light, speed);
        ASSERT_FALSE(contactRule(round, at(0)).armed && w == WeaponType::k_mortar)
            << "setup: the shell is unarmed";
        Strike const hit = strike(light, round);
        EXPECT_FALSE(hit.round.live.should_despawn) << static_cast<int>(w);
        EXPECT_GT(hit.round.live.velocity.x, 0 * mm / s)
            << "it bounced back " << static_cast<int>(w);
        EXPECT_EQ(hit.removed, 0) << static_cast<int>(w);
        EXPECT_TRUE(hit.events.empty()) << static_cast<int>(w);
    }
}

// The ball's nominal figures (direct_hit.hpp) are what the kernel does: a ball at its launch speed,
// head on into a light at rest, removes its bounce demand and pushes by its nominal impulse.
TEST(DirectHitContactTest, ABallAtLaunchSpeedOnARestingLightMatchesItsNominalContact) {
    constexpr WeaponType k_w = WeaponType::k_ball_launcher;
    ASSERT_TRUE(alwaysBouncesOffAgents(k_w));
    PlayerState const light = agentAtOrigin(suit::SuitType::k_light);
    std::int64_t const speed = mmPerSecond(Speed{weapon::describe(k_w).launch_speed});
    Strike const hit = strike(light, roundAlongMinusX(k_w, light, speed));
    ASSERT_FALSE(hit.round.live.should_despawn) << "setup: the ball bounces off";
    KilogramF64 const m = suitOf(light).mass;
    EXPECT_EQ(hit.removed, std::max<std::int64_t>(0, bounceContactHitpoints(k_w, m, hit.closing) -
                                                         suitOf(light).armor_damage_reduction));
    EXPECT_GT(hit.removed, 0);
    Speed const expected{-nominalDirectHitImpulse(k_w) / m};
    EXPECT_QUANTITY_NEAR(expected, hit.dv.x, 2.0 * mm / s);
    EXPECT_QUANTITY_NEAR(Speed{}, hit.dv.y, 2.0 * mm / s);
    EXPECT_QUANTITY_NEAR(Speed{}, hit.dv.z, 2.0 * mm / s);
}

// --- smoke: stepWorld --------------------------------------------------------------------------

constexpr std::uint64_t k_shooter = 1;

PlayerState freshLight(std::uint64_t id, Millimeters x) {
    PlayerState a = agentAtOrigin(suit::SuitType::k_light);
    a.spawn.agent_id = id;
    a.live.vitals.shield = k_shield_max_hitpoints;
    a.live.vitals.armor = suitOf(a).armor;
    a.live.body.position = Vec3Point<ExactLength>{x * mm, 0 * mm, 0 * mm};
    a.live.body.prev_position = a.live.body.position;
    return a;
}

WorldState shurikenDuel() {
    WorldState world;
    PlayerState shooter = freshLight(k_shooter, 0);
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    shooter.spawn.loadout.weapons[slot] = k_stopping;
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    shooter.live.slots.magazine_rounds[slot] = magazineRounds(k_stopping);
    world.agents = {shooter, freshLight(k_target, 10'000)};
    return world;
}

PlayerState const& agentById(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return a;
    }
    ADD_FAILURE() << "no agent " << id;
    return w.agents.front();
}

WorldInput shooterInput(WorldState const& world, bool fire) {
    PlayerState const& target = agentById(world, k_target);
    auto const mid = static_cast<Millimeters>(toMillimetersF64(suitOf(target).height) / 2);
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    in.controls.aim_target =
        target.live.body.position + Vec3<ExactLength>{0 * mm, 0 * mm, mid * mm};
    in.controls.fire_held = fire;
    in.intents.fire_pressed = fire;
    WorldInput input;
    input.agent_inputs = {in, PlayerInputState{}};
    return input;
}

TEST(DirectHitSmokeTest, AShurikenOnAStandingLightDealsAndPushesItsDirectHit) {
    GameMap const map = flatFloor();
    WorldState world = shurikenDuel();
    WorldState control = world;
    bool hit = false;
    for (int t = 0; t < 200 && !hit; ++t) {
        WorldState const before = world;
        WorldStepEvents events;
        world = stepWorld(before, shooterInput(before, t == 0), map, nullptr, &events);
        control = stepWorld(control, shooterInput(control, false), map, nullptr, nullptr);
        for (DamageEvent const& d : events.damage) {
            if (d.source_owner != k_shooter || d.target_agent != k_target) continue;
            hit = true;
            ProjectileState const* round = nullptr;
            for (ProjectileState const& p : before.projectiles) {
                if (p.spawn.owner == k_shooter) round = &p;
            }
            ASSERT_NE(round, nullptr) << "the round is in flight before the hit tick";
            // The muzzle sits above the aim point, so the round dips slightly; it strikes the
            // capsule's side, whose normal is horizontal: the normal closing speed is the round's
            // horizontal speed (the light is at rest).
            Speed const w_c = magnitude(
                Vec3<Speed>{Speed{round->live.velocity.x}, Speed{round->live.velocity.y}, Speed{}});
            PlayerState const& was = agentById(before, k_target);
            PlayerState const& now = agentById(world, k_target);
            KilogramF64 const m = suitOf(now).mass;
            std::int64_t const demand = directImpactHitpoints(k_stopping, m, w_c);
            std::int64_t const drop = hitpointsOf(was) - hitpointsOf(now);
            EXPECT_LE(drop, demand);
            EXPECT_GE(drop, demand - 1);
            Speed const dvx = Speed{now.live.body.velocity.x} -
                              Speed{agentById(control, k_target).live.body.velocity.x};
            Speed const expected{directImpactImpulse(k_stopping, m, w_c) / m};
            ASSERT_GT(expected, Speed{});
            EXPECT_QUANTITY_NEAR(expected, dvx, 2.0 * mm / s) << "pushed toward the far side";
            EXPECT_GT(now.live.vitals.armor, 0) << "a fresh light survives one shuriken";
        }
    }
    EXPECT_TRUE(hit) << "the shuriken must reach the light";
}

}  // namespace
}  // namespace unbound
