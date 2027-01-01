/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/stats.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/stats.hpp"

// foldStepStats over hand-built step events: who is credited with what, from the header's rules.
namespace unbound {
namespace {

DamageEvent hit(std::uint64_t source, std::uint64_t target, std::int32_t amount,
                DamageSource kind = DamageSource::k_projectile, bool midair = false) {
    DamageEvent e;
    e.source_owner = source;
    e.target_agent = target;
    e.amount = amount;
    e.source = kind;
    e.midair = midair;
    return e;
}

PlayerState agentMoving(std::uint64_t id, std::int64_t vx_mm_s, std::int64_t vy_mm_s) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.velocity = Vec3<ExactSpeed>{vx_mm_s * mm / s, vy_mm_s * mm / s, 0 * mm / s};
    return p;
}

TEST(FoldStepStatsTest, DamageCreditsDealtAndTakenButSelfDamageIsNotDealt) {
    StatsTable stats;
    WorldStepEvents events;
    events.damage = {hit(1, 2, 30), hit(1, 1, 10)};
    foldStepStats(stats, events, {});
    EXPECT_EQ(stats[1].damage_dealt, 30);
    EXPECT_EQ(stats[2].damage_taken, 30);
    EXPECT_EQ(stats[1].damage_taken, 10);
}

TEST(FoldStepStatsTest, AMidairProjectileHitCreditsTheShooter) {
    StatsTable stats;
    WorldStepEvents events;
    events.damage = {hit(1, 2, 30, DamageSource::k_projectile, true),
                     hit(3, 2, 30, DamageSource::k_projectile, false)};
    foldStepStats(stats, events, {});
    EXPECT_EQ(stats[1].midairs, 1);
    EXPECT_EQ(stats[3].midairs, 0);
}

TEST(FoldStepStatsTest, AMidairExplosionCountsOnlyWithoutAMidairProjectileForThePair) {
    StatsTable alone;
    WorldStepEvents blast_only;
    blast_only.damage = {hit(1, 2, 30, DamageSource::k_explosion, true)};
    foldStepStats(alone, blast_only, {});
    EXPECT_EQ(alone[1].midairs, 1);

    StatsTable both;
    WorldStepEvents contact_and_blast;
    contact_and_blast.damage = {hit(1, 2, 30, DamageSource::k_projectile, true),
                                hit(1, 2, 30, DamageSource::k_explosion, true)};
    foldStepStats(both, contact_and_blast, {});
    EXPECT_EQ(both[1].midairs, 1);

    StatsTable other_target;
    WorldStepEvents split;
    split.damage = {hit(1, 2, 30, DamageSource::k_projectile, true),
                    hit(1, 3, 30, DamageSource::k_explosion, true)};
    foldStepStats(other_target, split, {});
    EXPECT_EQ(other_target[1].midairs, 2);
}

TEST(FoldStepStatsTest, MidairOnAnotherSourceCreditsNone) {
    StatsTable stats;
    WorldStepEvents events;
    events.damage = {hit(1, 2, 30, DamageSource::k_melee, true)};
    foldStepStats(stats, events, {});
    EXPECT_EQ(stats[1].midairs, 0);
}

TEST(FoldStepStatsTest, AKillCreditsKillerAndVictimASuicideOnlyADeath) {
    StatsTable stats;
    WorldStepEvents events;
    events.deaths = {DeathEvent{.killer = 1, .victim = 2}, DeathEvent{.killer = 3, .victim = 3}};
    foldStepStats(stats, events, {});
    EXPECT_EQ(stats[1].kills, 1);
    EXPECT_EQ(stats[2].deaths, 1);
    EXPECT_EQ(stats[3].deaths, 1);
    EXPECT_EQ(stats[3].kills, 0);
}

TEST(FoldStepStatsTest, CapturesAndCreditedReturnsCountATimedReturnCreditsNobody) {
    StatsTable stats;
    WorldStepEvents events;
    events.flags = {
        FlagEvent{.kind = FlagEventKind::k_captured, .agent = 1},
        FlagEvent{.kind = FlagEventKind::k_returned, .agent = 2},
        FlagEvent{
            .kind = FlagEventKind::k_returned, .agent = 0, .origin = FlagEventOrigin::k_timer},
        FlagEvent{.kind = FlagEventKind::k_grabbed, .agent = 3}};
    foldStepStats(stats, events, {});
    EXPECT_EQ(stats[1].captures, 1);
    EXPECT_EQ(stats[2].returns, 1);
    EXPECT_FALSE(stats.contains(0)) << "a timed return names nobody";
    EXPECT_EQ(stats[3].captures, 0);
    EXPECT_EQ(stats[3].returns, 0);
}

TEST(FoldStepStatsTest, AnAgentZeroReturnCreditsAgentZeroATimedOneDoesNot) {
    StatsTable stats;
    WorldStepEvents events;
    events.flags = {
        FlagEvent{
            .kind = FlagEventKind::k_returned, .agent = 0, .origin = FlagEventOrigin::k_ground},
        FlagEvent{
            .kind = FlagEventKind::k_returned, .agent = 0, .origin = FlagEventOrigin::k_timer}};
    foldStepStats(stats, events, {});
    ASSERT_TRUE(stats.contains(0));
    EXPECT_EQ(stats[0].returns, 1) << "the ground return counts, the timed one does not";
}

TEST(FoldStepStatsTest, AZoneFlagsCaptureAndReturnCreditNobodyAndCreateNoRow) {
    for (bool const zone : {true, false}) {
        SCOPED_TRACE(zone);
        StatsTable stats;
        WorldStepEvents events;
        events.flags = {
            FlagEvent{.kind = FlagEventKind::k_captured, .agent = 1},
            FlagEvent{
                .kind = FlagEventKind::k_returned, .agent = 2, .origin = FlagEventOrigin::k_ground},
            FlagEvent{
                .kind = FlagEventKind::k_returned, .agent = 0, .origin = FlagEventOrigin::k_air}};
        if (zone) {
            for (FlagEvent& e : events.flags) e.zone_index = 0;
        }
        foldStepStats(stats, events, {});
        if (zone) {
            EXPECT_TRUE(stats.empty());
        } else {
            EXPECT_EQ(stats[1].captures, 1);
            EXPECT_EQ(stats[2].returns, 1);
            EXPECT_EQ(stats[0].returns, 1);
        }
    }
}

TEST(FoldStepStatsTest, TopSpeedKeepsTheMaximumOverSteps) {
    StatsTable stats;
    std::vector<PlayerState> fast = {agentMoving(1, 3000, 4000)};
    foldStepStats(stats, {}, fast);
    std::int32_t const after_fast = stats[1].top_speed_mm_s;
    EXPECT_GT(after_fast, 0);

    std::vector<PlayerState> slow = {agentMoving(1, 30, 40)};
    foldStepStats(stats, {}, slow);
    EXPECT_EQ(stats[1].top_speed_mm_s, after_fast);

    std::vector<PlayerState> faster = {agentMoving(1, 6000, 8000)};
    foldStepStats(stats, {}, faster);
    EXPECT_GT(stats[1].top_speed_mm_s, after_fast);
}

TEST(FoldStepStatsTest, TopSpeedIsTheRoundedMagnitudeInMillimetresPerSecond) {
    StatsTable stats;
    std::vector<PlayerState> agents = {agentMoving(1, 3000, 4000)};
    foldStepStats(stats, {}, agents);
    EXPECT_EQ(stats[1].top_speed_mm_s, 5000);
}

TEST(FoldStepStatsTest, EveryAgentGetsARowAndUnnamedRowsAreUntouched) {
    StatsTable stats;
    stats[9].kills = 4;
    std::vector<PlayerState> agents = {agentMoving(1, 0, 0), agentMoving(2, 0, 0)};
    foldStepStats(stats, {}, agents);
    EXPECT_TRUE(stats.contains(1));
    EXPECT_TRUE(stats.contains(2));
    EXPECT_EQ(stats[9].kills, 4);
}

TEST(FoldStepStatsTest, StepsAccumulate) {
    StatsTable stats;
    WorldStepEvents events;
    events.damage = {hit(1, 2, 30)};
    events.deaths = {DeathEvent{.killer = 1, .victim = 2}};
    foldStepStats(stats, events, {});
    foldStepStats(stats, events, {});
    EXPECT_EQ(stats[1].damage_dealt, 60);
    EXPECT_EQ(stats[1].kills, 2);
    EXPECT_EQ(stats[2].deaths, 2);
}

}  // namespace
}  // namespace unbound
