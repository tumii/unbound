/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// buckler_block.hpp's applyFrontalDamage, branch by branch against applyDamage on a copy, and
// two of its call sites (applyExplosionForce's splash, applyShockwavePushes' part) with the
// buckler facing the source, turned away and absent. The factor and the setup are read from
// game/buckler.hpp, never written as literals.
#include "src/unbound/physics/buckler_block.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/shockwave.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr auto k_melee = static_cast<std::size_t>(InventorySlot::k_melee);
constexpr std::int32_t k_per_hp = k_buckler_energy_per_hitpoint;
NanosecondI64 const k_tick = k_physics_tick_ns * ns;
TickPoint const k_deploy = tickFromNanos(1'000'000'000);
TickPoint const k_now = k_deploy + k_buckler_setup + k_tick * 5;
Vec3<double> const k_front{1000.0, 0.0, 0.0};
Vec3<double> const k_behind{-1000.0, 0.0, 0.0};

// An agent of `suit` looking along +x with its buckler raised at k_deploy (blocking at k_now),
// full armour and shield, `energy` in its pool.
PlayerState blocker(suit::SuitType suit, std::int32_t energy) {
    PlayerState p;
    p.spawn.agent_id = 7;
    p.spawn.suit_type = suit;
    p.spawn.loadout.weapons[k_melee] = WeaponType::k_buckler;
    p.live.melee.deployed = true;
    p.live.melee.deployed_at = k_deploy;
    p.live.vitals.energy = energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.last_damage = k_deploy - k_tick * 100;
    return p;
}

// One hit for every suit (the shield is the same for all): it overflows the full shield, so the
// armour reduction shows in applyDamage's result.
std::int32_t hitOverShield() { return PlayerState{}.live.vitals.shield + 40; }

void expectSameVitals(PlayerState const& a, PlayerState const& b, std::string_view what) {
    EXPECT_EQ(a.live.vitals.shield, b.live.vitals.shield) << what;
    EXPECT_EQ(a.live.vitals.armor, b.live.vitals.armor) << what;
    EXPECT_EQ(a.live.vitals.last_damage, b.live.vitals.last_damage) << what;
}

// --- Branch 1: no damage, or a spawn-held body ---

TEST(ApplyFrontalDamageTest, ZeroAndNegativeDamageLeaveTheStateUntouched) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        for (std::int32_t const d : {0, -5}) {
            PlayerState const before = blocker(row.type, suit::describe(row.type).energy);
            PlayerState p = before;
            EXPECT_EQ(applyFrontalDamage(p, d, k_front, k_now).removed, 0) << row.name << " " << d;
            expectSameVitals(p, before, row.name);
            EXPECT_EQ(p.live.vitals.energy, before.live.vitals.energy) << row.name;
            EXPECT_TRUE(p.live.melee.deployed) << row.name;
        }
    }
}

TEST(ApplyFrontalDamageTest, ASpawnHeldBodyTakesNothingAndTheBucklerPaysNothing) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState before = blocker(row.type, suit::describe(row.type).energy);
        before.live.vitals.spawn_hold_remaining_ns = k_tick * 10;
        PlayerState p = before;
        EXPECT_EQ(applyFrontalDamage(p, 50, k_front, k_now).removed, 0) << row.name;
        expectSameVitals(p, before, row.name);
        EXPECT_EQ(p.live.vitals.energy, before.live.vitals.energy) << row.name;
        EXPECT_TRUE(p.live.melee.deployed) << row.name;
    }
}

// --- Branch 2: not blocking or not covered, exactly applyDamage ---

void expectPlainApplyDamage(PlayerState const& before, Vec3<double> const& toward, TickPoint now,
                            std::string_view what) {
    std::int32_t const d = hitOverShield();
    PlayerState plain = before;
    std::int32_t const expected = applyDamage(plain, d, now);
    ASSERT_GT(expected, 0) << what;
    PlayerState p = before;
    EXPECT_EQ(applyFrontalDamage(p, d, toward, now).removed, expected) << what;
    expectSameVitals(p, plain, what);
    EXPECT_EQ(p.live.vitals.energy, before.live.vitals.energy) << what;
    EXPECT_EQ(p.live.melee.deployed, before.live.melee.deployed) << what;
}

TEST(ApplyFrontalDamageTest, ABucklerDownIsPlainApplyDamage) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState p = blocker(row.type, suit::describe(row.type).energy);
        p.live.melee.deployed = false;
        expectPlainApplyDamage(p, k_front, k_now, row.name);
    }
}

TEST(ApplyFrontalDamageTest, DuringTheSetupIsPlainApplyDamage) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        expectPlainApplyDamage(blocker(row.type, suit::describe(row.type).energy), k_front,
                               k_deploy + k_buckler_setup - k_tick, row.name);
    }
}

TEST(ApplyFrontalDamageTest, FromBehindIsPlainApplyDamage) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        expectPlainApplyDamage(blocker(row.type, suit::describe(row.type).energy), k_behind, k_now,
                               row.name);
    }
}

TEST(ApplyFrontalDamageTest, OnTheBoundaryPlaneIsPlainApplyDamage) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        expectPlainApplyDamage(blocker(row.type, suit::describe(row.type).energy),
                               {0.0, 1000.0, 0.0}, k_now, row.name);
    }
}

TEST(ApplyFrontalDamageTest, AnotherMeleeWeaponDeployedIsPlainApplyDamage) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState p = blocker(row.type, suit::describe(row.type).energy);
        p.spawn.loadout.weapons[k_melee] = WeaponType::k_speed_lance;
        expectPlainApplyDamage(p, k_front, k_now, row.name);
    }
}

// --- Branch 3: covered and blocking ---

TEST(ApplyFrontalDamageTest, AFullPoolAbsorbsTheWholeHitAtTheFactor) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        std::int32_t const d = hitOverShield();
        PlayerState const before = blocker(row.type, d * k_per_hp + 1);
        PlayerState p = before;
        EXPECT_EQ(applyFrontalDamage(p, d, k_front, k_now).removed, 0) << row.name;
        EXPECT_EQ(p.live.vitals.energy, 1) << row.name;
        EXPECT_TRUE(p.live.melee.deployed) << row.name;
        expectSameVitals(p, before, row.name);
    }
}

TEST(ApplyFrontalDamageTest, APoolOfExactlyTheCostAbsorbsAllAndTheBucklerFalls) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        std::int32_t const d = hitOverShield();
        PlayerState const before = blocker(row.type, d * k_per_hp);
        PlayerState p = before;
        EXPECT_EQ(applyFrontalDamage(p, d, k_front, k_now).removed, 0) << row.name;
        EXPECT_EQ(p.live.vitals.energy, 0) << row.name;
        EXPECT_FALSE(p.live.melee.deployed) << row.name;
        expectSameVitals(p, before, row.name);
    }
}

// The overflow case: the pool pays floor(E / factor) hitpoints, the rest goes through applyDamage.
void expectOverflow(suit::SuitType suit, std::int32_t energy, std::string_view what) {
    std::int32_t const d = hitOverShield();
    PlayerState const before = blocker(suit, energy);
    std::int32_t const absorbed = energy / k_per_hp;
    PlayerState plain = before;
    std::int32_t const expected = applyDamage(plain, d - absorbed, k_now);
    PlayerState p = before;
    EXPECT_EQ(applyFrontalDamage(p, d, k_front, k_now).removed, expected)
        << what << " E=" << energy;
    EXPECT_EQ(p.live.vitals.energy, energy - absorbed * k_per_hp) << what << " E=" << energy;
    EXPECT_LT(p.live.vitals.energy, k_per_hp) << what;
    EXPECT_FALSE(p.live.melee.deployed) << what << " E=" << energy;
    expectSameVitals(p, plain, what);
    EXPECT_EQ(p.live.vitals.last_damage, std::optional<TickPoint>(k_now)) << what;
}

TEST(ApplyFrontalDamageTest, APoolOneShortOfTheCostOverflowsAndTheBucklerFalls) {
    for (suit::SuitDescription const& row : suit::k_suits)
        expectOverflow(row.type, hitOverShield() * k_per_hp - 1, row.name);
}

TEST(ApplyFrontalDamageTest, AnEmptyOrNearEmptyPoolAbsorbsNothingAndTheBucklerFalls) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        // energy / factor == 0: the whole hit lands as applyDamage lands it, the pool unchanged.
        for (std::int32_t const energy : {0, k_per_hp - 1})
            expectOverflow(row.type, energy, row.name);
    }
}

TEST(ApplyFrontalDamageTest, IsDeterministic) {
    PlayerState a = blocker(suit::SuitType::k_medium, 77);
    PlayerState b = a;
    FrontalDamage const ra = applyFrontalDamage(a, 90, k_front, k_now);
    FrontalDamage const rb = applyFrontalDamage(b, 90, k_front, k_now);
    EXPECT_EQ(ra.removed, rb.removed);
    EXPECT_EQ(ra.absorbed, rb.absorbed);
    EXPECT_EQ(ra.dropped, rb.dropped);
    EXPECT_EQ(a.live.vitals.energy, b.live.vitals.energy);
    EXPECT_EQ(a.live.melee.deployed, b.live.melee.deployed);
    expectSameVitals(a, b, "twin");
}

// --- The FrontalDamage fields: the buckler's share and whether it fell ---

void expectNothing(FrontalDamage const& r, std::string_view what) {
    EXPECT_EQ(r.removed, 0) << what;
    EXPECT_EQ(r.absorbed, 0) << what;
    EXPECT_FALSE(r.dropped) << what;
}

TEST(FrontalDamageTest, NoDamageOrASpawnHoldReportsNothing) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        for (std::int32_t const d : {0, -5}) {
            PlayerState p = blocker(row.type, 500);
            expectNothing(applyFrontalDamage(p, d, k_front, k_now), row.name);
        }
        PlayerState held = blocker(row.type, 500);
        held.live.vitals.spawn_hold_remaining_ns = k_tick * 10;
        expectNothing(applyFrontalDamage(held, 50, k_front, k_now), row.name);
    }
}

// Not blocking or not covered: the body share is applyDamage's, the buckler none, nothing falls.
void expectNoBlock(PlayerState const& before, Vec3<double> const& toward, TickPoint now,
                   std::string_view what) {
    std::int32_t const d = hitOverShield();
    PlayerState plain = before;
    std::int32_t const expected = applyDamage(plain, d, now);
    PlayerState p = before;
    FrontalDamage const r = applyFrontalDamage(p, d, toward, now);
    EXPECT_EQ(r.removed, expected) << what;
    EXPECT_EQ(r.absorbed, 0) << what;
    EXPECT_FALSE(r.dropped) << what;
}

TEST(FrontalDamageTest, NotBlockingOrNotCoveredAbsorbsNothingAndDropsNothing) {
    std::int32_t const e = hitOverShield() * k_per_hp * 2;
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState down = blocker(row.type, e);
        down.live.melee.deployed = false;
        expectNoBlock(down, k_front, k_now, row.name);
        expectNoBlock(blocker(row.type, e), k_front, k_deploy + k_buckler_setup - k_tick, row.name);
        expectNoBlock(blocker(row.type, e), k_behind, k_now, row.name);
        expectNoBlock(blocker(row.type, e), {0.5, 0.0, 0.0}, k_now, row.name);
    }
}

TEST(FrontalDamageTest, APoolAboveTheCostAbsorbsTheWholeHitAndStaysUp) {
    std::int32_t const d = hitOverShield();
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState p = blocker(row.type, d * k_per_hp + 1);
        FrontalDamage const r = applyFrontalDamage(p, d, k_front, k_now);
        EXPECT_EQ(r.absorbed, d) << row.name;
        EXPECT_EQ(r.removed, 0) << row.name;
        EXPECT_FALSE(r.dropped) << row.name;
        EXPECT_TRUE(p.live.melee.deployed) << row.name;
    }
}

TEST(FrontalDamageTest, APoolOfExactlyTheCostAbsorbsTheWholeHitAndDrops) {
    std::int32_t const d = hitOverShield();
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState p = blocker(row.type, d * k_per_hp);
        FrontalDamage const r = applyFrontalDamage(p, d, k_front, k_now);
        EXPECT_EQ(r.absorbed, d) << row.name;
        EXPECT_EQ(r.removed, 0) << row.name;
        EXPECT_TRUE(r.dropped) << row.name;
        EXPECT_EQ(p.live.vitals.energy, 0) << row.name;
        EXPECT_FALSE(p.live.melee.deployed) << row.name;
    }
}

TEST(FrontalDamageTest, APoolOneShortOfTheCostAbsorbsWhatItAffordsAndDrops) {
    std::int32_t const d = hitOverShield();
    std::int32_t const energy = d * k_per_hp - 1;
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState p = blocker(row.type, energy);
        FrontalDamage const r = applyFrontalDamage(p, d, k_front, k_now);
        EXPECT_EQ(r.absorbed, energy / k_per_hp) << row.name;
        EXPECT_LT(r.absorbed, d) << row.name;
        EXPECT_GT(r.removed, 0) << row.name << ": the rest reaches a body with shield";
        EXPECT_TRUE(r.dropped) << row.name;
        EXPECT_FALSE(p.live.melee.deployed) << row.name;
    }
}

TEST(FrontalDamageTest, APoolBelowOneHitpointsCostAbsorbsNothingAndDrops) {
    ASSERT_LT(1, k_per_hp) << "test setup: a pool of 1 is below one hitpoint's cost";
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState p = blocker(row.type, 1);
        FrontalDamage const r = applyFrontalDamage(p, hitOverShield(), k_front, k_now);
        EXPECT_EQ(r.absorbed, 0) << row.name;
        EXPECT_GT(r.removed, 0) << row.name;
        EXPECT_TRUE(r.dropped) << row.name;
        EXPECT_FALSE(p.live.melee.deployed) << row.name;
    }
}

TEST(FrontalDamageTest, TheAbsorbedHitpointsCostTheFactorInEnergy) {
    std::int32_t const d = hitOverShield();
    for (suit::SuitDescription const& row : suit::k_suits) {
        for (std::int32_t const energy : {d * k_per_hp + 7, d * k_per_hp, d * k_per_hp - 1}) {
            PlayerState p = blocker(row.type, energy);
            FrontalDamage const r = applyFrontalDamage(p, d, k_front, k_now);
            EXPECT_EQ(energy - p.live.vitals.energy, r.absorbed * k_per_hp)
                << row.name << " E=" << energy;
        }
    }
}

// --- Emitter: applyExplosionForce's block_out for one's own splash ---

TEST(BucklerBlockOutTest, AnOwnSplashOnAFacingBucklerCreditsTheWielder) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState const start = blocker(row.type, suit::describe(row.type).energy);
        Explosion explosion;
        explosion.source_weapon = WeaponType::k_grenade_bouncy_explosive;
        explosion.spawn_timestamp = k_now;
        explosion.position = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm};
        std::vector<PlayerState> agents{start};
        std::vector<ProjectileState> projectiles;
        std::vector<DamageEvent> damage;
        std::vector<BucklerBlockEvent> blocks;
        applyExplosionForce(explosion, 400'000.0 * kg * mm / s, 30.0,
                            /*source_owner=*/start.spawn.agent_id, start.spawn.team_id, &agents,
                            &projectiles, &damage, /*friendly_fire=*/false, nullptr, nullptr,
                            &blocks);
        ASSERT_EQ(blocks.size(), 1U) << row.name;
        EXPECT_EQ(blocks[0].source_owner, start.spawn.agent_id) << row.name;
        EXPECT_EQ(blocks[0].target_agent, start.spawn.agent_id) << row.name;
        EXPECT_EQ(blocks[0].weapon, explosion.source_weapon) << row.name;
        EXPECT_GT(blocks[0].absorbed, 0) << row.name;
        EXPECT_EQ(start.live.vitals.energy - agents[0].live.vitals.energy,
                  blocks[0].absorbed * k_per_hp)
            << row.name;
    }
}

// --- Call site: applyExplosionForce's splash ---

enum class Guard { k_none, k_facing, k_away };

// `guard` k_none: the buckler down; k_away: looking along -x, away from the blast.
PlayerState guarded(suit::SuitType suit, Guard guard) {
    PlayerState p = blocker(suit, suit::describe(suit).energy);
    p.live.melee.deployed = guard != Guard::k_none;
    if (guard == Guard::k_away) p.live.look.view_yaw = yawToQuantum(std::numbers::pi);
    return p;
}

struct Outcome {
    PlayerState agent;
    std::vector<DamageEvent> events;
};

Outcome splash(suit::SuitType suit, Guard guard) {
    Explosion explosion;
    explosion.source_weapon = WeaponType::k_grenade_bouncy_explosive;
    explosion.spawn_timestamp = k_now;
    explosion.position = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm};
    std::vector<PlayerState> agents{guarded(suit, guard)};
    std::vector<ProjectileState> projectiles;
    Outcome out;
    applyExplosionForce(explosion, 400'000.0 * kg * mm / s, 30.0, /*source_owner=*/99,
                        /*source_team=*/0, &agents, &projectiles, &out.events);
    out.agent = agents[0];
    return out;
}

void expectFacingPaysAndAwayMatchesNone(Outcome const& none, Outcome const& facing,
                                        Outcome const& away, std::string_view what) {
    ASSERT_LT(none.agent.live.vitals.shield, PlayerState{}.live.vitals.shield)
        << what << ": the hit reaches the shield without a buckler";
    ASSERT_GT(none.agent.live.vitals.shield, 0) << what << ": setup, the shield is not broken";
    ASSERT_EQ(none.agent.live.vitals.armor, suit::describe(none.agent.spawn.suit_type).armor)
        << what << ": setup, no armour reduction in play";
    ASSERT_FALSE(none.events.empty()) << what;

    // Facing: shield and armour untouched, the pool pays, no event, the buckler stays up.
    EXPECT_EQ(facing.agent.live.vitals.shield, PlayerState{}.live.vitals.shield) << what;
    EXPECT_EQ(facing.agent.live.vitals.armor,
              guarded(facing.agent.spawn.suit_type, Guard::k_facing).live.vitals.armor)
        << what;
    std::int32_t const full = suit::describe(facing.agent.spawn.suit_type).energy;
    std::int32_t const removed = PlayerState{}.live.vitals.shield - none.agent.live.vitals.shield;
    EXPECT_EQ(facing.agent.live.vitals.energy, full - removed * k_per_hp) << what;
    EXPECT_TRUE(facing.agent.live.melee.deployed) << what;
    EXPECT_TRUE(facing.events.empty()) << what;

    // Away: as without the buckler, the pool untouched.
    EXPECT_EQ(away.agent.live.vitals.shield, none.agent.live.vitals.shield) << what;
    EXPECT_EQ(away.agent.live.vitals.armor, none.agent.live.vitals.armor) << what;
    EXPECT_EQ(away.agent.live.vitals.energy, full) << what;
    EXPECT_EQ(away.events.size(), none.events.size()) << what;

    // The push is the same in all three.
    for (Outcome const* o : {&facing, &away}) {
        EXPECT_QUANTITY_EQ(o->agent.live.body.velocity.x, none.agent.live.body.velocity.x) << what;
        EXPECT_QUANTITY_EQ(o->agent.live.body.velocity.y, none.agent.live.body.velocity.y) << what;
        EXPECT_QUANTITY_EQ(o->agent.live.body.velocity.z, none.agent.live.body.velocity.z) << what;
    }
}

TEST(BucklerCallSiteTest, SplashFacingIsPaidInEnergyAwayLandsAsWithout) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        expectFacingPaysAndAwayMatchesNone(splash(row.type, Guard::k_none),
                                           splash(row.type, Guard::k_facing),
                                           splash(row.type, Guard::k_away), row.name);
    }
}

// --- Call site: a shockwave part ---

// A boom blaster part swept along +x from x=-1000 to x=0 at the agent's capsule centre height,
// the agent's feet at x=100: the part comes from -x, so the agent faces it at yaw half a turn.
Outcome shockPart(suit::SuitType suit, Guard guard) {
    PlayerState a = guarded(suit, guard);
    // Facing the part means looking along -x; away means +x.
    a.live.look.view_yaw = yawToQuantum(guard == Guard::k_away ? 0.0 : std::numbers::pi);
    a.live.body.position = Vec3Point<ExactLength>{100 * mm, 0 * mm, 0 * mm};
    a.live.body.prev_position = a.live.body.position;
    auto const centre_mm = static_cast<std::int64_t>(bucklerCentreMm(a).z);
    ProjectileState part;
    part.spawn.id = 1;
    part.spawn.owner = 50;
    part.spawn.weapon = WeaponType::k_boom_blaster;
    part.spawn.spawn_timestamp = k_now;
    part.live.prev_position = Vec3Point<ExactLength>{-1000 * mm, 0 * mm, centre_mm * mm};
    part.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, centre_mm * mm};
    part.live.velocity = Vec3<ExactSpeed>{69'444 * mm / s, 0 * mm / s, 0 * mm / s};
    std::vector<ProjectileState> parts{part};
    std::vector<PlayerState> agents{a};
    Outcome out;
    std::vector<PlantedFlagPush> planted;
    applyShockwavePushes(parts, agents, std::span<FlagState const>{}, SessionRules{}, k_now, {}, {},
                         out.events, planted);
    out.agent = agents[0];
    return out;
}

TEST(BucklerCallSiteTest, ShockwavePartFacingIsPaidInEnergyAwayLandsAsWithout) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        Outcome const none = shockPart(row.type, Guard::k_none);
        ASSERT_GT(none.agent.live.body.velocity.x, 0 * mm / s) << row.name << ": the part hits";
        expectFacingPaysAndAwayMatchesNone(none, shockPart(row.type, Guard::k_facing),
                                           shockPart(row.type, Guard::k_away), row.name);
    }
}

// --- Call site: resolveProjectileCollisions' direct hit ---

// A round of `w` flying along -x, swept this tick from 3 m out to the agent's capsule centre, the
// agent at the origin looking along +x (facing), along -x (away) or with the buckler down.
Outcome directHit(suit::SuitType suit, Guard guard, WeaponType w) {
    std::vector<PlayerState> agents{guarded(suit, guard)};
    auto const centre_mm = static_cast<std::int64_t>(bucklerCentreMm(agents[0]).z);
    ProjectileState round;
    round.spawn.weapon = w;
    round.spawn.owner = 99;
    round.spawn.id = 5;
    round.spawn.spawn_timestamp = k_now - k_tick * 500;  // long armed
    round.live.prev_position = Vec3Point<ExactLength>{3000 * mm, 0 * mm, centre_mm * mm};
    round.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, centre_mm * mm};
    round.live.velocity = Vec3<ExactSpeed>{-10'000 * mm / s, 0 * mm / s, 0 * mm / s};
    std::vector<ProjectileState> rounds{round};
    Outcome out;
    resolveProjectileCollisions(&agents, k_now, &rounds, &out.events);
    out.agent = agents[0];
    return out;
}

void expectSamePush(Outcome const& a, Outcome const& b, std::string_view what) {
    EXPECT_QUANTITY_EQ(a.agent.live.body.velocity.x, b.agent.live.body.velocity.x) << what;
    EXPECT_QUANTITY_EQ(a.agent.live.body.velocity.y, b.agent.live.body.velocity.y) << what;
    EXPECT_QUANTITY_EQ(a.agent.live.body.velocity.z, b.agent.live.body.velocity.z) << what;
}

TEST(BucklerCallSiteTest, DirectHitFacingIsPaidInEnergyAwayLandsAsWithout) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        WeaponType const w = WeaponType::k_pistol;
        expectFacingPaysAndAwayMatchesNone(directHit(row.type, Guard::k_none, w),
                                           directHit(row.type, Guard::k_facing, w),
                                           directHit(row.type, Guard::k_away, w), row.name);
    }
}

// A shock throwable's direct hit: the buckler takes the hitpoints, but the overcharge and the
// forced flag drop's event (amount 0) are the same as without it, and so is the push.
TEST(BucklerCallSiteTest, AnAbsorbedShockDirectHitStillOverchargesAndRaisesItsFlagDropEvent) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        WeaponType const w = WeaponType::k_grenade_impact_shock;
        Outcome const none = directHit(row.type, Guard::k_none, w);
        Outcome const facing = directHit(row.type, Guard::k_facing, w);
        ASSERT_GT(none.agent.live.vitals.overcharge_remaining_ns, 0 * ns) << row.name << ": setup";
        ASSERT_EQ(none.events.size(), 1U) << row.name;
        ASSERT_NE(none.events[0].flag_drop, FlagDropKind::k_none) << row.name << ": setup";
        PlayerState const start = guarded(row.type, Guard::k_facing);

        EXPECT_EQ(facing.agent.live.vitals.shield, start.live.vitals.shield) << row.name;
        EXPECT_EQ(facing.agent.live.vitals.armor, start.live.vitals.armor) << row.name;
        EXPECT_LT(facing.agent.live.vitals.energy, start.live.vitals.energy) << row.name;
        EXPECT_TRUE(facing.agent.live.melee.deployed) << row.name;
        EXPECT_EQ(facing.agent.live.vitals.overcharge_remaining_ns,
                  none.agent.live.vitals.overcharge_remaining_ns)
            << row.name;
        ASSERT_EQ(facing.events.size(), 1U) << row.name << ": the flag drop still raises its event";
        EXPECT_EQ(facing.events[0].amount, 0) << row.name;
        EXPECT_EQ(facing.events[0].flag_drop, none.events[0].flag_drop) << row.name;
        expectSamePush(facing, none, row.name);
    }
}

// --- Call site: a shock splash ---

Outcome shockSplash(suit::SuitType suit, Guard guard) {
    Explosion explosion;
    explosion.source_weapon = WeaponType::k_grenade_impact_shock;
    explosion.spawn_timestamp = k_now;
    explosion.position = Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm};
    std::vector<PlayerState> agents{guarded(suit, guard)};
    std::vector<ProjectileState> projectiles;
    Outcome out;
    applyExplosionForce(explosion, 100'000.0 * kg * mm / s, 0.0, /*source_owner=*/99,
                        /*source_team=*/0, &agents, &projectiles, &out.events);
    out.agent = agents[0];
    return out;
}

TEST(BucklerCallSiteTest, AnAbsorbedShockSplashStillOverchargesWithNoEvent) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        Outcome const none = shockSplash(row.type, Guard::k_none);
        Outcome const facing = shockSplash(row.type, Guard::k_facing);
        ASSERT_GT(none.agent.live.vitals.overcharge_remaining_ns, 0 * ns) << row.name << ": setup";
        ASSERT_FALSE(none.events.empty()) << row.name << ": setup, the splash hurts";
        PlayerState const start = guarded(row.type, Guard::k_facing);
        EXPECT_EQ(facing.agent.live.vitals.shield, start.live.vitals.shield) << row.name;
        EXPECT_EQ(facing.agent.live.vitals.armor, start.live.vitals.armor) << row.name;
        EXPECT_LT(facing.agent.live.vitals.energy, start.live.vitals.energy) << row.name;
        EXPECT_TRUE(facing.agent.live.melee.deployed) << row.name;
        EXPECT_EQ(facing.agent.live.vitals.overcharge_remaining_ns,
                  none.agent.live.vitals.overcharge_remaining_ns)
            << row.name;
        EXPECT_TRUE(facing.events.empty()) << row.name;
        expectSamePush(facing, none, row.name);
    }
}

}  // namespace
}  // namespace unbound
