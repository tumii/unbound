#include "src/unbound/server/overtime.hpp"

#include <array>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/game_mode.hpp"

// PLAN-ctf-overtime: the pure overtime rules, from server/overtime.hpp's Doxygen only.
namespace unbound {
namespace {

// Index = team id; index 0 is the FFA bucket the rules ignore.
using Scores = std::array<std::int64_t, k_max_teams + 1>;

Scores twoTeams(std::int64_t t1, std::int64_t t2, std::int64_t bucket0 = 0) {
    return Scores{bucket0, t1, t2, 0, 0};
}

// -- scoresTied ------------------------------------------------------------------------------

TEST(ScoresTiedTest, FewerThanTwoTeamsIsNeverTied) {
    Scores const s{3, 3, 3, 3, 3};
    EXPECT_FALSE(scoresTied(s, 0));
    EXPECT_FALSE(scoresTied(s, 1));
}

TEST(ScoresTiedTest, TwoEqualTeamsAreTiedAndUnequalOnesAreNot) {
    EXPECT_TRUE(scoresTied(twoTeams(0, 0), 2));
    EXPECT_TRUE(scoresTied(twoTeams(2, 2), 2));
    EXPECT_FALSE(scoresTied(twoTeams(2, 1), 2));
    EXPECT_FALSE(scoresTied(twoTeams(1, 2), 2));
}

TEST(ScoresTiedTest, ThreeTeamsAreTiedOnlyWhenTheTopIsShared) {
    EXPECT_TRUE(scoresTied(Scores{0, 3, 1, 3, 0}, 3));
    EXPECT_FALSE(scoresTied(Scores{0, 3, 1, 1, 0}, 3)) << "a tie below the top is not a tie";
}

TEST(ScoresTiedTest, BucketZeroNeverMatters) {
    EXPECT_TRUE(scoresTied(twoTeams(1, 1, /*bucket0=*/9), 2));
    EXPECT_FALSE(scoresTied(twoTeams(1, 0, /*bucket0=*/1), 2));
}

TEST(ScoresTiedTest, TeamsPastTeamCountAreIgnored) {
    EXPECT_FALSE(scoresTied(Scores{0, 2, 1, 2, 0}, 2));
}

// -- decidingFlagHeld ------------------------------------------------------------------------

bool deciding(Scores const& s, std::uint8_t team_count, std::vector<CarriedFlag> const& carried) {
    return decidingFlagHeld(s, team_count, carried);
}

TEST(DecidingFlagHeldTest, TrailingByOneAndCarryingDecides) {
    EXPECT_TRUE(deciding(twoTeams(1, 2), 2, {{/*flag_team=*/2, /*carrier_team=*/1}}));
    EXPECT_TRUE(deciding(twoTeams(2, 1), 2, {{1, 2}}));
}

TEST(DecidingFlagHeldTest, EitherTeamCarryingOnATieDecides) {
    EXPECT_TRUE(deciding(twoTeams(1, 1), 2, {{2, 1}}));
    EXPECT_TRUE(deciding(twoTeams(1, 1), 2, {{1, 2}}));
}

TEST(DecidingFlagHeldTest, TheLeaderCarryingDoesNotDecide) {
    EXPECT_FALSE(deciding(twoTeams(2, 1), 2, {{2, 1}}));
}

TEST(DecidingFlagHeldTest, TrailingByTwoOrMoreDoesNotDecide) {
    EXPECT_FALSE(deciding(twoTeams(0, 2), 2, {{2, 1}}));
    EXPECT_FALSE(deciding(twoTeams(0, 5), 2, {{2, 1}}));
}

TEST(DecidingFlagHeldTest, CarryingTheOwnTeamsFlagDoesNotDecide) {
    EXPECT_FALSE(deciding(twoTeams(1, 1), 2, {{1, 1}}));
}

TEST(DecidingFlagHeldTest, ACarrierTeamOutsideOneToTeamCountDoesNotDecide) {
    EXPECT_FALSE(deciding(twoTeams(1, 1), 2, {{1, 0}}));
    EXPECT_FALSE(deciding(twoTeams(1, 1), 2, {{1, 3}}));
}

TEST(DecidingFlagHeldTest, NoCarriedFlagOrFewerThanTwoTeamsNeverDecides) {
    EXPECT_FALSE(deciding(twoTeams(1, 1), 2, {}));
    EXPECT_FALSE(deciding(Scores{0, 1, 1, 0, 0}, 1, {{2, 1}}));
    EXPECT_FALSE(deciding(Scores{}, 0, {{2, 1}}));
}

TEST(DecidingFlagHeldTest, AnyOneDecidingFlagAmongSeveralDecides) {
    // Team 2 leads 2:1: team 2's carry is not deciding, team 1's is.
    EXPECT_TRUE(deciding(twoTeams(1, 2), 2, {{1, 2}, {2, 1}}));
    EXPECT_TRUE(deciding(twoTeams(1, 2), 2, {{2, 1}, {1, 2}}));
    EXPECT_FALSE(deciding(twoTeams(1, 2), 2, {{1, 2}, {1, 1}}));
}

TEST(DecidingFlagHeldTest, ThreeTeamsCompareTheCarrierWithTheBestOfTheOthers) {
    // Team 1 carries at 2, others 1 and 3: best_other is 3, one ahead -> deciding.
    EXPECT_TRUE(deciding(Scores{0, 2, 1, 3, 0}, 3, {{2, 1}}));
    // Others 1 and 4: best_other 4 is two ahead -> not deciding (team 2's 1 alone would be).
    EXPECT_FALSE(deciding(Scores{0, 2, 1, 4, 0}, 3, {{2, 1}}));
    // Others 1 and 2: tied with the best other -> deciding.
    EXPECT_TRUE(deciding(Scores{0, 2, 1, 2, 0}, 3, {{3, 1}}));
    // Others 1 and 1: ahead of every other -> not deciding.
    EXPECT_FALSE(deciding(Scores{0, 2, 1, 1, 0}, 3, {{3, 1}}));
}

TEST(DecidingFlagHeldTest, BucketZeroNeverMatters) {
    EXPECT_FALSE(deciding(twoTeams(2, 1, /*bucket0=*/3), 2, {{2, 1}}));
    EXPECT_TRUE(deciding(twoTeams(1, 2, /*bucket0=*/9), 2, {{2, 1}}));
}

// -- overtimeVerdict -------------------------------------------------------------------------

OvertimeKind verdict(Scores const& s, std::vector<CarriedFlag> const& carried,
                     std::int32_t overtime_min, bool spent) {
    return overtimeVerdict(OvertimeInputs{s, 2, carried, overtime_min, spent});
}

std::vector<CarriedFlag> const k_deciding_on_tie{{2, 1}};

TEST(OvertimeVerdictTest, ZeroOvertimeMinutesAlwaysEndsTheMatch) {
    EXPECT_EQ(verdict(twoTeams(1, 1), k_deciding_on_tie, 0, false), OvertimeKind::k_none);
    EXPECT_EQ(verdict(twoTeams(1, 2), {{2, 1}}, 0, false), OvertimeKind::k_none);
}

TEST(OvertimeVerdictTest, ATieStartsSuddenDeathAndWinsOverAHeldDecidingFlag) {
    EXPECT_EQ(verdict(twoTeams(0, 0), {}, 1, false), OvertimeKind::k_sudden_death);
    EXPECT_EQ(verdict(twoTeams(1, 1), k_deciding_on_tie, 1, false), OvertimeKind::k_sudden_death);
}

TEST(OvertimeVerdictTest, ADecidingFlagWithoutATieExtends) {
    EXPECT_EQ(verdict(twoTeams(1, 2), {{2, 1}}, 1, false), OvertimeKind::k_flag_held);
}

TEST(OvertimeVerdictTest, NeitherATieNorADecidingFlagEndsTheMatch) {
    EXPECT_EQ(verdict(twoTeams(2, 1), {}, 1, false), OvertimeKind::k_none);
    EXPECT_EQ(verdict(twoTeams(2, 1), {{2, 1}, {2, 2}}, 1, false), OvertimeKind::k_none)
        << "neither a leader's carry nor an own-flag carry decides";
}

TEST(OvertimeVerdictTest, ASpentSuddenDeathNeverRestarts) {
    EXPECT_EQ(verdict(twoTeams(1, 1), {}, 1, true), OvertimeKind::k_none);
    EXPECT_EQ(verdict(twoTeams(1, 1), k_deciding_on_tie, 1, true), OvertimeKind::k_flag_held);
}

TEST(OvertimeVerdictTest, UnlimitedAndTimedOvertimeGiveTheSameVerdict) {
    struct Case {
        Scores scores;
        std::vector<CarriedFlag> carried;
        bool spent;
    };
    std::vector<Case> const cases{
        {twoTeams(0, 0), {}, false},       {twoTeams(1, 1), k_deciding_on_tie, false},
        {twoTeams(1, 2), {{2, 1}}, false}, {twoTeams(2, 1), {}, false},
        {twoTeams(1, 1), {}, true},        {twoTeams(1, 1), k_deciding_on_tie, true},
    };
    for (Case const& c : cases) {
        EXPECT_EQ(verdict(c.scores, c.carried, -1, c.spent),
                  verdict(c.scores, c.carried, 1, c.spent));
        EXPECT_EQ(verdict(c.scores, c.carried, -1, c.spent),
                  verdict(c.scores, c.carried, 7, c.spent));
    }
}

}  // namespace
}  // namespace unbound
