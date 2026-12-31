/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/live_scoreboard.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/match_summary_layout.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound::ui {
namespace {

using TeamScores = std::array<std::int64_t, k_max_teams + 1>;

// Every entry non-zero and different; index 0 is no numbered team.
constexpr TeamScores k_scores{90, 91, 92, 93, 94};

ScoreRow makeRow(char const* name, std::uint8_t team, std::int64_t kills = 0, bool present = true) {
    ScoreRow row;
    row.name = name;
    row.team_id = team;
    row.kills = kills;
    row.present = present;
    return row;
}

// A row whose every number differs from every other.
ScoreRow distinctRow() {
    ScoreRow row = makeRow("all", 1);
    row.kills = 11;
    row.deaths = 12;
    row.damage_dealt = 1300;
    row.damage_taken = 1400;
    row.top_speed_mm_s = 1500;
    row.captures = 16;
    row.returns = 17;
    row.score = -18;
    row.role = PlayerRole::k_defense;
    row.counts.midairs = 21;
    row.counts.assists = 22;
    row.counts.capture_assists = 23;
    row.counts.grabs = 24;
    row.counts.carrier_kills = 25;
    row.counts.carrier_assists = 26;
    row.counts.spotted_carriers = 27;
    return row;
}

std::vector<std::string> namesOf(SummaryBlock const& block) {
    std::vector<std::string> out;
    for (SummaryPlayer const& p : block.players) out.push_back(p.name);
    return out;
}

// The one player's cell under `column`; empty with a failure when there is none.
std::string cellOf(MatchSummaryLayout const& layout, SummaryColumnId column) {
    auto const it = std::find(layout.columns.begin(), layout.columns.end(), column);
    if (it == layout.columns.end() || layout.blocks.empty() || layout.blocks[0].players.empty()) {
        ADD_FAILURE() << "no cell under " << summaryHeader(column);
        return {};
    }
    auto const index = static_cast<std::size_t>(it - layout.columns.begin());
    return layout.blocks[0].players[0].cells.at(index);
}

TEST(LiveScoreboardTest, EveryModesColumnsAndHeadersAreTheMatchEndTables) {
    std::vector<ScoreRow> const rows{makeRow("a", 1), makeRow("b", 2)};
    for (ModeKind const mode : k_all_mode_kinds) {
        SCOPED_TRACE(modeName(mode));
        MatchSummaryLayout const layout = layoutLiveScoreboard(rows, mode, k_scores);
        EXPECT_EQ(layout.kind, SummaryLayoutKind::k_table);
        EXPECT_EQ(layout.columns, summaryColumns(mode));
        ASSERT_EQ(layout.headers.size(), layout.columns.size());
        for (std::size_t i = 0; i < layout.columns.size(); ++i) {
            EXPECT_EQ(layout.headers[i], summaryHeader(layout.columns[i]));
        }
        for (SummaryBlock const& block : layout.blocks) {
            for (SummaryPlayer const& p : block.players) {
                EXPECT_EQ(p.cells.size(), layout.columns.size());
            }
        }
    }
}

TEST(LiveScoreboardTest, ARunningMatchHasATitleButNoVerdictWinnerAwardOrAccuracy) {
    std::vector<ScoreRow> const rows{makeRow("a", 1, 5), makeRow("b", 2, 1)};
    for (ModeKind const mode : k_all_mode_kinds) {
        SCOPED_TRACE(modeName(mode));
        MatchSummaryLayout const layout = layoutLiveScoreboard(rows, mode, k_scores);
        EXPECT_EQ(layout.title, "SCOREBOARD");
        EXPECT_TRUE(layout.verdict.empty());
        EXPECT_TRUE(layout.awards.empty());
        for (SummaryBlock const& block : layout.blocks) {
            EXPECT_FALSE(block.winner);
            for (SummaryPlayer const& p : block.players) {
                EXPECT_FALSE(p.winner);
                EXPECT_EQ(p.agent_id, 0U);
                EXPECT_TRUE(p.top.empty());
                EXPECT_TRUE(p.flop.empty());
            }
        }
    }
}

TEST(LiveScoreboardTest, TeamModesGiveOneBlockPerTeamWithItsScoreTheTeamlessLastWithZero) {
    std::vector<ScoreRow> const rows{makeRow("merc", 0), makeRow("b", 2), makeRow("a", 1)};
    for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_tdm, ModeKind::k_shootout}) {
        SCOPED_TRACE(modeName(mode));
        MatchSummaryLayout const layout = layoutLiveScoreboard(rows, mode, k_scores);
        ASSERT_EQ(layout.blocks.size(), 3U);
        EXPECT_EQ(layout.blocks[0].team_id, 1);
        EXPECT_EQ(layout.blocks[0].team_score, k_scores[1]);
        EXPECT_EQ(layout.blocks[1].team_id, 2);
        EXPECT_EQ(layout.blocks[1].team_score, k_scores[2]);
        EXPECT_EQ(layout.blocks[2].team_id, 0);
        EXPECT_EQ(layout.blocks[2].team_score, 0);
    }
}

TEST(LiveScoreboardTest, FfaIsOneTeamlessBlockByScore) {
    std::vector<ScoreRow> rows{makeRow("low", 0, 9), makeRow("high", 0, 1)};
    rows[0].score = 1;
    rows[1].score = 2;
    MatchSummaryLayout const layout = layoutLiveScoreboard(rows, ModeKind::k_ffa, k_scores);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(layout.blocks[0].team_score, 0);
    EXPECT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"high", "low"}));
}

TEST(LiveScoreboardTest, ADuelIsOneBlockOfBothPlayersNotCards) {
    std::vector<ScoreRow> const rows{makeRow("one", 1, 1), makeRow("two", 2, 4)};
    MatchSummaryLayout const layout = layoutLiveScoreboard(rows, ModeKind::k_duel, k_scores);
    EXPECT_EQ(layout.kind, SummaryLayoutKind::k_table);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(layout.blocks[0].team_id, 0);
    EXPECT_EQ(layout.blocks[0].team_score, 0);
    EXPECT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"two", "one"}));
}

TEST(LiveScoreboardTest, PresentPlayersStandBeforeDepartedOnes) {
    std::vector<ScoreRow> rows{makeRow("gone", 1, 9, false), makeRow("few", 1, 1),
                               makeRow("many", 1, 3)};
    rows[0].score = 9;
    rows[2].score = 3;
    for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_tdm, ModeKind::k_ffa, ModeKind::k_duel,
                                ModeKind::k_shootout}) {
        SCOPED_TRACE(modeName(mode));
        MatchSummaryLayout const layout = layoutLiveScoreboard(rows, mode, k_scores);
        ASSERT_EQ(layout.blocks.size(), 1U);
        ASSERT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"many", "few", "gone"}));
        EXPECT_TRUE(layout.blocks[0].players[1].present);
        EXPECT_FALSE(layout.blocks[0].players[2].present);
    }
}

TEST(LiveScoreboardTest, EveryCtfNumberReachesItsOwnColumn) {
    std::vector<ScoreRow> const rows{distinctRow()};
    MatchSummaryLayout const layout = layoutLiveScoreboard(rows, ModeKind::k_ctf, k_scores);
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_role), "DEF");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_kills), "11");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_assists), "22");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_captures), "16");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_capture_assists), "23");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_grabs), "24");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_carrier_kills), "25");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_carrier_assists), "26");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_returns), "17");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_spotted), "27");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_score), "-18");
}

TEST(LiveScoreboardTest, EveryTdmNumberReachesItsOwnColumn) {
    std::vector<ScoreRow> const rows{distinctRow()};
    MatchSummaryLayout const layout = layoutLiveScoreboard(rows, ModeKind::k_tdm, k_scores);
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_kills), "11");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_deaths), "12");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_assists), "22");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_damage_dealt), "1300");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_damage_taken), "1400");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_midairs), "21");
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_damage_per_kill), std::to_string(1300 / 11));
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_taken_per_death), std::to_string(1400 / 12));
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_score), "-18");
}

TEST(LiveScoreboardTest, ARowWithoutARoleReadsFlex) {
    std::vector<ScoreRow> const rows{makeRow("a", 1)};
    ASSERT_FALSE(rows[0].role.has_value());
    MatchSummaryLayout const layout = layoutLiveScoreboard(rows, ModeKind::k_ctf, k_scores);
    EXPECT_EQ(cellOf(layout, SummaryColumnId::k_role), "FLX");
}

TEST(LiveScoreboardTest, SpectatorTeamRowsAreLeftOutInEveryMode) {
    std::vector<ScoreRow> const rows{makeRow("watcher", k_spectator_team, 9), makeRow("a", 1)};
    for (ModeKind const mode : k_all_mode_kinds) {
        SCOPED_TRACE(modeName(mode));
        MatchSummaryLayout const layout = layoutLiveScoreboard(rows, mode, k_scores);
        ASSERT_EQ(layout.blocks.size(), 1U);
        EXPECT_EQ(namesOf(layout.blocks[0]), std::vector<std::string>{"a"});
    }
}

TEST(LiveScoreboardTest, NoRowsGiveNoBlocksButADuelKeepsItsEmptyOne) {
    for (ModeKind const mode : k_all_mode_kinds) {
        SCOPED_TRACE(modeName(mode));
        MatchSummaryLayout const layout = layoutLiveScoreboard({}, mode, k_scores);
        EXPECT_EQ(layout.columns, summaryColumns(mode));
        if (mode == ModeKind::k_duel) {
            ASSERT_EQ(layout.blocks.size(), 1U);
            EXPECT_TRUE(layout.blocks[0].players.empty());
        } else {
            EXPECT_TRUE(layout.blocks.empty());
        }
    }
}

TEST(LiveScoreboardTest, MoreThanSixtyFourRowsKeepEveryRow) {
    std::vector<ScoreRow> rows;
    std::vector<std::string> expected;
    for (int i = 0; i < 150; ++i) {
        expected.push_back("p" + std::to_string(i));
        rows.push_back(
            makeRow(expected.back().c_str(), static_cast<std::uint8_t>(1 + i % 2), 0, i < 40));
    }
    MatchSummaryLayout const layout = layoutLiveScoreboard(rows, ModeKind::k_tdm, k_scores);
    std::vector<std::string> shown;
    for (SummaryBlock const& block : layout.blocks) {
        for (std::string const& name : namesOf(block)) shown.push_back(name);
    }
    std::sort(expected.begin(), expected.end());
    std::sort(shown.begin(), shown.end());
    EXPECT_EQ(shown, expected);
}

}  // namespace
}  // namespace unbound::ui
