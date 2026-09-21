#include "src/unbound/ui/scoreboard_layout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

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

// PLAN-scoreboard-event-log: `score` aggregates the same way as kills/deaths/damage -- a sum over
// the block's own player rows, per k_scoreboard_columns' own ScoreboardAggregate::k_sum entry for
// k_score -- not a second tally kept beside the rows it totals.
TEST(ScoreboardLayoutTest, ScoreSumsIntoTheBlocksTotal) {
    unbound::ScoreRow alice = makeRow("alice", 1, 0, 0, 0, 0, 0);
    alice.score = 300;
    unbound::ScoreRow bob = makeRow("bob", 1, 0, 0, 0, 0, 0);
    bob.score = 150;
    std::vector<unbound::ScoreRow> const rows{alice, bob};
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    ASSERT_EQ(blocks.size(), 1U);
    EXPECT_EQ(blocks.back().rows.back().totals.score, 450);
}

// -- visibleScoreboardColumns (PLAN-scoreboard-event-log) --------------------------------------

TEST(VisibleScoreboardColumnsTest, CtfShowsAllEightColumnsEndingWithScore) {
    std::vector<ScoreboardColumn> const columns = visibleScoreboardColumns(ModeKind::k_ctf);
    std::vector<ScoreboardColumnId> const expected{
        ScoreboardColumnId::k_kills,        ScoreboardColumnId::k_deaths,
        ScoreboardColumnId::k_damage_dealt, ScoreboardColumnId::k_damage_taken,
        ScoreboardColumnId::k_top_speed,    ScoreboardColumnId::k_captures,
        ScoreboardColumnId::k_returns,      ScoreboardColumnId::k_score,
    };
    ASSERT_EQ(columns.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(columns[i].id, expected[i]) << "column " << i;
    }
}

TEST(VisibleScoreboardColumnsTest, NonCtfModesOmitCapturesAndReturnsButKeepScoreLast) {
    for (ModeKind mode :
         {ModeKind::k_roam, ModeKind::k_tdm, ModeKind::k_duel, ModeKind::k_slice_wars}) {
        std::vector<ScoreboardColumn> const columns = visibleScoreboardColumns(mode);
        std::vector<ScoreboardColumnId> const expected{
            ScoreboardColumnId::k_kills,        ScoreboardColumnId::k_deaths,
            ScoreboardColumnId::k_damage_dealt, ScoreboardColumnId::k_damage_taken,
            ScoreboardColumnId::k_top_speed,    ScoreboardColumnId::k_score,
        };
        ASSERT_EQ(columns.size(), expected.size()) << static_cast<int>(mode);
        for (std::size_t i = 0; i < expected.size(); ++i) {
            EXPECT_EQ(columns[i].id, expected[i]) << static_cast<int>(mode) << " column " << i;
        }
        for (ScoreboardColumn const& c : columns) {
            EXPECT_NE(c.id, ScoreboardColumnId::k_captures) << static_cast<int>(mode);
            EXPECT_NE(c.id, ScoreboardColumnId::k_returns) << static_cast<int>(mode);
        }
    }
}

// -- scoreRowBefore (PLAN-scoreboard-event-log) -------------------------------------------------

TEST(ScoreRowBeforeTest, OrdersByScoreThenKillsThenDamageThenNameAscending) {
    unbound::ScoreRow high_score = makeRow("a", 0, 5, 0, 100, 0, 0);
    high_score.score = 200;
    unbound::ScoreRow low_score = makeRow("b", 0, 5, 0, 100, 0, 0);
    low_score.score = 100;
    EXPECT_TRUE(scoreRowBefore(high_score, low_score)) << "higher score sorts first";
    EXPECT_FALSE(scoreRowBefore(low_score, high_score));

    // Tied score -> more kills sorts first.
    unbound::ScoreRow more_kills = makeRow("c", 0, 10, 0, 0, 0, 0);
    more_kills.score = 100;
    unbound::ScoreRow fewer_kills = makeRow("d", 0, 5, 0, 0, 0, 0);
    fewer_kills.score = 100;
    EXPECT_TRUE(scoreRowBefore(more_kills, fewer_kills)) << "tied score: more kills sorts first";

    // Tied score and kills -> more damage_dealt sorts first.
    unbound::ScoreRow more_damage = makeRow("e", 0, 5, 0, 500, 0, 0);
    more_damage.score = 100;
    unbound::ScoreRow less_damage = makeRow("f", 0, 5, 0, 100, 0, 0);
    less_damage.score = 100;
    EXPECT_TRUE(scoreRowBefore(more_damage, less_damage))
        << "tied score and kills: more damage sorts first";

    // Fully tied on score/kills/damage -> name ascending is the final tiebreak.
    unbound::ScoreRow alice = makeRow("alice", 0, 5, 0, 100, 0, 0);
    alice.score = 100;
    unbound::ScoreRow bob = makeRow("bob", 0, 5, 0, 100, 0, 0);
    bob.score = 100;
    EXPECT_TRUE(scoreRowBefore(alice, bob)) << "fully tied: name ascending sorts first";
    EXPECT_FALSE(scoreRowBefore(bob, alice));

    // Irreflexive: a strict weak ordering never puts an element before itself.
    EXPECT_FALSE(scoreRowBefore(alice, alice));
}

// PLAN-prenet-identity-and-blast: present rows sort before absent ones, ahead of every other key.
TEST(ScoreRowBeforeTest, AbsentRowSortsAfterAPresentRowRegardlessOfScore) {
    unbound::ScoreRow present_low = makeRow("present", 0, 0, 0, 0, 0, 0);
    present_low.score = 1;
    present_low.present = true;
    unbound::ScoreRow absent_high = makeRow("absent", 0, 0, 0, 0, 0, 0);
    absent_high.score = 1000;
    absent_high.present = false;

    EXPECT_TRUE(scoreRowBefore(present_low, absent_high))
        << "a present row sorts before an absent row, even with a lower score";
    EXPECT_FALSE(scoreRowBefore(absent_high, present_low));

    // Among absent rows the ordinary keys still apply.
    unbound::ScoreRow absent_higher_score = makeRow("z", 0, 0, 0, 0, 0, 0);
    absent_higher_score.score = 50;
    absent_higher_score.present = false;
    unbound::ScoreRow absent_lower_score = makeRow("a", 0, 0, 0, 0, 0, 0);
    absent_lower_score.score = 10;
    absent_lower_score.present = false;
    EXPECT_TRUE(scoreRowBefore(absent_higher_score, absent_lower_score))
        << "among absent rows, the old order (score desc) still holds";
}

// PLAN-prenet-identity-and-blast: with input sorted by scoreRowBefore, a block's absent rows sit
// between its last present row and its total, and the total still includes them.
TEST(ScoreboardLayoutTest, AbsentRowsSitBetweenTheLastPresentRowAndTheTotal) {
    unbound::ScoreRow present_row = makeRow("alice", 1, 5, 0, 100, 0, 8000);
    present_row.score = 100;
    present_row.present = true;
    unbound::ScoreRow absent_row = makeRow("bob", 1, 1, 0, 10, 0, 3000);
    absent_row.score = 5000;  // would sort first on score alone, if present did not win
    absent_row.present = false;

    std::vector<unbound::ScoreRow> rows{present_row, absent_row};
    std::sort(rows.begin(), rows.end(), scoreRowBefore);
    ASSERT_EQ(rows[0].name, "alice");
    ASSERT_EQ(rows[1].name, "bob");

    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);
    ASSERT_EQ(blocks.size(), 1U);
    // team_name, header, alice (present), bob (absent), total.
    ASSERT_EQ(blocks[0].rows.size(), 5U);
    EXPECT_EQ(blocks[0].rows[2].kind, ScoreboardRowKind::k_player);
    EXPECT_EQ(blocks[0].rows[2].player_index, 0U);  // alice
    EXPECT_EQ(blocks[0].rows[3].kind, ScoreboardRowKind::k_player);
    EXPECT_EQ(blocks[0].rows[3].player_index, 1U);  // bob, absent
    EXPECT_EQ(blocks[0].rows[4].kind, ScoreboardRowKind::k_total);
    ScoreboardTotals const& totals = blocks[0].rows[4].totals;
    EXPECT_EQ(totals.kills, 6) << "the total must include the absent row too";
    EXPECT_EQ(totals.damage_dealt, 110);
}

// Same placement rule in a TEAMLESS (FFA) board: no team_name row, but the absent row still
// lands between the present row and the total, which still includes it.
TEST(ScoreboardLayoutTest, AbsentRowsSitBetweenTheLastPresentRowAndTheTotalInATeamlessBoard) {
    unbound::ScoreRow present_row = makeRow("alice", 0, 5, 0, 100, 0, 8000);
    present_row.score = 100;
    present_row.present = true;
    unbound::ScoreRow absent_row = makeRow("bob", 0, 1, 0, 10, 0, 3000);
    absent_row.score = 5000;  // would sort first on score alone, if present did not win
    absent_row.present = false;

    std::vector<unbound::ScoreRow> rows{present_row, absent_row};
    std::sort(rows.begin(), rows.end(), scoreRowBefore);
    ASSERT_EQ(rows[0].name, "alice");
    ASSERT_EQ(rows[1].name, "bob");

    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);
    ASSERT_EQ(blocks.size(), 1U);
    EXPECT_FALSE(blocks[0].has_team) << "a fully teamless board collapses to one untitled block";
    // header, alice (present), bob (absent), total -- no team_name row.
    ASSERT_EQ(blocks[0].rows.size(), 4U);
    EXPECT_EQ(blocks[0].rows[0].kind, ScoreboardRowKind::k_header);
    EXPECT_EQ(blocks[0].rows[1].kind, ScoreboardRowKind::k_player);
    EXPECT_EQ(blocks[0].rows[1].player_index, 0U);  // alice
    EXPECT_EQ(blocks[0].rows[2].kind, ScoreboardRowKind::k_player);
    EXPECT_EQ(blocks[0].rows[2].player_index, 1U);  // bob, absent
    EXPECT_EQ(blocks[0].rows[3].kind, ScoreboardRowKind::k_total);
    EXPECT_EQ(blocks[0].rows[3].totals.kills, 6) << "the total must include the absent row too";
}

}  // namespace
}  // namespace unbound::ui
