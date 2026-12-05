/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/shootout.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/stats.hpp"

// The shootout leaf (rules/shootout.hpp): draw, line order, drain step and the queries over a
// hand-built MatchState. No draw permutation of a concrete seed is pinned.
namespace unbound {
namespace {

using Ids = std::vector<std::uint64_t>;

std::int64_t ticksPerSecond() { return 1'000'000'000 / k_physics_tick_ns; }

Ids sorted(Ids v) {
    std::sort(v.begin(), v.end());
    return v;
}

PlayerStats kd(std::int64_t kills, std::int64_t deaths, std::int64_t dealt = 0,
               std::int64_t taken = 0) {
    PlayerStats s;
    s.kills = kills;
    s.deaths = deaths;
    s.damage_dealt = dealt;
    s.damage_taken = taken;
    return s;
}

// ---------------------------------------------------------------------------------------------
// shootoutDraw
// ---------------------------------------------------------------------------------------------

TEST(ShootoutDrawTest, EmptyGivesEmptyAndOneIdGivesItself) {
    EXPECT_TRUE(shootoutDraw({}, 7).empty());
    Ids const one{42};
    EXPECT_EQ(shootoutDraw(one, 7), one);
}

TEST(ShootoutDrawTest, ResultIsAPermutationOfTheMembers) {
    Ids const ids{3, 1, 4, 15, 9, 26, 5, 35};
    EXPECT_EQ(sorted(shootoutDraw(ids, 1234)), sorted(ids));
}

TEST(ShootoutDrawTest, InputOrderDoesNotChangeTheResult) {
    Ids const ids{3, 1, 4, 15, 9, 26, 5, 35};
    Ids reversed = ids;
    std::reverse(reversed.begin(), reversed.end());
    EXPECT_EQ(shootoutDraw(ids, 99), shootoutDraw(reversed, 99));
}

TEST(ShootoutDrawTest, TheSameCallTwiceGivesTheSameResult) {
    Ids const ids{3, 1, 4, 15, 9, 26, 5, 35};
    EXPECT_EQ(shootoutDraw(ids, 5), shootoutDraw(ids, 5));
}

TEST(ShootoutDrawTest, DifferentSeedsGiveMoreThanOneOrder) {
    Ids const ids{3, 1, 4, 15, 9, 26, 5, 35};
    std::set<Ids> orders;
    for (std::uint64_t seed = 1; seed <= 16; ++seed) orders.insert(shootoutDraw(ids, seed));
    EXPECT_GE(orders.size(), 2u);
}

// ---------------------------------------------------------------------------------------------
// shootoutLineOrder
// ---------------------------------------------------------------------------------------------

TEST(ShootoutLineOrderTest, LowerKdRanksFirst) {
    StatsTable const stats{{1, kd(0, 1)}, {2, kd(1, 1)}};
    Ids const draw{2, 1};
    EXPECT_EQ(shootoutLineOrder(Ids{2, 1}, stats, draw), (Ids{1, 2}));
}

TEST(ShootoutLineOrderTest, ZeroDeathsCountAsOneSoDrDecides) {
    // 2/0 and 2/1 tie on kd; id 1 has the lower dr and the later draw rank.
    StatsTable const stats{{1, kd(2, 0, 10, 20)}, {2, kd(2, 1, 30, 10)}};
    Ids const draw{2, 1};
    EXPECT_EQ(shootoutLineOrder(Ids{2, 1}, stats, draw), (Ids{1, 2}));
}

TEST(ShootoutLineOrderTest, DrDecidesOnAKdTie) {
    StatsTable const stats{{1, kd(1, 1, 50, 100)}, {2, kd(1, 1, 100, 50)}};
    Ids const draw{2, 1};
    EXPECT_EQ(shootoutLineOrder(Ids{2, 1}, stats, draw), (Ids{1, 2}));
}

TEST(ShootoutLineOrderTest, TheDrawDecidesOnAKdAndDrTie) {
    StatsTable const stats{{1, kd(1, 1, 10, 10)}, {2, kd(1, 1, 10, 10)}};
    EXPECT_EQ(shootoutLineOrder(Ids{1, 2}, stats, Ids{2, 1}), (Ids{2, 1}));
    EXPECT_EQ(shootoutLineOrder(Ids{1, 2}, stats, Ids{1, 2}), (Ids{1, 2}));
}

TEST(ShootoutLineOrderTest, AnIdMissingFromStatsReadsAsZeros) {
    StatsTable const stats{{1, kd(1, 3)}};
    Ids const draw{1, 2};
    EXPECT_EQ(shootoutLineOrder(Ids{1, 2}, stats, draw), (Ids{2, 1}));
}

TEST(ShootoutLineOrderTest, IdsMissingFromTheDrawRankAfterDrawnOnesByAscendingId) {
    StatsTable const stats;
    Ids const draw{9};
    EXPECT_EQ(shootoutLineOrder(Ids{7, 9, 3}, stats, draw), (Ids{9, 3, 7}));
}

TEST(ShootoutLineOrderTest, InputOrderDoesNotChangeTheResult) {
    StatsTable const stats{{1, kd(1, 1)}, {2, kd(0, 2)}, {3, kd(1, 1)}, {4, kd(3, 1)}};
    Ids const draw{3, 1, 4, 2};
    Ids const a = shootoutLineOrder(Ids{1, 2, 3, 4}, stats, draw);
    EXPECT_EQ(shootoutLineOrder(Ids{4, 3, 2, 1}, stats, draw), a);
    EXPECT_EQ(shootoutLineOrder(Ids{2, 4, 1, 3}, stats, draw), a);
    EXPECT_EQ(sorted(a), (Ids{1, 2, 3, 4}));
}

TEST(ShootoutLineOrderTest, EmptyMembersGiveEmpty) {
    EXPECT_TRUE(shootoutLineOrder({}, StatsTable{{1, kd(1, 1)}}, Ids{1}).empty());
}

TEST(ShootoutLineOrderTest, SortsTheWholeLineNotOnlyTheFront) {
    // Given in draw order with kd falling along it, so the result is the draw reversed.
    StatsTable const stats{
        {1, kd(5, 1)}, {2, kd(4, 1)}, {3, kd(3, 1)}, {4, kd(2, 1)}, {5, kd(1, 1)}};
    Ids const draw{1, 2, 3, 4, 5};
    EXPECT_EQ(shootoutLineOrder(draw, stats, draw), (Ids{5, 4, 3, 2, 1}));
}

TEST(ShootoutLineOrderTest, MixedLineOrdersByKdThenKeepsATiedPairInDrawOrder) {
    // 2 and 3 share kd and dr; draw puts 3 before 2.
    StatsTable const stats{{1, kd(4, 1)}, {2, kd(2, 1, 5, 5)}, {3, kd(2, 1, 5, 5)}, {4, kd(0, 1)}};
    Ids const draw{1, 3, 2, 4};
    EXPECT_EQ(shootoutLineOrder(draw, stats, draw), (Ids{4, 3, 2, 1}));
}

// ---------------------------------------------------------------------------------------------
// shootoutDrainStep
// ---------------------------------------------------------------------------------------------

std::int64_t drainSum(std::int32_t max_armor, std::int64_t ticks) {
    std::int64_t sum = 0;
    for (std::int64_t t = 1; t <= ticks; ++t) sum += shootoutDrainStep(max_armor, t);
    return sum;
}

TEST(ShootoutDrainStepTest, DrainsEachSuitsFullArmorInOneHundredOverKSeconds) {
    std::int64_t const t = ticksPerSecond();
    for (int i = 0; i < static_cast<int>(suit::SuitType::k_count); ++i) {
        std::int32_t const m = suit::describe(static_cast<suit::SuitType>(i)).armor;
        EXPECT_EQ(drainSum(m, 100 / k_shootout_drain_percent_per_s * t), m) << "suit " << i;
    }
}

TEST(ShootoutDrainStepTest, WholeSecondsTotalTheFlooredPercentage) {
    std::int64_t const t = ticksPerSecond();
    for (int i = 0; i < static_cast<int>(suit::SuitType::k_count); ++i) {
        std::int32_t const m = suit::describe(static_cast<suit::SuitType>(i)).armor;
        for (std::int64_t n = 1; n <= 3; ++n) {
            EXPECT_EQ(drainSum(m, n * t), m * k_shootout_drain_percent_per_s * n / 100)
                << "suit " << i << " n " << n;
        }
    }
}

TEST(ShootoutDrainStepTest, NonPositiveTickOrArmorGivesZero) {
    EXPECT_EQ(shootoutDrainStep(500, 0), 0);
    EXPECT_EQ(shootoutDrainStep(500, -1), 0);
    EXPECT_EQ(shootoutDrainStep(0, 1), 0);
    EXPECT_EQ(shootoutDrainStep(0, 1000), 0);
}

TEST(ShootoutDrainStepTest, EveryValueIsNonNegative) {
    std::int64_t const t = ticksPerSecond();
    for (int i = 0; i < static_cast<int>(suit::SuitType::k_count); ++i) {
        std::int32_t const m = suit::describe(static_cast<suit::SuitType>(i)).armor;
        for (std::int64_t e = -2; e <= 60 * t; ++e) {
            ASSERT_GE(shootoutDrainStep(m, e), 0) << "suit " << i << " tick " << e;
        }
    }
}

// ---------------------------------------------------------------------------------------------
// shootoutLine, shootoutFighter, shootoutBodyAllowed
// ---------------------------------------------------------------------------------------------

// A shootout round: team 1 = {1, 2}, team 2 = {3, 4}, all on the ladder, line 1, 3, 2, 4.
MatchState shootoutRound(MatchPhase phase = MatchPhase::k_live) {
    MatchState m;
    m.rules = rulesFor(ModeKind::k_shootout);
    m.phase = phase;
    m.teams = {{1, 1}, {2, 1}, {3, 2}, {4, 2}};
    m.queue = {1, 2, 3, 4};
    m.shootout_line = {1, 3, 2, 4};
    m.shootout_draw = {1, 3, 2, 4};
    m.shootout_fighters[1] = 1;
    m.shootout_fighters[2] = 3;
    return m;
}

TEST(ShootoutLineTest, KeepsTheTeamsPartOfTheLineInOrder) {
    MatchState const m = shootoutRound();
    EXPECT_EQ(shootoutLine(m, 1), (Ids{1, 2}));
    EXPECT_EQ(shootoutLine(m, 2), (Ids{3, 4}));
}

TEST(ShootoutLineTest, DropsAnIdOnTheOtherTeam) {
    MatchState m = shootoutRound();
    m.teams[2] = 2;
    EXPECT_EQ(shootoutLine(m, 1), (Ids{1}));
    EXPECT_EQ(shootoutLine(m, 2), (Ids{3, 2, 4}));
}

TEST(ShootoutLineTest, DropsAnIdOffTheQueue) {
    MatchState m = shootoutRound();
    m.queue = {2, 3, 4};
    EXPECT_EQ(shootoutLine(m, 1), (Ids{2}));
}

TEST(ShootoutLineTest, DropsAnEliminatedId) {
    MatchState m = shootoutRound();
    m.eliminated = {3};
    EXPECT_EQ(shootoutLine(m, 2), (Ids{4}));
    EXPECT_EQ(shootoutLine(m, 1), (Ids{1, 2}));
}

TEST(ShootoutLineTest, EmptyOutsideShootoutAndForTeamsOutOfRange) {
    MatchState m = shootoutRound();
    EXPECT_TRUE(shootoutLine(m, 0).empty());
    EXPECT_TRUE(shootoutLine(m, 3).empty());
    m.rules = rulesFor(ModeKind::k_duel);
    EXPECT_TRUE(shootoutLine(m, 1).empty());
    EXPECT_TRUE(shootoutLine(m, 2).empty());
}

TEST(ShootoutLineTest, EmptyWhenNoRoundBuiltALine) {
    MatchState m = shootoutRound();
    m.shootout_line.clear();
    EXPECT_TRUE(shootoutLine(m, 1).empty());
}

TEST(ShootoutFighterTest, ReadsTheStoredFighterAndNulloptOutOfRange) {
    MatchState const m = shootoutRound();
    EXPECT_EQ(shootoutFighter(m, 1), std::optional<std::uint64_t>{1});
    EXPECT_EQ(shootoutFighter(m, 2), std::optional<std::uint64_t>{3});
    EXPECT_EQ(shootoutFighter(m, 0), std::nullopt);
    EXPECT_EQ(shootoutFighter(m, static_cast<std::uint8_t>(k_max_teams + 1)), std::nullopt);
}

TEST(ShootoutFighterTest, NulloptOutsideShootoutAndWithoutAFighter) {
    MatchState m = shootoutRound();
    m.shootout_fighters[2] = std::nullopt;
    EXPECT_EQ(shootoutFighter(m, 2), std::nullopt);
    m.rules = rulesFor(ModeKind::k_duel);
    EXPECT_EQ(shootoutFighter(m, 1), std::nullopt);
}

TEST(ShootoutFighterTest, AgentZeroIsAValidFighter) {
    MatchState m = shootoutRound();
    m.shootout_fighters[1] = 0;
    EXPECT_EQ(shootoutFighter(m, 1), std::optional<std::uint64_t>{0});
}

TEST(ShootoutBodyAllowedTest, TrueInDuelLive) {
    MatchState m = shootoutRound();
    m.rules = rulesFor(ModeKind::k_duel);
    EXPECT_TRUE(shootoutBodyAllowed(m, 2));
    EXPECT_TRUE(shootoutBodyAllowed(m, 77));
}

TEST(ShootoutBodyAllowedTest, TrueForEveryoneInShootoutWarmup) {
    MatchState const m = shootoutRound(MatchPhase::k_warmup);
    EXPECT_TRUE(shootoutBodyAllowed(m, 2));
    EXPECT_TRUE(shootoutBodyAllowed(m, 77));
}

TEST(ShootoutBodyAllowedTest, FalseForANonFighterInLiveAndIntermission) {
    EXPECT_FALSE(shootoutBodyAllowed(shootoutRound(MatchPhase::k_live), 2));
    EXPECT_FALSE(shootoutBodyAllowed(shootoutRound(MatchPhase::k_intermission), 4));
}

TEST(ShootoutBodyAllowedTest, TrueForAFighterInLiveAndTheSurvivorInIntermission) {
    EXPECT_TRUE(shootoutBodyAllowed(shootoutRound(MatchPhase::k_live), 1));
    EXPECT_TRUE(shootoutBodyAllowed(shootoutRound(MatchPhase::k_live), 3));
    MatchState survivor = shootoutRound(MatchPhase::k_intermission);
    survivor.shootout_fighters[1] = std::nullopt;
    EXPECT_TRUE(shootoutBodyAllowed(survivor, 3));
    EXPECT_FALSE(shootoutBodyAllowed(survivor, 1));
}

// ---------------------------------------------------------------------------------------------
// shootoutMembers, shootoutNextLine
// ---------------------------------------------------------------------------------------------

TEST(ShootoutMembersTest, KeepsTheLadderOrder) {
    MatchState m = shootoutRound();
    m.queue = {4, 1, 3, 2};
    EXPECT_EQ(shootoutMembers(m), (Ids{4, 1, 3, 2}));
}

TEST(ShootoutMembersTest, ExcludesTeamZeroSpectatorsAndTeamsPastTwo) {
    MatchState m = shootoutRound();
    m.teams[5] = 0;
    m.teams[6] = k_spectator_team;
    m.teams[7] = 3;
    m.teams[8] = 4;
    m.queue = {5, 1, 6, 3, 7, 8};
    EXPECT_EQ(shootoutMembers(m), (Ids{1, 3}));
}

TEST(ShootoutMembersTest, ExcludesATeamedAgentOffTheLadder) {
    MatchState m = shootoutRound();
    m.queue = {1, 3, 4};
    EXPECT_EQ(shootoutMembers(m), (Ids{1, 3, 4}));
}

TEST(ShootoutMembersTest, AnEmptyLadderGivesEmpty) {
    MatchState m = shootoutRound();
    m.queue.clear();
    EXPECT_TRUE(shootoutMembers(m).empty());
}

TEST(ShootoutNextLineTest, IsTheLineOrderOfTheMembersUnderTheDraw) {
    MatchState m = shootoutRound(MatchPhase::k_intermission);
    m.teams[5] = 0;
    m.queue = {1, 2, 5, 3, 4};
    StatsTable const stats{{1, kd(0, 2)}, {2, kd(3, 1)}, {3, kd(1, 1)}, {4, kd(2, 0)}};
    EXPECT_EQ(shootoutNextLine(m, stats),
              shootoutLineOrder(shootoutMembers(m), stats, m.shootout_draw));
}

TEST(ShootoutNextLineTest, WithoutStatsTheMembersFollowTheDraw) {
    MatchState m = shootoutRound(MatchPhase::k_intermission);
    m.shootout_draw = {4, 2, 3, 1};
    EXPECT_EQ(shootoutNextLine(m, StatsTable{}), (Ids{4, 2, 3, 1}));
}

}  // namespace
}  // namespace unbound
