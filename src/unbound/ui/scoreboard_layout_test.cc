#include "src/unbound/ui/scoreboard_layout.hpp"

#include <gtest/gtest.h>

namespace unbound::ui {
namespace {

unbound::ScoreRow makeRow(char const* name, std::uint8_t team_id, std::int64_t kills,
                          std::int64_t deaths, std::int64_t damage_dealt, std::int64_t damage_taken,
                          std::int64_t top_speed_mm_s, std::int64_t captures = 0,
                          std::int64_t returns = 0) {
    unbound::ScoreRow row;
    row.name = name;
    row.team_id = team_id;
    row.kills = kills;
    row.deaths = deaths;
    row.damage_dealt = damage_dealt;
    row.damage_taken = damage_taken;
    row.top_speed_mm_s = top_speed_mm_s;
    row.captures = captures;
    row.returns = returns;
    return row;
}

TEST(ScoreboardLayoutTest, EmptyRowsProduceNoBlocks) { EXPECT_TRUE(layoutScoreboard({}).empty()); }

TEST(ScoreboardLayoutTest, TeamlessBoardIsOneBlockWithNoNameRow) {
    std::vector<unbound::ScoreRow> const rows{
        makeRow("alice", 0, 3, 1, 100, 20, 8000),
        makeRow("bob", 0, 1, 2, 40, 60, 6000),
    };
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    ASSERT_EQ(blocks.size(), 1U);
    EXPECT_FALSE(blocks[0].has_team);
    EXPECT_EQ(blocks[0].team_id, 0U);
    // header, player, player, total -- no team_name row for the sole block.
    ASSERT_EQ(blocks[0].rows.size(), 4U);
    EXPECT_EQ(blocks[0].rows[0].kind, ScoreboardRowKind::k_header);
    EXPECT_EQ(blocks[0].rows[1].kind, ScoreboardRowKind::k_player);
    EXPECT_EQ(blocks[0].rows[1].player_index, 0U);
    EXPECT_EQ(blocks[0].rows[2].kind, ScoreboardRowKind::k_player);
    EXPECT_EQ(blocks[0].rows[2].player_index, 1U);
    EXPECT_EQ(blocks[0].rows[3].kind, ScoreboardRowKind::k_total);
    ScoreboardTotals const& totals = blocks[0].rows[3].totals;
    EXPECT_EQ(totals.kills, 4);
    EXPECT_EQ(totals.deaths, 3);
    EXPECT_EQ(totals.damage_dealt, 140);
    EXPECT_EQ(totals.damage_taken, 80);
    // top_speed_mm_s aggregates as MAX, not sum: the block's best rider, not
    // the two riders' speeds added together.
    EXPECT_EQ(totals.top_speed_mm_s, 8000);
}

TEST(ScoreboardLayoutTest, TeamedBoardGroupsByFirstAppearanceWithNameRow) {
    std::vector<unbound::ScoreRow> const rows{
        makeRow("carol", 2, 5, 0, 300, 10, 9000),  // team 2 appears first
        makeRow("dave", 1, 2, 4, 50, 90, 5000),
        makeRow("erin", 2, 1, 1, 20, 30, 7000),
    };
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    ASSERT_EQ(blocks.size(), 2U);
    // Block order follows first appearance in `rows`: team 2 before team 1.
    EXPECT_TRUE(blocks[0].has_team);
    EXPECT_EQ(blocks[0].team_id, 2U);
    EXPECT_TRUE(blocks[1].has_team);
    EXPECT_EQ(blocks[1].team_id, 1U);

    // Team 2's block: name, header, carol, erin, total.
    ASSERT_EQ(blocks[0].rows.size(), 5U);
    EXPECT_EQ(blocks[0].rows[0].kind, ScoreboardRowKind::k_team_name);
    EXPECT_EQ(blocks[0].rows[1].kind, ScoreboardRowKind::k_header);
    EXPECT_EQ(blocks[0].rows[2].kind, ScoreboardRowKind::k_player);
    EXPECT_EQ(blocks[0].rows[2].player_index, 0U);  // carol
    EXPECT_EQ(blocks[0].rows[3].kind, ScoreboardRowKind::k_player);
    EXPECT_EQ(blocks[0].rows[3].player_index, 2U);  // erin
    EXPECT_EQ(blocks[0].rows[4].kind, ScoreboardRowKind::k_total);
    ScoreboardTotals const& team2_totals = blocks[0].rows[4].totals;
    EXPECT_EQ(team2_totals.kills, 6);
    EXPECT_EQ(team2_totals.deaths, 1);
    EXPECT_EQ(team2_totals.damage_dealt, 320);
    EXPECT_EQ(team2_totals.damage_taken, 40);
    // MAX of carol's 9000 and erin's 7000, not their sum.
    EXPECT_EQ(team2_totals.top_speed_mm_s, 9000);

    // Team 1's block: name, header, dave, total -- untouched by team 2's rows.
    ASSERT_EQ(blocks[1].rows.size(), 4U);
    EXPECT_EQ(blocks[1].rows[2].player_index, 1U);  // dave
    ScoreboardTotals const& team1_totals = blocks[1].rows[3].totals;
    EXPECT_EQ(team1_totals.kills, 2);
    EXPECT_EQ(team1_totals.deaths, 4);
    EXPECT_EQ(team1_totals.damage_dealt, 50);
    EXPECT_EQ(team1_totals.damage_taken, 90);
    EXPECT_EQ(team1_totals.top_speed_mm_s, 5000);
}

TEST(ScoreboardLayoutTest, TopSpeedTotalIsTheBlocksMaxRegardlessOfRowOrder) {
    // The team's slowest rider listed first, its fastest last -- the max must
    // not accidentally track "last row seen" or "first row seen".
    std::vector<unbound::ScoreRow> const rows{
        makeRow("slow", 1, 0, 0, 0, 0, 1000),
        makeRow("mid", 1, 0, 0, 0, 0, 9000),
        makeRow("fast", 1, 0, 0, 0, 0, 5000),
    };
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    ASSERT_EQ(blocks.size(), 1U);
    EXPECT_EQ(blocks[0].rows.back().totals.top_speed_mm_s, 9000);
}

TEST(ScoreboardLayoutTest, NoTeamGroupInsideATeamedBoardStillGetsANameRow) {
    // Defensive: a stray team_id == 0 row alongside numbered teams (should not
    // occur given main.cpp filters spectators, but the layout must not choke).
    std::vector<unbound::ScoreRow> const rows{
        makeRow("stray", 0, 0, 0, 0, 0, 0),
        makeRow("frank", 1, 1, 1, 10, 10, 1000),
    };
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    ASSERT_EQ(blocks.size(), 2U);
    EXPECT_FALSE(blocks[0].has_team);
    EXPECT_EQ(blocks[0].team_id, 0U);
    // Still teamed overall (a numbered team is present), so even the team_id
    // == 0 group gets its own name row.
    EXPECT_EQ(blocks[0].rows[0].kind, ScoreboardRowKind::k_team_name);
}

// -- captures/returns columns (PLAN-ctf-hud) -----------------------------------------------

TEST(ScoreboardLayoutTest, HasEightColumnsIncludingCapturesReturnsAndScoreLast) {
    EXPECT_EQ(k_scoreboard_columns.size(), 8u);
    EXPECT_EQ(k_scoreboard_columns.back().id, ScoreboardColumnId::k_score);
}

TEST(ScoreboardLayoutTest, CapturesAndReturnsSumIntoTheBlocksTotal) {
    std::vector<unbound::ScoreRow> const rows{
        makeRow("alice", 1, 0, 0, 0, 0, 0, /*captures=*/2, /*returns=*/1),
        makeRow("bob", 1, 0, 0, 0, 0, 0, /*captures=*/1, /*returns=*/3),
    };
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    ASSERT_EQ(blocks.size(), 1U);
    ScoreboardTotals const& totals = blocks[0].rows.back().totals;
    EXPECT_EQ(totals.captures, 3);
    EXPECT_EQ(totals.returns, 4);
}

TEST(ScoreboardLayoutTest, SinglePlayerTotalEqualsThatPlayersRow) {
    std::vector<unbound::ScoreRow> const rows{makeRow("solo", 3, 7, 2, 500, 250, 12000)};
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    ASSERT_EQ(blocks.size(), 1U);
    ScoreboardTotals const& totals = blocks[0].rows.back().totals;
    EXPECT_EQ(totals.kills, 7);
    EXPECT_EQ(totals.deaths, 2);
    EXPECT_EQ(totals.damage_dealt, 500);
    EXPECT_EQ(totals.damage_taken, 250);
    EXPECT_EQ(totals.top_speed_mm_s, 12000);
}

}  // namespace
}  // namespace unbound::ui
