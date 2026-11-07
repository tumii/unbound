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

// A hit that overflows the full shield, so the armour reduction shows in applyDamage's result.
std::int32_t damageOf(suit::SuitType /*suit*/) { return PlayerState{}.live.vitals.shield + 40; }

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
            EXPECT_EQ(applyFrontalDamage(p, d, k_front, k_now), 0) << row.name << " " << d;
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
        EXPECT_EQ(applyFrontalDamage(p, 50, k_front, k_now), 0) << row.name;
        expectSameVitals(p, before, row.name);
        EXPECT_EQ(p.live.vitals.energy, before.live.vitals.energy) << row.name;
        EXPECT_TRUE(p.live.melee.deployed) << row.name;
    }
}

// --- Branch 2: not blocking or not covered, exactly applyDamage ---

void expectPlainApplyDamage(PlayerState const& before, Vec3<double> const& toward, TickPoint now,
                            std::string_view what) {
    std::int32_t const d = damageOf(before.spawn.suit_type);
    PlayerState plain = before;
    std::int32_t const expected = applyDamage(plain, d, now);
    ASSERT_GT(expected, 0) << what;
    PlayerState p = before;
    EXPECT_EQ(applyFrontalDamage(p, d, toward, now), expected) << what;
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
        std::int32_t const d = damageOf(row.type);
        PlayerState const before = blocker(row.type, d * k_per_hp + 1);
        PlayerState p = before;
        EXPECT_EQ(applyFrontalDamage(p, d, k_front, k_now), 0) << row.name;
        EXPECT_EQ(p.live.vitals.energy, 1) << row.name;
        EXPECT_TRUE(p.live.melee.deployed) << row.name;
        expectSameVitals(p, before, row.name);
    }
}

TEST(ApplyFrontalDamageTest, APoolOfExactlyTheCostAbsorbsAllAndTheBucklerFalls) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        std::int32_t const d = damageOf(row.type);
        PlayerState const before = blocker(row.type, d * k_per_hp);
        PlayerState p = before;
        EXPECT_EQ(applyFrontalDamage(p, d, k_front, k_now), 0) << row.name;
        EXPECT_EQ(p.live.vitals.energy, 0) << row.name;
        EXPECT_FALSE(p.live.melee.deployed) << row.name;
        expectSameVitals(p, before, row.name);
    }
}

// The overflow case: the pool pays floor(E / factor) hitpoints, the rest goes through applyDamage.
void expectOverflow(suit::SuitType suit, std::int32_t energy, std::string_view what) {
    std::int32_t const d = damageOf(suit);
    PlayerState const before = blocker(suit, energy);
    std::int32_t const absorbed = energy / k_per_hp;
    PlayerState plain = before;
    std::int32_t const expected = applyDamage(plain, d - absorbed, k_now);
    PlayerState p = before;
    EXPECT_EQ(applyFrontalDamage(p, d, k_front, k_now), expected) << what << " E=" << energy;
    EXPECT_EQ(p.live.vitals.energy, energy - absorbed * k_per_hp) << what << " E=" << energy;
    EXPECT_LT(p.live.vitals.energy, k_per_hp) << what;
    EXPECT_FALSE(p.live.melee.deployed) << what << " E=" << energy;
    expectSameVitals(p, plain, what);
    EXPECT_EQ(p.live.vitals.last_damage, std::optional<TickPoint>(k_now)) << what;
}

TEST(ApplyFrontalDamageTest, APoolOneShortOfTheCostOverflowsAndTheBucklerFalls) {
    for (suit::SuitDescription const& row : suit::k_suits)
        expectOverflow(row.type, damageOf(row.type) * k_per_hp - 1, row.name);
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
    EXPECT_EQ(applyFrontalDamage(a, 90, k_front, k_now), applyFrontalDamage(b, 90, k_front, k_now));
    EXPECT_EQ(a.live.vitals.energy, b.live.vitals.energy);
    expectSameVitals(a, b, "twin");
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

}  // namespace
}  // namespace unbound
