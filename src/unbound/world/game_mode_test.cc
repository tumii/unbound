/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/game_mode.hpp"

#include <optional>
#include <string_view>

#include "gtest/gtest.h"

namespace unbound {
namespace {

constexpr ModeKind k_all_modes[] = {
    ModeKind::k_roam,    ModeKind::k_duel,      ModeKind::k_shootout,
    ModeKind::k_ffa,     ModeKind::k_tdm,       ModeKind::k_ctf,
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

// duel's ladder with a moving front, but score_limit 0 -- a banked round never
// trips the match-over check on its own; only a capture ends the match (rules/slice_wars.hpp).
TEST(GameModeTest, SliceWarsIsDuelsLadderWithScoreLimitZero) {
    ModeRules const rules = rulesFor(ModeKind::k_slice_wars);
    EXPECT_EQ(rules.team_count, 2);
    EXPECT_EQ(rules.scoring, ScoringKind::k_rounds);
    EXPECT_EQ(rules.life, LifeKind::k_round_based);
    EXPECT_EQ(rules.score_limit, 0u);
    EXPECT_EQ(rules.warmup_s, rulesFor(ModeKind::k_duel).warmup_s);
    EXPECT_EQ(rules.intermission_s, rulesFor(ModeKind::k_duel).intermission_s);
    EXPECT_FALSE(rules.friendly_fire);
}

TEST(GameModeTest, MaxTeamsCoversEveryPreset) {
    for (ModeKind kind : k_all_modes) {
        EXPECT_LE(rulesFor(kind).team_count, k_max_teams);
    }
}

// modeName / modeKindFromName.
TEST(ModeNameTest, EveryKindRoundTripsThroughItsName) {
    for (ModeKind const kind : k_all_mode_kinds) {
        std::optional<ModeKind> const back = modeKindFromName(modeName(kind));
        ASSERT_TRUE(back.has_value()) << modeName(kind);
        EXPECT_EQ(*back, kind) << modeName(kind);
    }
}

TEST(ModeNameTest, UnknownOrMiscasedNamesGiveNullopt) {
    for (std::string_view const name : {"", "TDM", "dm", "slice-wars", "Roam", " roam"}) {
        EXPECT_FALSE(modeKindFromName(name).has_value()) << "'" << name << "'";
    }
}

TEST(ModeNameTest, TheTeamlessKillModeIsFfaAndArenaNamesNoMode) {
    EXPECT_EQ(modeKindFromName("ffa"), ModeKind::k_ffa);
    for (std::string_view const name : {"arena", "FFA", "Ffa", ""}) {
        EXPECT_FALSE(modeKindFromName(name).has_value()) << "'" << name << "'";
    }
}

TEST(ModeNameTest, NamesAreDistinctAndNonEmpty) {
    for (std::size_t i = 0; i < k_all_mode_kinds.size(); ++i) {
        EXPECT_FALSE(modeName(k_all_mode_kinds[i]).empty());
        for (std::size_t j = i + 1; j < k_all_mode_kinds.size(); ++j) {
            EXPECT_NE(modeName(k_all_mode_kinds[i]), modeName(k_all_mode_kinds[j]));
        }
    }
}

TEST(ModeNameTest, NamesAreTheDocumentedConfigTokens) {
    EXPECT_EQ(modeName(ModeKind::k_roam), "roam");
    EXPECT_EQ(modeName(ModeKind::k_duel), "duel");
    EXPECT_EQ(modeName(ModeKind::k_shootout), "shootout");
    EXPECT_EQ(modeName(ModeKind::k_ffa), "ffa");
    EXPECT_EQ(modeName(ModeKind::k_tdm), "tdm");
    EXPECT_EQ(modeName(ModeKind::k_ctf), "ctf");
    EXPECT_EQ(modeName(ModeKind::k_control), "control");
    EXPECT_EQ(modeName(ModeKind::k_roughball), "roughball");
    EXPECT_EQ(modeName(ModeKind::k_slice_wars), "slice_wars");
}

}  // namespace
}  // namespace unbound
