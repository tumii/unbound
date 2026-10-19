// applyShockwavePushes and shockwavePushDirection (physics/shockwave.hpp) against their contract:
// who a part pushes, how hard, in which direction, at most once per part, and the optional damage
// share.

#include "src/unbound/physics/shockwave.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/projectile.hpp"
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
    applyShockwavePushes(parts, agents, std::span<FlagState const>{}, rules, now(), {}, r.damage,
                         r.planted);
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
    PushOutput const r = push(parts, agents);
    EXPECT_QUANTITY_NEAR(onePartsDv(parts[0]), agents[0].live.body.velocity.x, 1.0 * mm / s);
    EXPECT_QUANTITY_EQ(0 * mm / s, agents[0].live.body.velocity.y);
    EXPECT_QUANTITY_EQ(0 * mm / s, agents[0].live.body.velocity.z);
    ASSERT_EQ(parts[0].live.shockwave_hits.agent_count, 1);
    EXPECT_EQ(parts[0].live.shockwave_hits.agents[0], 7U);
    EXPECT_TRUE(r.damage.empty());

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

TEST(ApplyShockwavePushesTest, TeammateIsPushedWithFriendlyFireOffAndNobodyLosesHitpointsAtZero) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    parts[0].spawn.owner_team = 1;
    std::vector<PlayerState> agents{agentAt(7, 0, 0, 1)};
    agents[0].live.vitals.shield = 100;
    SessionRules rules;
    rules.friendly_fire = false;
    rules.shockwave_damage_percent = 0;
    PushOutput const r = push(parts, agents, rules);
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000);
    EXPECT_EQ(agents[0].live.vitals.shield, 100);
    EXPECT_TRUE(r.damage.empty());
}

TEST(ApplyShockwavePushesTest, DamagePercentDealsItsShareOfBluntHitpointsShieldFirst) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    std::vector<PlayerState> agents{agentAt(7, 0)};
    std::int32_t const shield = 5;
    agents[0].live.vitals.shield = shield;
    SessionRules rules;
    rules.shockwave_damage_percent = 10;
    MomentumF64 const j = shockwavePush(parts[0], now());
    auto const expected = static_cast<std::int32_t>(std::llround(0.10 * bluntHitpoints(j)));
    ASSERT_GT(expected, shield);
    PushOutput const r = push(parts, agents, rules);
    EXPECT_EQ(agents[0].live.vitals.shield, 0);
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000 - (expected - shield));
    ASSERT_EQ(r.damage.size(), 1U);
    EXPECT_EQ(r.damage[0].source_owner, k_shooter);
    EXPECT_EQ(r.damage[0].target_agent, 7U);
    EXPECT_EQ(r.damage[0].amount, expected);
    EXPECT_EQ(r.damage[0].source, DamageSource::k_projectile);
    EXPECT_EQ(r.damage[0].weapon, k_w);
    EXPECT_EQ(r.damage[0].flag_drop, FlagDropKind::k_none);
    EXPECT_FALSE(r.damage[0].midair);
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
}

TEST(ApplyShockwavePushesTest, DamageShareIsGatedByFriendlyFireButThePushIsNot) {
    std::vector<ProjectileState> parts{partSweeping(-1000, 0)};
    parts[0].spawn.owner_team = 1;
    std::vector<PlayerState> agents{agentAt(7, 0, 0, 1)};
    SessionRules rules;
    rules.shockwave_damage_percent = 50;
    PushOutput const r = push(parts, agents, rules);
    EXPECT_EQ(agents[0].live.vitals.armor, 1'000);
    EXPECT_TRUE(r.damage.empty());
    EXPECT_GT(agents[0].live.body.velocity.x, 0 * mm / s);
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

TEST(ApplyShockwavePushesTest, IsDeterministic) {
    auto make = [] {
        std::vector<ProjectileState> parts;
        for (std::uint64_t k = 0; k < 7; ++k) {
            parts.push_back(partSweeping(-1000, 0, 7 - k, static_cast<std::int32_t>(k) * 100));
        }
        return parts;
    };
    auto agents_of = [] {
        return std::vector<PlayerState>{agentAt(3, 0, 300), agentAt(2, 0, -300), agentAt(1, 0)};
    };
    std::vector<ProjectileState> pa = make();
    std::vector<ProjectileState> pb = make();
    std::vector<PlayerState> aa = agents_of();
    std::vector<PlayerState> ab = agents_of();
    push(pa, aa);
    push(pb, ab);
    for (std::size_t i = 0; i < aa.size(); ++i) {
        EXPECT_QUANTITY_EQ(aa[i].live.body.velocity.x, ab[i].live.body.velocity.x);
        EXPECT_QUANTITY_EQ(aa[i].live.body.velocity.y, ab[i].live.body.velocity.y);
        EXPECT_QUANTITY_EQ(aa[i].live.body.velocity.z, ab[i].live.body.velocity.z);
    }
    for (std::size_t i = 0; i < pa.size(); ++i) {
        EXPECT_EQ(pa[i].live.shockwave_hits, pb[i].live.shockwave_hits);
    }
}

// --- flags ---

namespace {

double flagDvMmS(ProjectileState const& p) {
    double const flag_mass =
        weapon::describe(weapon::ProjectileType::k_flag).mass.numerical_value_in(kg);
    return shockwavePush(p, now()).numerical_value_in(kg * mm / s) * k_flag_impulse_scale /
           flag_mass;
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
    applyShockwavePushes(parts, agents, flags, SessionRules{}, now(), {}, damage, planted);
    ASSERT_EQ(planted.size(), 1U);
    EXPECT_EQ(planted[0].flag_index, 0U);
    EXPECT_EQ(planted[0].owner, k_shooter);
    Vec3d const d = planted[0].velocity_delta;
    EXPECT_NEAR(std::hypot(d.x, d.y, d.z), flagDvMmS(parts[0]), 2.0);
    ASSERT_EQ(parts[0].live.shockwave_hits.flag_count, 1);
    EXPECT_EQ(parts[0].live.shockwave_hits.flags[0], flagProjectileId(0, flag.live.launches));

    planted.clear();
    applyShockwavePushes(parts, agents, flags, SessionRules{}, now(), {}, damage, planted);
    EXPECT_TRUE(planted.empty());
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
    double const t = k_flag_unearth_min_delta_mm_s.numerical_value_in(mm / s);
    double const lift = k_flag_unearth_min_lift_mm_s.numerical_value_in(mm / s);

    WorldState strong = planted_world();
    std::vector<PlantedFlagPush> const big{
        PlantedFlagPush{.flag_index = 0, .velocity_delta = {0.0, 0.0, 2.0 * t}, .owner = 9}};
    unearthPlantedFlags(&strong, {}, big);
    EXPECT_EQ(strong.flags[0].live.phase, FlagPhase::k_flying);

    WorldState weak = planted_world();
    std::vector<PlantedFlagPush> const small{PlantedFlagPush{
        .flag_index = 0, .velocity_delta = {0.0, 0.0, std::max(lift, t / 2.0)}, .owner = 9}};
    ASSERT_LT(std::max(lift, t / 2.0), t);
    unearthPlantedFlags(&weak, {}, small);
    EXPECT_EQ(weak.flags[0].live.phase, FlagPhase::k_dropped);

    // Two sub-threshold pushes add before the threshold.
    WorldState pair = planted_world();
    std::vector<PlantedFlagPush> const two{
        PlantedFlagPush{.flag_index = 0, .velocity_delta = {0.0, 0.0, 0.6 * t}, .owner = 9},
        PlantedFlagPush{.flag_index = 0, .velocity_delta = {0.0, 0.0, 0.6 * t}, .owner = 9}};
    unearthPlantedFlags(&pair, {}, two);
    EXPECT_EQ(pair.flags[0].live.phase, FlagPhase::k_flying);
}

}  // namespace unbound
