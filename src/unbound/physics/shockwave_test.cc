/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// applyShockwavePushes and shockwavePushDirection (physics/shockwave.hpp) against their contract:
// who a part pushes, how hard, in which direction, at most once per part, and the damage
// each push deals.

#include "src/unbound/physics/shockwave.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/late_action.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr WeaponType k_w = WeaponType::k_boom_blaster;
constexpr std::uint64_t k_shooter = 50;
constexpr suit::SuitType k_suit = suit::SuitType::k_medium;

TickPoint now() { return tickFromNanos(2'000'000'000); }

std::int32_t centreHeightMm() { return suit::describe(k_suit).height.numerical_value_in(mm) / 2; }

PlayerState agentAt(std::uint64_t id, std::int32_t x_mm, std::int32_t y_mm = 0,
                    std::uint8_t team = 0) {
    PlayerState a;
    a.spawn.agent_id = id;
    a.spawn.team_id = team;
    a.spawn.suit_type = k_suit;
    a.live.vitals.armor = 1'000;
    a.live.vitals.shield = 0;
    a.live.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, 0 * mm};
    a.live.body.prev_position = a.live.body.position;
    return a;
}

// A part spawned this tick at `now()`, swept along +x from x0 to x1 at the capsule centre height.
ProjectileState partSweeping(std::int32_t x0_mm, std::int32_t x1_mm, std::uint64_t id = 1,
                             std::int32_t y_mm = 0) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = k_shooter;
    p.spawn.weapon = k_w;
    p.spawn.spawn_timestamp = now();
    p.live.prev_position = Vec3Point<ExactLength>{x0_mm * mm, y_mm * mm, centreHeightMm() * mm};
    p.live.position = Vec3Point<ExactLength>{x1_mm * mm, y_mm * mm, centreHeightMm() * mm};
    p.live.velocity = Vec3<ExactSpeed>{69'444 * mm / s, 0 * mm / s, 0 * mm / s};
    return p;
}

struct PushOutput {
    std::vector<DamageEvent> damage;
    std::vector<PlantedFlagPush> planted;
};

PushOutput push(std::vector<ProjectileState>& parts, std::vector<PlayerState>& agents,
                SessionRules const& rules = {}) {
    PushOutput r;
    applyShockwavePushes(parts, agents, std::span<FlagState const>{}, rules, now(), {}, {},
                         r.damage, r.planted);
    return r;
}

auto onePartsDv(ProjectileState const& p) {
    return shockwavePush(p, now()) / suit::describe(k_suit).mass;
}

void expectStill(PlayerState const& a) {
    EXPECT_QUANTITY_EQ(0 * mm / s, a.live.body.velocity.x);
    EXPECT_QUANTITY_EQ(0 * mm / s, a.live.body.velocity.y);
    EXPECT_QUANTITY_EQ(0 * mm / s, a.live.body.velocity.z);
}

}  // namespace

TEST(ShockwavePushDirectionTest, DeadAheadIsAlongTheVelocity) {
    Vec3d const d = shockwavePushDirection({2.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {5.0, 0.0, 0.0});
    EXPECT_NEAR(d.x, 1.0, 1e-12);
    EXPECT_NEAR(d.y, 0.0, 1e-12);
    EXPECT_NEAR(d.z, 0.0, 1e-12);
}

TEST(ShockwavePushDirectionTest, OffAxisTiltsOutwardAndIsUnit) {
    Vec3d const d = shockwavePushDirection({2.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {1.0, 1.0, 0.0});
    EXPECT_GT(d.x, 0.0);
    EXPECT_GT(d.y, 0.0);
    EXPECT_NEAR(std::hypot(d.x, d.y, d.z), 1.0, 1e-12);
    Vec3d const other = shockwavePushDirection({2.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {1.0, -1.0, 0.0});
    EXPECT_LT(other.y, 0.0);
}

TEST(ShockwavePushDirectionTest, TargetAtTheCentreOrBehindCancellingFallsBackToTheVelocity) {
    Vec3d const at_centre =
        shockwavePushDirection({0.0, 3.0, 0.0}, {1.0, 1.0, 1.0}, {1.0, 1.0, 1.0});
    EXPECT_NEAR(at_centre.y, 1.0, 1e-12);
    Vec3d const behind = shockwavePushDirection({0.0, 3.0, 0.0}, {0.0, 0.0, 0.0}, {0.0, -4.0, 0.0});
    EXPECT_NEAR(behind.y, 1.0, 1e-12);
    Vec3d const zero = shockwavePushDirection({0.0, 0.0, 0.0}, {1.0, 1.0, 1.0}, {1.0, 1.0, 1.0});
    EXPECT_EQ(zero.x, 0.0);
    EXPECT_EQ(zero.y, 0.0);
    EXPECT_EQ(zero.z, 0.0);
}

TEST(ApplyShockwavePushesTest, OnePartPushesAnAgentDeadAheadByItsShareOnceAndRecordsIt) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    push(parts, agents);
    EXPECT_QUANTITY_NEAR(onePartsDv(parts[0]), agents[0].live.body.velocity.x, 1.0 * mm / s);
    EXPECT_QUANTITY_EQ(0 * mm / s, agents[0].live.body.velocity.y);
    EXPECT_QUANTITY_EQ(0 * mm / s, agents[0].live.body.velocity.z);
    ASSERT_EQ(parts[0].live.shockwave_hits.agent_count, 1);
    EXPECT_EQ(parts[0].live.shockwave_hits.agents[0], 7U);

    Vec3<ExactSpeed> const once = agents[0].live.body.velocity;
    push(parts, agents);
    EXPECT_QUANTITY_EQ(once.x, agents[0].live.body.velocity.x);
    EXPECT_EQ(parts[0].live.shockwave_hits.agent_count, 1);
}

TEST(ApplyShockwavePushesTest, AllSevenPartsAtTheMuzzlePushThePeakInTotal) {
    std::vector<ProjectileState> parts;
    for (std::uint64_t k = 0; k < 7; ++k) parts.push_back(partSweeping(-1000, 0, k + 1));
    std::vector<PlayerState> agents{agentAt(7, 0)};
    push(parts, agents);
    EXPECT_QUANTITY_NEAR(
        extension<weapon::Shockwave>(k_w)->peak_impulse / suit::describe(k_suit).mass,
        agents[0].live.body.velocity.x, 7.0 * mm / s);
}

TEST(ApplyShockwavePushesTest, AnAgentOutsideTheSweepIsUntouched) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents{agentAt(7, 0, 20'000)};
    push(parts, agents);
    expectStill(agents[0]);
    EXPECT_EQ(parts[0].live.shockwave_hits.agent_count, 0);
}

TEST(ApplyShockwavePushesTest, OffAxisAgentIsPushedForwardAndOutward) {
    std::int32_t const r = suit::describe(k_suit).radius.numerical_value_in(mm);
    // The capsule's side just inside the start radius of the line.
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents{agentAt(7, 0, r + 50)};
    push(parts, agents);
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
    EXPECT_GT(agents[0].live.body.velocity.y, 0 * mm / s);
}

TEST(ApplyShockwavePushesTest, OwnerIsSkippedUntilThePartHasBounced) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents{agentAt(k_shooter, 0)};
    push(parts, agents);
    expectStill(agents[0]);

    parts[0].live.shockwave_hits.bounces = 1;
    push(parts, agents);
    EXPECT_QUANTITY_NEAR(onePartsDv(parts[0]), agents[0].live.body.velocity.x, 1.0 * mm / s);
    Vec3<ExactSpeed> const once = agents[0].live.body.velocity;
    push(parts, agents);
    EXPECT_QUANTITY_EQ(once.x, agents[0].live.body.velocity.x);
}

TEST(ApplyShockwavePushesTest, TeammateIsPushedWithFriendlyFireOffAndLosesNoHitpoints) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    parts[0].spawn.owner_team = 1;
    std::vector<PlayerState> agents{agentAt(7, 0, 0, 1)};
    agents[0].live.vitals.shield = 100;
    SessionRules rules;
    rules.friendly_fire = false;
    PushOutput const r = push(parts, agents, rules);
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000);
    EXPECT_EQ(agents[0].live.vitals.shield, 100);
    EXPECT_TRUE(r.damage.empty());
}

TEST(ApplyShockwavePushesTest, APushDealsItsBluntHitpointsShieldFirst) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    std::int32_t const shield = 5;
    agents[0].live.vitals.shield = shield;
    SessionRules const rules;
    MomentumF64 const j = shockwavePush(parts[0], now());
    auto const expected = static_cast<std::int32_t>(std::llround(bluntHitpoints(j)));
    ASSERT_GT(expected, shield);
    PushOutput const r = push(parts, agents, rules);
    EXPECT_EQ(agents[0].live.vitals.shield, 0);
    std::int32_t const reduction = suit::describe(k_suit).armor_damage_reduction;
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000 - (expected - shield - reduction));
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_EQ(r.damage[0].source_owner, k_shooter);
    EXPECT_EQ(r.damage[0].target_agent, 7U);
    EXPECT_EQ(r.damage[0].amount, expected - reduction);
    EXPECT_EQ(r.damage[0].source, DamageSource::k_projectile);
    EXPECT_EQ(r.damage[0].weapon, k_w);
    EXPECT_EQ(r.damage[0].projectile_id, parts[0].spawn.id) << "the shockwave part's id";
    EXPECT_EQ(r.damage[0].flag_drop, FlagDropKind::k_none);
    EXPECT_FALSE(r.damage[0].midair);
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
}

namespace {
std::int32_t bluntDamageOf(MomentumF64 j) {
    return static_cast<std::int32_t>(std::llround(bluntHitpoints(j)));
}
}  // namespace

TEST(ApplyShockwavePushesTest, TheHeavyTakesTheSameBluntShareLessItsOwnArmorReduction) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    agents[0].spawn.suit_type = suit::SuitType::k_heavy;
    std::int32_t const expected = bluntDamageOf(shockwavePush(parts[0], now()));
    std::int32_t const reduction = suit::describe(suit::SuitType::k_heavy).armor_damage_reduction;
    ASSERT_GT(expected, reduction);
    PushOutput const r = push(parts, agents);
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_EQ(r.damage[0].target_agent, 7U);
    EXPECT_EQ(r.damage[0].amount, expected - reduction);
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000 - (expected - reduction));
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
}

TEST(ApplyShockwavePushesTest, TeammateWithFriendlyFireOnTakesThePushDamageAndIsPushed) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    parts[0].spawn.owner_team = 1;
    std::vector<PlayerState> agents{agentAt(7, 0, 0, 1)};
    SessionRules rules;
    rules.friendly_fire = true;
    std::int32_t const expected = bluntDamageOf(shockwavePush(parts[0], now())) -
                                  suit::describe(k_suit).armor_damage_reduction;
    ASSERT_GT(expected, 0);
    PushOutput const r = push(parts, agents, rules);
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000 - expected);
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_EQ(r.damage[0].target_agent, 7U);
    EXPECT_EQ(r.damage[0].amount, expected);
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
}

TEST(ApplyShockwavePushesTest, TheShootersOwnReboundDamagesItEvenWithFriendlyFireOff) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    parts[0].live.shockwave_hits.bounces = 1;
    std::vector<PlayerState> agents{agentAt(k_shooter, 0)};
    SessionRules rules;
    rules.friendly_fire = false;
    std::int32_t const expected = bluntDamageOf(shockwavePush(parts[0], now())) -
                                  suit::describe(k_suit).armor_damage_reduction;
    ASSERT_GT(expected, 0);
    PushOutput const r = push(parts, agents, rules);
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000 - expected);
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_EQ(r.damage[0].source_owner, k_shooter);
    EXPECT_EQ(r.damage[0].target_agent, k_shooter);
    EXPECT_EQ(r.damage[0].amount, expected);
}

TEST(ApplyShockwavePushesTest,
     AShieldThatAbsorbsTheWholePushDamageLeavesArmorAndReportsShieldBlocked) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    std::int32_t const expected = bluntDamageOf(shockwavePush(parts[0], now()));
    ASSERT_GT(expected, 0);
    std::int32_t const shield = expected + 10;
    agents[0].live.vitals.shield = shield;
    PushOutput const r = push(parts, agents);
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000);
    EXPECT_EQ(agents[0].live.vitals.shield, shield - expected);
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_EQ(r.damage[0].amount, expected);
    EXPECT_TRUE(r.damage[0].shield_blocked);
}

// A part late in its flight still pushes, but a push whose blunt hitpoints round to 0 deals
// nothing and emits no DamageEvent.
TEST(ApplyShockwavePushesTest, APushThatRoundsToZeroHitpointsDealsNothingAndEmitsNoEvent) {
    ProjectileState part = partSweeping(-1000, 0);
    bool found = false;
    for (std::int64_t back_ms = 0; back_ms < 60'000 && !found; ++back_ms) {
        part.spawn.spawn_timestamp = now() - back_ms * 1'000'000 * ns;
        MomentumF64 const j = shockwavePush(part, now());
        found = j > 0.0 * kg * m / s && std::llround(bluntHitpoints(j)) == 0;
    }
    ASSERT_TRUE(found) << "test setup: no part age gives a push below half a hitpoint";
    std::vector<ProjectileState> parts{part};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    agents[0].live.vitals.shield = 50;
    PushOutput const r = push(parts, agents);
    ASSERT_EQ(parts[0].live.shockwave_hits.agent_count, 1) << "the part must still reach the agent";
    EXPECT_EQ(agents[0].live.vitals.shield, 50);
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000);
    EXPECT_TRUE(r.damage.empty());
}

TEST(ApplyShockwavePushesTest, SpawnHeldAndDeadAgentsAreSkipped) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents{agentAt(7, 0), agentAt(8, 0)};
    agents[0].live.vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    agents[1].live.vitals.armor = 0;
    push(parts, agents);
    expectStill(agents[0]);
    expectStill(agents[1]);
    EXPECT_EQ(parts[0].live.shockwave_hits.agent_count, 0);
}

TEST(ApplyShockwavePushesTest, OnePartPushesAtMostTheCapInAscendingIdOrder) {
    std::size_t const cap = weapon::k_shockwave_max_pushes;
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents;
    // Listed in descending id order: the cap must keep the lowest ids.
    for (std::size_t i = cap + 1; i >= 1; --i) agents.push_back(agentAt(100 + i, 0));
    push(parts, agents);
    EXPECT_EQ(parts[0].live.shockwave_hits.agent_count, cap);
    for (PlayerState const& a : agents) {
        if (a.spawn.agent_id == 100 + cap + 1) {
            expectStill(a);
        } else {
            EXPECT_GT(a.live.body.velocity.x, 0 * mm / s) << a.spawn.agent_id;
        }
    }
}

TEST(ApplyShockwavePushesTest, OtherRoundsAreUntouched) {
    ProjectileState disc = partSweeping(-1000, 0);
    disc.spawn.weapon = WeaponType::k_disc_launcher_s;
    std::vector<ProjectileState> parts{disc};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    push(parts, agents);
    expectStill(agents[0]);
    EXPECT_EQ(parts[0].live.shockwave_hits, ShockwaveHits{});
}

// --- flags ---

namespace {

double flagDvMmS(ProjectileState const& p, double share = k_flag_impulse_scale) {
    double const flag_mass =
        weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg);
    return shockwavePush(p, now()).numerical_value_in(kg * mm / s) * share / flag_mass;
}

double magnitudeMmS(Vec3<ExactSpeed> const& v) {
    return std::hypot(static_cast<double>(v.x.numerical_value_in(mm / s)),
                      static_cast<double>(v.y.numerical_value_in(mm / s)),
                      static_cast<double>(v.z.numerical_value_in(mm / s)));
}

// A free flag round resting where the part's sweep ends.
ProjectileState freeFlagRound(std::uint64_t id) {
    ProjectileState f;
    f.spawn.id = id;
    f.spawn.weapon = WeaponType::k_flag_throw;
    f.spawn.spawn_timestamp = tickFromNanos(0);
    f.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, centreHeightMm() * mm};
    f.live.prev_position = f.live.position;
    return f;
}

}  // namespace

TEST(ApplyShockwavePushesTest, AFreeFlagRoundIsPushedOncePerPartWithTheFlagScale) {
    std::uint64_t const flag_id = flagProjectileId(0, 1);
    std::vector<ProjectileState> rounds{partSweeping(-1000, 0), freeFlagRound(flag_id)};
    std::vector<PlayerState> agents;
    push(rounds, agents);
    double const expected = flagDvMmS(rounds[0]);
    ASSERT_GT(expected, 0.0);
    EXPECT_NEAR(magnitudeMmS(rounds[1].live.velocity), expected, 2.0);
    EXPECT_GT(rounds[1].live.velocity.x, 0 * mm / s);
    ASSERT_EQ(rounds[0].live.shockwave_hits.flag_count, 1);
    EXPECT_EQ(rounds[0].live.shockwave_hits.flags[0], flag_id);

    Vec3<ExactSpeed> const once = rounds[1].live.velocity;
    push(rounds, agents);
    EXPECT_QUANTITY_EQ(once.x, rounds[1].live.velocity.x);
    EXPECT_QUANTITY_EQ(once.z, rounds[1].live.velocity.z);
}

TEST(ApplyShockwavePushesTest, APlantedFlagGetsOnePlantedFlagPushPerPart) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents;
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    std::vector<FlagState> const flags{flag};
    std::vector<DamageEvent> damage;
    std::vector<PlantedFlagPush> planted;
    applyShockwavePushes(parts, agents, flags, SessionRules{}, now(), {}, {}, damage, planted);
    ASSERT_EQ(planted.size(), 1U);
    EXPECT_EQ(planted[0].flag_index, 0U);
    EXPECT_EQ(planted[0].owner, k_shooter);
    Vec3d const d = planted[0].velocity_delta;
    EXPECT_NEAR(std::hypot(d.x, d.y, d.z), flagDvMmS(parts[0], k_planted_flag_impulse_scale), 2.0);
    ASSERT_EQ(parts[0].live.shockwave_hits.flag_count, 1);
    EXPECT_EQ(parts[0].live.shockwave_hits.flags[0], flagProjectileId(0, flag.live.launches));

    planted.clear();
    applyShockwavePushes(parts, agents, flags, SessionRules{}, now(), {}, {}, damage, planted);
    EXPECT_TRUE(planted.empty());
}

// The same part, the same sweep: a free flag round's gain and a planted flag's push differ in
// magnitude by the ratio of the flying and planted shares.
TEST(ApplyShockwavePushesTest, FreeAndPlantedFlagPushesDifferByTheShareRatio) {
    std::vector<ProjectileState> rounds{partSweeping(-1000, 0),
                                        freeFlagRound(flagProjectileId(0, 1))};
    std::vector<PlayerState> agents;
    push(rounds, agents);
    double const free_gain = magnitudeMmS(rounds[1].live.velocity);
    ASSERT_GT(free_gain, 0.0) << "setup: the free round is pushed";

    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    std::vector<FlagState> const flags{flag};
    std::vector<DamageEvent> damage;
    std::vector<PlantedFlagPush> planted;
    applyShockwavePushes(parts, agents, flags, SessionRules{}, now(), {}, {}, damage, planted);
    ASSERT_EQ(planted.size(), 1U);
    Vec3d const d = planted[0].velocity_delta;
    double const ratio = k_flag_impulse_scale / k_planted_flag_impulse_scale;
    // The free round's velocity is rounded per component to whole mm/s.
    EXPECT_NEAR(std::hypot(d.x, d.y, d.z) * ratio, free_gain, 1.0 * ratio);
}

TEST(UnearthPlantedFlagsTest, AShockwavePushJoinsTheUnearthSum) {
    auto planted_world = [] {
        WorldState w;
        FlagState flag;
        flag.live.phase = FlagPhase::k_dropped;
        flag.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        w.flags.push_back(flag);
        return w;
    };

    WorldState up = planted_world();
    std::vector<PlantedFlagPush> const rising{
        PlantedFlagPush{.flag_index = 0, .velocity_delta = {0.0, 0.0, 5000.0}, .owner = 9}};
    unearthPlantedFlags(&up, {}, rising);
    EXPECT_EQ(up.flags[0].live.phase, FlagPhase::k_flying);

    WorldState level = planted_world();
    std::vector<PlantedFlagPush> const sideways{
        PlantedFlagPush{.flag_index = 0, .velocity_delta = {50000.0, 0.0, 0.0}, .owner = 9}};
    unearthPlantedFlags(&level, {}, sideways);
    EXPECT_EQ(level.flags[0].live.phase, FlagPhase::k_dropped);

    // Two pushes each within the cone add before the angle test: their sum rises straight up.
    WorldState pair = planted_world();
    std::vector<PlantedFlagPush> const two{
        PlantedFlagPush{.flag_index = 0, .velocity_delta = {1000.0, 0.0, 100.0}, .owner = 9},
        PlantedFlagPush{.flag_index = 0, .velocity_delta = {-1000.0, 0.0, 100.0}, .owner = 9}};
    unearthPlantedFlags(&pair, {}, two);
    EXPECT_EQ(pair.flags[0].live.phase, FlagPhase::k_flying);
}

// --- late sweeps: a part's catch-up flight, judged per tick ---

namespace {

constexpr std::int64_t k_spawn_ticks_ago = 5;

TickPoint ticksAgo(std::int64_t n) { return now() - n * k_physics_tick_ns * ns; }

Vec3Point<ExactLength> at(std::int32_t x_mm, std::int32_t y_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, centreHeightMm() * mm};
}

// A part spawned `k_spawn_ticks_ago` ticks before `now()` whose in-time sweep (along +x) lies far
// off the x axis, so only its late sweeps can reach targets near the origin.
ProjectileState latePart(std::uint64_t id = 1) {
    ProjectileState p = partSweeping(-1000, 0, id, 200'000);
    p.spawn.spawn_timestamp = ticksAgo(k_spawn_ticks_ago);
    return p;
}

// A late sweep of round `id` along +x ending at (0, y), `ticks_ago` ticks before `now()`.
LateShockwaveSweep sweepThrough(std::int64_t ticks_ago, std::uint64_t id = 1, std::int32_t y_mm = 0,
                                std::uint8_t bounces = 0) {
    return LateShockwaveSweep{.round_id = id,
                              .tick = ticksAgo(ticks_ago),
                              .from = at(-1000, y_mm),
                              .to = at(0, y_mm),
                              .bounces = bounces};
}

PushOutput pushLate(std::vector<ProjectileState>& parts, std::vector<PlayerState>& agents,
                    std::vector<LateShockwaveSweep> const& late, SessionRules const& rules = {},
                    std::span<FlagState const> flags = {},
                    std::vector<ShotRecoil> const& recoils = {}) {
    PushOutput r;
    applyShockwavePushes(parts, agents, flags, rules, now(), late, recoils, r.damage, r.planted);
    return r;
}

auto dvAt(ProjectileState const& p, TickPoint t) {
    return shockwavePush(p, t) / suit::describe(k_suit).mass;
}

bool listsAgent(ProjectileState const& p, std::uint64_t id) {
    for (std::size_t i = 0; i < p.live.shockwave_hits.agent_count; ++i) {
        if (p.live.shockwave_hits.agents[i] == id) return true;
    }
    return false;
}

// How far a body at `v_mm_s` moves in `k_spawn_ticks_ago` ticks, in whole mm.
std::int32_t movedInLag(std::int32_t v_mm_s) {
    return static_cast<std::int32_t>(static_cast<std::int64_t>(v_mm_s) * k_spawn_ticks_ago *
                                     k_physics_tick_ns / 1'000'000'000);
}

}  // namespace

TEST(LateShockwaveSweepTest, ALateSweepPushesANonOwnerOnceWithItsTicksPushAlongTheRule) {
    std::vector<ProjectileState> parts{latePart()};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    TickPoint const tau = ticksAgo(k_spawn_ticks_ago);
    ASSERT_GT(shockwavePush(parts[0], tau), shockwavePush(parts[0], now()))
        << "setup: the push must differ between the sweep's tick and now";
    pushLate(parts, agents, {sweepThrough(k_spawn_ticks_ago)});
    // The agent's centre lies dead ahead of the sweep's end along the part's velocity (+x).
    EXPECT_QUANTITY_NEAR(dvAt(parts[0], tau), agents[0].live.body.velocity.x, 1.0 * mm / s);
    EXPECT_QUANTITY_EQ(0 * mm / s, agents[0].live.body.velocity.y);
    EXPECT_QUANTITY_EQ(0 * mm / s, agents[0].live.body.velocity.z);
    EXPECT_TRUE(listsAgent(parts[0], 7));
}

TEST(LateShockwaveSweepTest, AnAgentAlsoCrossedByTheInTimeSweepIsStillPushedOnce) {
    ProjectileState p = latePart();
    p.live.prev_position = at(-1000, 0);
    p.live.position = at(0, 0);
    std::vector<ProjectileState> parts{p};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    TickPoint const tau = ticksAgo(k_spawn_ticks_ago);
    pushLate(parts, agents, {sweepThrough(k_spawn_ticks_ago)});
    EXPECT_QUANTITY_NEAR(dvAt(parts[0], tau), agents[0].live.body.velocity.x, 1.0 * mm / s);
    EXPECT_EQ(parts[0].live.shockwave_hits.agent_count, 1);
}

TEST(LateShockwaveSweepTest, TheOwnerIsPushedByALateSweepOnlyWhenThatSweepHadBounced) {
    std::vector<ProjectileState> parts{latePart()};
    std::vector<PlayerState> agents{agentAt(k_shooter, 0)};
    pushLate(parts, agents, {sweepThrough(k_spawn_ticks_ago, 1, 0, 0)});
    expectStill(agents[0]);
    EXPECT_FALSE(listsAgent(parts[0], k_shooter));

    pushLate(parts, agents, {sweepThrough(k_spawn_ticks_ago, 1, 0, 1)});
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
    EXPECT_TRUE(listsAgent(parts[0], k_shooter));
}

TEST(LateShockwaveSweepTest, AMovingAgentIsJudgedWhereItStoodAtTheSweepsTick) {
    std::int32_t const v_mm_s = 120'000;
    std::int32_t const back_mm = movedInLag(v_mm_s);
    double const reach = suit::describe(k_suit).radius.numerical_value_in(mm) +
                         projectileRadius(latePart(), now()).numerical_value_in(mm);
    ASSERT_GT(back_mm, reach + 500.0) << "setup: the two capsules must be well apart";

    auto moving = [&] {
        PlayerState a = agentAt(7, 0);
        a.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, v_mm_s * mm / s, 0 * mm / s};
        return a;
    };
    std::vector<ProjectileState> through_back{latePart()};
    std::vector<PlayerState> a1{moving()};
    pushLate(through_back, a1, {sweepThrough(k_spawn_ticks_ago, 1, -back_mm)});
    EXPECT_TRUE(listsAgent(through_back[0], 7));
    EXPECT_GT(a1[0].live.body.velocity.x, 0 * mm / s);

    std::vector<ProjectileState> through_now{latePart()};
    std::vector<PlayerState> a2{moving()};
    pushLate(through_now, a2, {sweepThrough(k_spawn_ticks_ago, 1, 0)});
    EXPECT_FALSE(listsAgent(through_now[0], 7));
    EXPECT_QUANTITY_EQ(0 * mm / s, a2[0].live.body.velocity.x);
}

TEST(LateShockwaveSweepTest, ALateSweepReachesWithItsTicksRadiusNotNows) {
    TickPoint const tau = ticksAgo(k_spawn_ticks_ago);
    double const r_tau = projectileRadius(latePart(), tau).numerical_value_in(mm);
    double const r_now = projectileRadius(latePart(), now()).numerical_value_in(mm);
    ASSERT_GT(r_now - r_tau, 20.0) << "setup: the radius must grow between the sweep and now";
    auto const y = static_cast<std::int32_t>(suit::describe(k_suit).radius.numerical_value_in(mm) +
                                             (r_tau + r_now) / 2.0);

    std::vector<ProjectileState> late{latePart()};
    std::vector<PlayerState> a1{agentAt(7, 0, y)};
    pushLate(late, a1, {sweepThrough(k_spawn_ticks_ago)});
    EXPECT_FALSE(listsAgent(late[0], 7));
    expectStill(a1[0]);

    ProjectileState in_time = latePart();
    in_time.live.prev_position = at(-1000, 0);
    in_time.live.position = at(0, 0);
    std::vector<ProjectileState> now_parts{in_time};
    std::vector<PlayerState> a2{agentAt(7, 0, y)};
    pushLate(now_parts, a2, {});
    EXPECT_TRUE(listsAgent(now_parts[0], 7));
}

TEST(LateShockwaveSweepTest, TwoLateSweepsOfOnePartPushOnceWithTheEarlierTicksMagnitude) {
    std::vector<ProjectileState> parts{latePart()};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    TickPoint const early = ticksAgo(k_spawn_ticks_ago);
    ASSERT_GT(shockwavePush(parts[0], early), shockwavePush(parts[0], ticksAgo(2)));
    // Listed later tick first: the pass runs them in ascending tick order.
    pushLate(parts, agents, {sweepThrough(2), sweepThrough(k_spawn_ticks_ago)});
    EXPECT_QUANTITY_NEAR(dvAt(parts[0], early), agents[0].live.body.velocity.x, 1.0 * mm / s);
    EXPECT_EQ(parts[0].live.shockwave_hits.agent_count, 1);
}

TEST(LateShockwaveSweepTest, TwoPartsWithLateSweepsEachPushTheAgentOnce) {
    std::vector<ProjectileState> parts{latePart(1), latePart(2)};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    TickPoint const tau = ticksAgo(k_spawn_ticks_ago);
    pushLate(parts, agents,
             {sweepThrough(k_spawn_ticks_ago, 1), sweepThrough(k_spawn_ticks_ago, 2)});
    EXPECT_QUANTITY_NEAR(dvAt(parts[0], tau) + dvAt(parts[1], tau), agents[0].live.body.velocity.x,
                         2.0 * mm / s);
    EXPECT_TRUE(listsAgent(parts[0], 7));
    EXPECT_TRUE(listsAgent(parts[1], 7));
}

TEST(LateShockwaveSweepTest, ASweepNamingNoShockwaveRoundIsIgnored) {
    ProjectileState disc = latePart(2);
    disc.spawn.weapon = WeaponType::k_disc_launcher_s;
    std::vector<ProjectileState> parts{latePart(1), disc};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    pushLate(parts, agents,
             {sweepThrough(k_spawn_ticks_ago, 99), sweepThrough(k_spawn_ticks_ago, 2)});
    expectStill(agents[0]);
    EXPECT_EQ(parts[0].live.shockwave_hits.agent_count, 0);
    EXPECT_EQ(parts[1].live.shockwave_hits, ShockwaveHits{});
}

TEST(LateShockwaveSweepTest, APartThatLeftTheMapStillRunsItsLateSweeps) {
    ProjectileState p = latePart();
    p.live.left_map_at = now();
    std::vector<ProjectileState> parts{p};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    pushLate(parts, agents, {sweepThrough(k_spawn_ticks_ago)});
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
    EXPECT_TRUE(listsAgent(parts[0], 7));
}

TEST(LateShockwaveSweepTest, ALatePushDealsItsTicksDamageShareShieldFirst) {
    std::vector<ProjectileState> parts{latePart()};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    std::int32_t const shield = 5;
    agents[0].live.vitals.shield = shield;
    SessionRules const rules;
    MomentumF64 const j = shockwavePush(parts[0], ticksAgo(k_spawn_ticks_ago));
    auto const expected = static_cast<std::int32_t>(std::llround(bluntHitpoints(j)));
    ASSERT_GT(expected, shield);
    PushOutput const r = pushLate(parts, agents, {sweepThrough(k_spawn_ticks_ago)}, rules);
    EXPECT_EQ(agents[0].live.vitals.shield, 0);
    std::int32_t const reduction = suit::describe(k_suit).armor_damage_reduction;
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000 - (expected - shield - reduction));
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_EQ(r.damage[0].target_agent, 7U);
    EXPECT_EQ(r.damage[0].source_owner, k_shooter);
    EXPECT_EQ(r.damage[0].amount, expected - reduction);
}

TEST(LateShockwaveSweepTest, AFreeFlagRoundIsCrossedWhereItStoodAtTheSweepsTick) {
    std::uint64_t const flag_id = flagProjectileId(0, 1);
    std::int32_t const v_mm_s = 120'000;
    ProjectileState flag = freeFlagRound(flag_id);
    flag.live.velocity = Vec3<ExactSpeed>{0 * mm / s, v_mm_s * mm / s, 0 * mm / s};
    std::vector<ProjectileState> rounds{latePart(), flag};
    std::vector<PlayerState> agents;
    LateShockwaveSweep const back = sweepThrough(k_spawn_ticks_ago, 1, -movedInLag(v_mm_s));
    pushLate(rounds, agents, {back});
    ASSERT_EQ(rounds[0].live.shockwave_hits.flag_count, 1);
    EXPECT_EQ(rounds[0].live.shockwave_hits.flags[0], flag_id);
    EXPECT_GT(rounds[1].live.velocity.x, 0 * mm / s);

    Vec3<ExactSpeed> const once = rounds[1].live.velocity;
    pushLate(rounds, agents, {back});
    EXPECT_QUANTITY_EQ(once.x, rounds[1].live.velocity.x);
}

TEST(LateShockwaveSweepTest, APlantedFlagCrossedByALateSweepGetsOnePlantedFlagPush) {
    std::vector<ProjectileState> parts{latePart()};
    std::vector<PlayerState> agents;
    FlagState flag;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    std::vector<FlagState> const flags{flag};
    PushOutput const r =
        pushLate(parts, agents, {sweepThrough(k_spawn_ticks_ago)}, SessionRules{}, flags);
    ASSERT_EQ(r.planted.size(), 1U);
    EXPECT_EQ(r.planted[0].flag_index, 0U);
    EXPECT_EQ(r.planted[0].owner, k_shooter);
}

TEST(LateShockwaveSweepTest, ALaterPartFindsATargetByItsEntryVelocityAfterAnEarlierPartPushedIt) {
    // Part 1's in-time sweep pushes a resting agent along +x first; part 2's late sweep runs
    // along +y at a lateral distance that reaches the agent where its entry velocity (zero)
    // puts it but not where the pushed velocity would move it back to.
    ProjectileState first = latePart(1);
    first.live.prev_position = at(-1000, 0);
    first.live.position = at(0, 0);
    double const pushed_back_mm = static_cast<double>(
        movedInLag(static_cast<std::int32_t>(dvAt(first, now()).numerical_value_in(mm / s))));
    ASSERT_GT(pushed_back_mm, 40.0) << "setup: the push must move the agent back measurably";
    double const reach =
        suit::describe(k_suit).radius.numerical_value_in(mm) +
        projectileRadius(first, ticksAgo(k_spawn_ticks_ago)).numerical_value_in(mm);
    auto const x = static_cast<std::int32_t>(reach - pushed_back_mm / 2.0);
    LateShockwaveSweep const side{.round_id = 2,
                                  .tick = ticksAgo(k_spawn_ticks_ago),
                                  .from = at(x, -1000),
                                  .to = at(x, 1000),
                                  .bounces = 0};
    std::vector<ProjectileState> parts{first, latePart(2)};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    pushLate(parts, agents, {side});
    ASSERT_TRUE(listsAgent(parts[0], 7)) << "setup: the first part pushes the agent";
    EXPECT_TRUE(listsAgent(parts[1], 7));
}

TEST(LateShockwaveSweepTest, AnAgentIsMovedBackByItsVelocityBeforeThisTicksShotRecoil) {
    std::int32_t const v_mm_s = 120'000;
    ASSERT_GT(movedInLag(v_mm_s), suit::describe(k_suit).radius.numerical_value_in(mm) +
                                      projectileRadius(latePart(), now()).numerical_value_in(mm) +
                                      500.0)
        << "setup: the entry-velocity move-back must clear the sweep";
    auto recoiled = [&] {
        PlayerState a = agentAt(7, 0);
        a.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, v_mm_s * mm / s, 0 * mm / s};
        return a;
    };
    std::vector<ShotRecoil> const recoil{
        ShotRecoil{.agent_id = 7,
                   .velocity_delta = Vec3<ExactSpeed>{0 * mm / s, v_mm_s * mm / s, 0 * mm / s}}};

    // The whole entry velocity was this tick's recoil: before it the agent stood still, so the
    // sweep through its current place reaches it.
    std::vector<ProjectileState> with{latePart()};
    std::vector<PlayerState> a1{recoiled()};
    pushLate(with, a1, {sweepThrough(k_spawn_ticks_ago)}, SessionRules{}, {}, recoil);
    EXPECT_TRUE(listsAgent(with[0], 7));

    // A recoil naming another agent is not subtracted.
    std::vector<ProjectileState> other{latePart()};
    std::vector<PlayerState> a2{recoiled()};
    std::vector<ShotRecoil> const elsewhere{
        ShotRecoil{.agent_id = 8,
                   .velocity_delta = Vec3<ExactSpeed>{0 * mm / s, v_mm_s * mm / s, 0 * mm / s}}};
    pushLate(other, a2, {sweepThrough(k_spawn_ticks_ago)}, SessionRules{}, {}, elsewhere);
    EXPECT_FALSE(listsAgent(other[0], 7));
}

TEST(LateShockwaveSweepTest, AFreeFlagRoundIgnoresShotRecoils) {
    std::uint64_t const flag_id = flagProjectileId(0, 1);
    std::int32_t const v_mm_s = 120'000;
    ProjectileState flag = freeFlagRound(flag_id);
    flag.live.velocity = Vec3<ExactSpeed>{0 * mm / s, v_mm_s * mm / s, 0 * mm / s};
    std::vector<ProjectileState> rounds{latePart(), flag};
    std::vector<PlayerState> agents;
    std::vector<ShotRecoil> const recoil{
        ShotRecoil{.agent_id = flag_id,
                   .velocity_delta = Vec3<ExactSpeed>{0 * mm / s, v_mm_s * mm / s, 0 * mm / s}}};
    pushLate(rounds, agents, {sweepThrough(k_spawn_ticks_ago, 1, -movedInLag(v_mm_s))},
             SessionRules{}, {}, recoil);
    ASSERT_EQ(rounds[0].live.shockwave_hits.flag_count, 1);
    EXPECT_EQ(rounds[0].live.shockwave_hits.flags[0], flag_id);
}

// ---- late frames and late owner pushes ----

TEST(LateShockwaveFrameTest, ALateSweepTestsAnAgentWithAFrameEntryAtThatEntry) {
    // The live agent stands far off the sweep, at rest: moved back along its velocity it stays
    // there, so only its frame entry at the sweep's tick lies on the sweep.
    PlayerState const live = agentAt(7, 0, 50'000);
    std::vector<PlayerState> const frame_agents{agentAt(7, 0)};
    std::vector<LateJudgeFrame> const frames{
        {.tick = ticksAgo(k_spawn_ticks_ago), .agents = frame_agents}};

    std::vector<ProjectileState> without_parts{latePart()};
    std::vector<PlayerState> without{live};
    pushLate(without_parts, without, {sweepThrough(k_spawn_ticks_ago)});
    EXPECT_FALSE(listsAgent(without_parts[0], 7)) << "setup: the moved-back rule must miss";
    expectStill(without[0]);

    std::vector<ProjectileState> parts{latePart()};
    std::vector<PlayerState> agents{live};
    PushOutput r;
    std::vector<LateShockwaveSweep> const late{sweepThrough(k_spawn_ticks_ago)};
    applyShockwavePushes(parts, agents, {}, SessionRules{}, now(), late, {}, r.damage, r.planted,
                         nullptr, frames);
    EXPECT_TRUE(listsAgent(parts[0], 7));
    // The entry's centre lies dead ahead of the sweep's end: pushed along +x.
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
    // The push lands on the live agent; its position never moves.
    EXPECT_QUANTITY_EQ(live.live.body.position.y, agents[0].live.body.position.y);
}

TEST(LateShockwaveFrameTest, EmptyFramesGiveExactlyTheResultWithoutThem) {
    std::vector<ProjectileState> a_parts{latePart()};
    std::vector<PlayerState> a_agents{agentAt(7, 0), agentAt(8, 0, 50'000)};
    std::vector<ProjectileState> b_parts = a_parts;
    std::vector<PlayerState> b_agents = a_agents;
    std::vector<LateShockwaveSweep> const late{sweepThrough(k_spawn_ticks_ago)};
    pushLate(a_parts, a_agents, late);
    PushOutput r;
    applyShockwavePushes(b_parts, b_agents, {}, SessionRules{}, now(), late, {}, r.damage,
                         r.planted, nullptr, std::span<LateJudgeFrame const>{});
    for (std::size_t i = 0; i < a_agents.size(); ++i) {
        EXPECT_QUANTITY_EQ(a_agents[i].live.body.velocity.x, b_agents[i].live.body.velocity.x);
        EXPECT_QUANTITY_EQ(a_agents[i].live.body.velocity.y, b_agents[i].live.body.velocity.y);
        EXPECT_QUANTITY_EQ(a_agents[i].live.body.velocity.z, b_agents[i].live.body.velocity.z);
        EXPECT_EQ(a_agents[i].live.vitals.armor, b_agents[i].live.vitals.armor);
    }
}

TEST(LateShockwaveFrameTest, ABouncedLateSweepReportsTheOwnersPushAtTheSweepsTick) {
    std::vector<ProjectileState> parts{latePart()};
    std::vector<PlayerState> agents{agentAt(k_shooter, 0)};
    PushOutput r;
    std::vector<LateImpulse> owner_pushes;
    std::vector<LateShockwaveSweep> const late{sweepThrough(k_spawn_ticks_ago, 1, 0, 1)};
    applyShockwavePushes(parts, agents, {}, SessionRules{}, now(), late, {}, r.damage, r.planted,
                         nullptr, {}, &owner_pushes);
    ASSERT_EQ(owner_pushes.size(), 1U);
    EXPECT_EQ(owner_pushes[0].agent_id, k_shooter);
    EXPECT_EQ(owner_pushes[0].tick, ticksAgo(k_spawn_ticks_ago));
    EXPECT_EQ(owner_pushes[0].stage, LateImpulseStage::k_after_step);
    EXPECT_QUANTITY_EQ(Speed(agents[0].live.body.velocity.x), owner_pushes[0].velocity_delta.x);
    EXPECT_QUANTITY_EQ(Speed(agents[0].live.body.velocity.y), owner_pushes[0].velocity_delta.y);
    EXPECT_QUANTITY_EQ(Speed(agents[0].live.body.velocity.z), owner_pushes[0].velocity_delta.z);
}

TEST(LateShockwaveFrameTest, AnInTimeSweepOnItsOwnerReportsNoLatePush) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    parts[0].live.shockwave_hits.bounces = 1;
    std::vector<PlayerState> agents{agentAt(k_shooter, 0)};
    PushOutput r;
    std::vector<LateImpulse> owner_pushes;
    applyShockwavePushes(parts, agents, {}, SessionRules{}, now(), {}, {}, r.damage, r.planted,
                         nullptr, {}, &owner_pushes);
    ASSERT_TRUE(listsAgent(parts[0], k_shooter)) << "setup: the in-time sweep must push its owner";
    EXPECT_TRUE(owner_pushes.empty());
}

TEST(LateShockwaveFrameTest, ALateSweepOnAnotherAgentReportsNoOwnerPush) {
    std::vector<ProjectileState> parts{latePart()};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    PushOutput r;
    std::vector<LateImpulse> owner_pushes;
    std::vector<LateShockwaveSweep> const late{sweepThrough(k_spawn_ticks_ago, 1, 0, 1)};
    applyShockwavePushes(parts, agents, {}, SessionRules{}, now(), late, {}, r.damage, r.planted,
                         nullptr, {}, &owner_pushes);
    ASSERT_TRUE(listsAgent(parts[0], 7));
    EXPECT_TRUE(owner_pushes.empty());
}

}  // namespace unbound
