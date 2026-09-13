#include "src/unbound/world/game_mode.hpp"

#include "gtest/gtest.h"

namespace unbound {
namespace {

constexpr ModeKind k_all_modes[] = {
    ModeKind::k_roam,    ModeKind::k_duel,      ModeKind::k_shootout,
    ModeKind::k_arena,   ModeKind::k_tdm,       ModeKind::k_ctf,
    ModeKind::k_control, ModeKind::k_roughball, ModeKind::k_slice_wars,
};

TEST(GameModeTest, EveryModeReturnsItsOwnPreset) {
    for (ModeKind kind : k_all_modes) {
        EXPECT_EQ(rulesFor(kind).kind, kind);
    }
}

TEST(GameModeTest, RoamBehavesAsTodaysFreePlay) {
    ModeRules const rules = rulesFor(ModeKind::k_roam);
    EXPECT_EQ(rules.team_count, 0);
    EXPECT_EQ(rules.scoring, ScoringKind::k_none);
    EXPECT_EQ(rules.life, LifeKind::k_continuous);
    EXPECT_EQ(rules.score_limit, 0u);
}

// Two duelist teams; the spectator queue is k_spectator_team, never counted
// in team_count.
TEST(GameModeTest, DuelIsRoundBasedWithTwoDuelistTeams) {
    ModeRules const rules = rulesFor(ModeKind::k_duel);
    EXPECT_EQ(rules.team_count, 2);
    EXPECT_EQ(rules.scoring, ScoringKind::k_rounds);
    EXPECT_EQ(rules.life, LifeKind::k_round_based);
    EXPECT_GT(rules.score_limit, 0u);
}

TEST(GameModeTest, SpectatorTeamIsDistinctFromEveryValidTeamId) {
    EXPECT_NE(k_spectator_team, 0);
    for (std::uint8_t team_id = 0; team_id <= k_max_teams; ++team_id) {
        EXPECT_NE(k_spectator_team, team_id);
    }
}

// PLAN-slice-wars: duel's ladder with a moving front, but score_limit 0 -- a banked round never
// trips the match-over check on its own; only a capture ends the match (server/slice_wars.hpp).
TEST(GameModeTest, SliceWarsIsDuelsLadderWithScoreLimitZero) {
    ModeRules const rules = rulesFor(ModeKind::k_slice_wars);
    EXPECT_EQ(rules.team_count, 2);
    EXPECT_EQ(rules.scoring, ScoringKind::k_rounds);
    EXPECT_EQ(rules.life, LifeKind::k_round_based);
    EXPECT_EQ(rules.score_limit, 0u);
    EXPECT_EQ(rules.warmup_s, 10u);
    EXPECT_EQ(rules.intermission_s, 5u);
    EXPECT_FALSE(rules.friendly_fire);
}

TEST(GameModeTest, MaxTeamsCoversEveryPreset) {
    for (ModeKind kind : k_all_modes) {
        EXPECT_LE(rulesFor(kind).team_count, k_max_teams);
    }
}

}  // namespace
}  // namespace unbound
