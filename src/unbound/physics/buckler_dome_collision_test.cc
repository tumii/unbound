/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// resolveProjectileCollisions with a blocking buckler's dome (projectile.hpp "Buckler dome"): a
// round crossing in front of the wielder beside the body stops on the dome's front cap and is paid
// by the buckler, whatever its direction; the owner grace, a start inside, the buckler down or in
// its setup, a path from behind, a bounce and the earliest-touch rule between two agents. No damage
// value or energy factor is written here.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "src/unbound/physics/buckler_dome_hit.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/buckler_dome.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr auto k_melee = static_cast<std::size_t>(InventorySlot::k_melee);
NanosecondI64 const k_tick = k_physics_tick_ns * ns;
TickPoint const k_deploy = tickFromNanos(1'000'000'000);
TickPoint const k_now = k_deploy + k_buckler_setup + k_tick * 5;
constexpr std::uint64_t k_wielder = 7;
constexpr std::uint64_t k_other = 8;
constexpr std::uint64_t k_shooter = 99;
WeaponType const k_gun = WeaponType::k_chaingun_m;

// An agent of `suit` at the origin looking along +x with its buckler raised at k_deploy
// (blocking at k_now), full armour, shield and energy.
PlayerState wielder(suit::SuitType suit) {
    PlayerState p;
    p.spawn.agent_id = k_wielder;
    p.spawn.suit_type = suit;
    p.spawn.loadout.weapons[k_melee] = WeaponType::k_buckler;
    p.live.melee.deployed = true;
    p.live.melee.deployed_at = k_deploy;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.last_damage = k_deploy - k_tick * 100;
    return p;
}

std::int64_t centreHeightMm(PlayerState const& p) {
    return static_cast<std::int64_t>(std::lround(bucklerCentreMm(p).z));
}

// The acceptance criteria's sideways offset: between the capsule's radius and the dome's.
std::int64_t lateralOffsetMm(suit::SuitType suit) {
    Length const capsule_r = suitCapsule(suit).radius_mm;
    Length const between = (capsule_r + bucklerDomeRadius(suit)) / 2.0;
    return static_cast<std::int64_t>(std::lround(MilliMeterF64(between).numerical_value_in(mm)));
}

// A long-armed round of `w` owned by k_shooter, swept this tick from `from` to `to` (mm).
ProjectileState roundOf(WeaponType w, Vec3<std::int64_t> from, Vec3<std::int64_t> to,
                        TickPoint spawned = k_now - k_tick * 500) {
    ProjectileState r;
    r.spawn.weapon = w;
    r.spawn.owner = k_shooter;
    r.spawn.id = 5;
    r.spawn.spawn_timestamp = spawned;
    r.live.prev_position = Vec3Point<ExactLength>{from.x * mm, from.y * mm, from.z * mm};
    r.live.position = Vec3Point<ExactLength>{to.x * mm, to.y * mm, to.z * mm};
    Vec3<std::int64_t> const d{to.x - from.x, to.y - from.y, to.z - from.z};
    // The tick's displacement over one tick, as a velocity.
    r.live.velocity = Vec3<ExactSpeed>{d.x * 100 * mm / s, d.y * 100 * mm / s, d.z * 100 * mm / s};
    return r;
}

struct Outcome {
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds;
    std::vector<DamageEvent> damage;
    std::vector<BucklerBlockEvent> blocks;
};

Outcome resolve(std::vector<PlayerState> agents, ProjectileState const& round,
                TickPoint now = k_now) {
    Outcome out;
    out.agents = std::move(agents);
    out.rounds = {round};
    resolveProjectileCollisions(&out.agents, now, &out.rounds, &out.damage, false, nullptr, {},
                                &out.blocks);
    return out;
}

// The lateral line of the acceptance criteria, at the capsule centre's height, from +x toward -x
// (`from_front`) or from -x toward +x.
ProjectileState lateralRound(PlayerState const& a, bool from_front = true) {
    std::int64_t const y = lateralOffsetMm(a.spawn.suit_type);
    std::int64_t const z = centreHeightMm(a);
    std::int64_t const x0 = from_front ? 4000 : -4000;
    return roundOf(k_gun, {x0, y, z}, {-x0, y, z});
}

Length distanceFromCentre(ProjectileState const& r, PlayerState const& a) {
    Vec3<double> const c = bucklerCentreMm(a);
    Vec3<MilliMeterF64> const d{MilliMeterF64(r.live.position.x) - c.x * mm,
                                MilliMeterF64(r.live.position.y) - c.y * mm,
                                MilliMeterF64(r.live.position.z) - c.z * mm};
    return magnitude(d);
}

void expectBlockedOnTheDome(PlayerState const& start, Outcome const& o, std::string_view what) {
    ASSERT_EQ(o.blocks.size(), 1U) << what;
    EXPECT_EQ(o.blocks[0].target_agent, k_wielder) << what;
    EXPECT_EQ(o.blocks[0].source_owner, k_shooter) << what;
    EXPECT_GT(o.blocks[0].absorbed, 0) << what;
    PlayerState const& a = o.agents[0];
    EXPECT_EQ(a.live.vitals.armor, start.live.vitals.armor) << what;
    EXPECT_EQ(a.live.vitals.shield, start.live.vitals.shield) << what;
    EXPECT_TRUE(o.damage.empty()) << what << ": a whole absorbed hit raises no DamageEvent";
    std::int32_t const spent = start.live.vitals.energy - a.live.vitals.energy;
    EXPECT_GT(spent, 0) << what;
    EXPECT_EQ(spent, bucklerBlock(o.blocks[0].absorbed, start.live.vitals.energy).energy_spent)
        << what;
}

TEST(BucklerDomeCollisionTest, ALateralRoundStopsOnTheDomeAndIsPaidInEnergyForEverySuit) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState const start = wielder(row.type);
        Outcome const o = resolve({start}, lateralRound(start));
        expectBlockedOnTheDome(start, o, row.name);
        ASSERT_EQ(o.rounds.size(), 1U) << row.name;
        EXPECT_TRUE(o.rounds[0].live.should_despawn) << row.name;
        Length const surface = bucklerDomeRadius(row.type) + projectileRadius(o.rounds[0], k_now);
        EXPECT_QUANTITY_NEAR(distanceFromCentre(o.rounds[0], start), surface, Length{1.0 * mm})
            << row.name;
    }
}

TEST(BucklerDomeCollisionTest, TheRoundStopsWhereSweptSphereDomeEntryTouches) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState const start = wielder(row.type);
        ProjectileState const r = lateralRound(start);
        Vec3<double> const c = bucklerCentreMm(start);
        Vec3<Length> const centre{Length{c.x * mm}, Length{c.y * mm}, Length{c.z * mm}};
        Vec3<Length> const from{Length{MilliMeterF64(r.live.prev_position.x)},
                                Length{MilliMeterF64(r.live.prev_position.y)},
                                Length{MilliMeterF64(r.live.prev_position.z)}};
        Vec3<Length> const to{Length{MilliMeterF64(r.live.position.x)},
                              Length{MilliMeterF64(r.live.position.y)},
                              Length{MilliMeterF64(r.live.position.z)}};
        std::optional<DomeEntry> const e =
            sweptSphereDomeEntry(from, to, Length{projectileRadius(r, k_now)}, centre, centre,
                                 bucklerDomeRadius(row.type), aimDirFromViewAngles(start));
        ASSERT_TRUE(e.has_value()) << row.name;
        Vec3<Length> const touch = from + (to - from) * e->t;
        Outcome const o = resolve({start}, r);
        EXPECT_QUANTITY_NEAR(Length{MilliMeterF64(o.rounds[0].live.position.x)}, touch.x,
                             Length{1.0 * mm})
            << row.name;
        EXPECT_QUANTITY_NEAR(Length{MilliMeterF64(o.rounds[0].live.position.y)}, touch.y,
                             Length{1.0 * mm})
            << row.name;
        EXPECT_QUANTITY_NEAR(Length{MilliMeterF64(o.rounds[0].live.position.z)}, touch.z,
                             Length{1.0 * mm})
            << row.name;
    }
}

// The direct-hit rule on a dome touch: n is the cap's outward normal, w = -dot(v_rel, n); the
// buckler absorbs directImpactHitpoints(weapon, mass, w) and the push is -n * impulse / mass.
TEST(BucklerDomeCollisionTest, ADomeHitsDamageAndPushFollowTheCapNormalsClosingSpeed) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState const start = wielder(row.type);
        ProjectileState const r = lateralRound(start);
        Vec3<double> const c = bucklerCentreMm(start);
        Vec3<Length> const centre{Length{c.x * mm}, Length{c.y * mm}, Length{c.z * mm}};
        Vec3<Length> const from{Length{MilliMeterF64(r.live.prev_position.x)},
                                Length{MilliMeterF64(r.live.prev_position.y)},
                                Length{MilliMeterF64(r.live.prev_position.z)}};
        Vec3<Length> const to{Length{MilliMeterF64(r.live.position.x)},
                              Length{MilliMeterF64(r.live.position.y)},
                              Length{MilliMeterF64(r.live.position.z)}};
        std::optional<DomeEntry> const e =
            sweptSphereDomeEntry(from, to, Length{projectileRadius(r, k_now)}, centre, centre,
                                 bucklerDomeRadius(row.type), aimDirFromViewAngles(start));
        ASSERT_TRUE(e.has_value()) << row.name;
        Vec3<Speed> const v{Speed{r.live.velocity.x}, Speed{r.live.velocity.y},
                            Speed{r.live.velocity.z}};
        Speed const w = -dot(v, e->normal);  // the agent is at rest
        ASSERT_GT(w, 0 * mm / s) << row.name << ": setup, the round closes on the cap";
        KilogramF64 const mass = row.mass;
        std::int32_t const hit = directImpactHitpoints(k_gun, mass, w);
        ASSERT_GT(hit, 0) << row.name;
        ASSERT_LT(hit * k_buckler_energy_per_hitpoint, start.live.vitals.energy)
            << row.name << ": setup, the pool covers the hit";
        Outcome const o = resolve({start}, r);
        ASSERT_EQ(o.blocks.size(), 1U) << row.name;
        EXPECT_EQ(o.blocks[0].absorbed, hit) << row.name;
        Speed const push{directImpactImpulse(k_gun, mass, w) / mass};
        Vec3<Speed> const dv{Speed{o.agents[0].live.body.velocity.x},
                             Speed{o.agents[0].live.body.velocity.y},
                             Speed{o.agents[0].live.body.velocity.z}};
        EXPECT_QUANTITY_NEAR(dv.x, Speed{-e->normal.x * push}, Speed{2.0 * mm / s}) << row.name;
        EXPECT_QUANTITY_NEAR(dv.y, Speed{-e->normal.y * push}, Speed{2.0 * mm / s}) << row.name;
        EXPECT_QUANTITY_NEAR(dv.z, Speed{-e->normal.z * push}, Speed{2.0 * mm / s}) << row.name;
    }
}

TEST(BucklerDomeCollisionTest, ARoundWhoseDirectionIsOutsideTheCoveredHalfIsStillBlocked) {
    // The round moves along +y and slightly away from the pole: -velocity points behind the
    // wielder, outside bucklerCovers, yet its first touch is the front cap.
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState const start = wielder(row.type);
        std::int64_t const z = centreHeightMm(start);
        std::int64_t const x = lateralOffsetMm(row.type);
        ProjectileState const r = roundOf(k_gun, {x, -4000, z}, {x + 200, 4000, z});
        Vec3<double> const toward_source{
            -static_cast<double>(r.live.velocity.x.numerical_value_in(mm / s)),
            -static_cast<double>(r.live.velocity.y.numerical_value_in(mm / s)), 0.0};
        ASSERT_FALSE(bucklerCovers(start, toward_source)) << row.name << ": test setup";
        Outcome const o = resolve({start}, r);
        expectBlockedOnTheDome(start, o, row.name);
        EXPECT_TRUE(o.rounds[0].live.should_despawn) << row.name;
    }
}

TEST(BucklerDomeCollisionTest, TheOwnersRoundFromInsideTheDomePassesOutWithoutASelfBlock) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState start = wielder(row.type);
        std::int64_t const z = centreHeightMm(start);
        // From in front of the capsule, inside the dome, outward along the pole.
        auto const x0 =
            static_cast<std::int64_t>(std::lround(
                MilliMeterF64(Length{suitCapsule(row.type).radius_mm}).numerical_value_in(mm))) +
            150;
        for (TickPoint const spawned : {k_now, k_now - k_tick * 500}) {
            ProjectileState r = roundOf(k_gun, {x0, 0, z}, {x0 + 4000, 0, z}, spawned);
            r.spawn.owner = k_wielder;
            Outcome const o = resolve({start}, r);
            EXPECT_TRUE(o.blocks.empty()) << row.name;
            EXPECT_TRUE(o.damage.empty()) << row.name;
            EXPECT_FALSE(o.rounds[0].live.should_despawn) << row.name;
            EXPECT_EQ(o.rounds[0].live.position.x, r.live.position.x) << row.name;
            EXPECT_EQ(o.agents[0].live.vitals.energy, start.live.vitals.energy) << row.name;
        }
    }
}

TEST(BucklerDomeCollisionTest, AnUnarmedBouncingRoundBouncesOffTheDomeAlongItsNormal) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState const start = wielder(row.type);
        std::int64_t const z = centreHeightMm(start);
        // Fresh (before its arm delay), flying along -x toward the pole: the cap's normal is +x.
        ProjectileState const r = roundOf(WeaponType::k_mortar, {4000, 0, z}, {0, 0, z}, k_now);
        ASSERT_FALSE(contactRule(r, k_now).armed) << row.name << ": setup, the shell is unarmed";
        Outcome const o = resolve({start}, r);
        ASSERT_EQ(o.rounds.size(), 1U) << row.name;
        EXPECT_FALSE(o.rounds[0].live.should_despawn) << row.name << ": an unarmed round bounces";
        EXPECT_GT(o.rounds[0].live.velocity.x, 0 * mm / s) << row.name;
        Vec3<double> const c = bucklerCentreMm(start);
        Length const surface = bucklerDomeRadius(row.type) + projectileRadius(r, k_now);
        EXPECT_GT(Length{MilliMeterF64(o.rounds[0].live.position.x) - c.x * mm},
                  surface - Length{1.0 * mm})
            << row.name << ": the round bounced at the dome's surface, not at the body";
    }
}

TEST(BucklerDomeCollisionTest, ARoundPassingADomeAndThenAnotherCapsuleHitsTheDome) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState const start = wielder(row.type);
        PlayerState other = wielder(row.type);
        other.spawn.agent_id = k_other;
        other.live.melee.deployed = false;
        std::int64_t const y = lateralOffsetMm(row.type);
        other.live.body.position = Vec3Point<ExactLength>{-2500 * mm, y * mm, 0 * mm};
        other.live.body.prev_position = other.live.body.position;
        std::int64_t const z = centreHeightMm(start);
        ProjectileState const r = roundOf(k_gun, {4000, y, z}, {-4000, y, z});

        // Setup: with the buckler down the round reaches the other agent.
        PlayerState down = start;
        down.live.melee.deployed = false;
        Outcome const reference = resolve({down, other}, r);
        ASSERT_FALSE(reference.damage.empty()) << row.name << ": the round hits the other agent";
        ASSERT_EQ(reference.damage[0].target_agent, k_other) << row.name;

        Outcome const o = resolve({start, other}, r);
        ASSERT_EQ(o.blocks.size(), 1U) << row.name;
        EXPECT_EQ(o.blocks[0].target_agent, k_wielder) << row.name;
        EXPECT_TRUE(o.damage.empty()) << row.name;
        EXPECT_EQ(o.agents[1].live.vitals.shield, other.live.vitals.shield) << row.name;
        EXPECT_EQ(o.agents[1].live.vitals.energy, other.live.vitals.energy) << row.name;
    }
}

void expectFliesPast(PlayerState const& start, ProjectileState const& r, TickPoint now,
                     std::string_view what) {
    Outcome const o = resolve({start}, r, now);
    EXPECT_TRUE(o.blocks.empty()) << what;
    EXPECT_TRUE(o.damage.empty()) << what;
    EXPECT_FALSE(o.rounds[0].live.should_despawn) << what;
    EXPECT_EQ(o.rounds[0].live.position.x, r.live.position.x) << what;
    EXPECT_EQ(o.agents[0].live.vitals.energy, start.live.vitals.energy) << what;
}

TEST(BucklerDomeCollisionTest, WithTheBucklerDownOrInItsSetupTheLateralRoundFliesPast) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState down = wielder(row.type);
        down.live.melee.deployed = false;
        expectFliesPast(down, lateralRound(down), k_now, row.name);
        PlayerState const raising = wielder(row.type);
        expectFliesPast(raising, lateralRound(raising), k_deploy + k_buckler_setup - k_tick,
                        row.name);
    }
}

TEST(BucklerDomeCollisionTest, TheLateralRoundFromBehindCrossesTheFlatFaceWithoutAHit) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState const start = wielder(row.type);
        expectFliesPast(start, lateralRound(start, /*from_front=*/false), k_now, row.name);
    }
}

}  // namespace
}  // namespace unbound
