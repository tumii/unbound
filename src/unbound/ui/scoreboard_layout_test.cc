/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/scoreboard_layout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/render/view_state.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"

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

// -- captures/returns columns -----------------------------------------------

TEST(ScoreboardLayoutTest, EveryColumnIdAppearsOnceWithLineFirstAndScoreLast) {
    std::vector<ScoreboardColumnId> const ids{
        ScoreboardColumnId::k_line,         ScoreboardColumnId::k_kills,
        ScoreboardColumnId::k_deaths,       ScoreboardColumnId::k_damage_dealt,
        ScoreboardColumnId::k_damage_taken, ScoreboardColumnId::k_top_speed,
        ScoreboardColumnId::k_captures,     ScoreboardColumnId::k_returns,
        ScoreboardColumnId::k_score,
    };
    for (ScoreboardColumnId const id : ids) {
        EXPECT_EQ(std::count_if(k_scoreboard_columns.begin(), k_scoreboard_columns.end(),
                                [id](ScoreboardColumn const& c) { return c.id == id; }),
                  1)
            << static_cast<int>(id);
    }
    EXPECT_EQ(k_scoreboard_columns.front().id, ScoreboardColumnId::k_line);
    EXPECT_EQ(k_scoreboard_columns.back().id, ScoreboardColumnId::k_score);
}

// -- line column ------------------------------------------------------------

TEST(ScoreboardLayoutTest, LineTotalStaysZeroWhateverTheRowsHold) {
    unbound::ScoreRow alice = makeRow("alice", 1, 1, 0, 0, 0, 0);
    alice.line_position = 1;
    unbound::ScoreRow bob = makeRow("bob", 1, 2, 0, 0, 0, 0);
    bob.line_position = 2;
    unbound::ScoreRow carol = makeRow("carol", 2, 0, 0, 0, 0, 0);
    carol.line_position = 5;
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard({alice, bob, carol});

    ASSERT_EQ(blocks.size(), 2U);
    for (ScoreboardBlock const& block : blocks) {
        ASSERT_EQ(block.rows.back().kind, ScoreboardRowKind::k_total);
        EXPECT_EQ(block.rows.back().totals.line_position, 0) << static_cast<int>(block.team_id);
    }
    // The other columns still aggregate beside it.
    EXPECT_EQ(blocks[0].rows.back().totals.kills, 3);
}

TEST(ScoreboardLayoutTest, LineColumnAggregatesAsNone) {
    for (ScoreboardColumn const& column : k_scoreboard_columns) {
        if (column.id != ScoreboardColumnId::k_line) continue;
        EXPECT_EQ(column.aggregate, ScoreboardAggregate::k_none);
        EXPECT_TRUE(column.shootout_only);
        EXPECT_FALSE(column.ctf_only);
    }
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

// `score` aggregates the same way as kills/deaths/damage -- a sum over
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

// -- visibleScoreboardColumns --------------------------------------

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

// One case per mode: LINE leads in shootout and appears nowhere else, captures/returns only in
// ctf, SCORE last everywhere.
TEST(VisibleScoreboardColumnsTest, LineOnlyInShootoutCtfColumnsOnlyInCtfScoreAlwaysLast) {
    for (ModeKind const mode : k_all_mode_kinds) {
        SCOPED_TRACE(modeName(mode));
        std::vector<ScoreboardColumn> const columns = visibleScoreboardColumns(mode);
        ASSERT_FALSE(columns.empty());
        EXPECT_EQ(columns.back().id, ScoreboardColumnId::k_score);
        auto const has = [&columns](ScoreboardColumnId id) {
            return std::any_of(columns.begin(), columns.end(),
                               [id](ScoreboardColumn const& c) { return c.id == id; });
        };
        if (mode == ModeKind::k_shootout) {
            EXPECT_EQ(columns.front().id, ScoreboardColumnId::k_line);
        } else {
            EXPECT_FALSE(has(ScoreboardColumnId::k_line));
        }
        EXPECT_EQ(has(ScoreboardColumnId::k_captures), mode == ModeKind::k_ctf);
        EXPECT_EQ(has(ScoreboardColumnId::k_returns), mode == ModeKind::k_ctf);
        EXPECT_TRUE(has(ScoreboardColumnId::k_kills));
        EXPECT_TRUE(has(ScoreboardColumnId::k_deaths));
    }
}

TEST(VisibleScoreboardColumnsTest, ShootoutIsTheSharedColumnsWithLineInFront) {
    std::vector<ScoreboardColumn> const shootout = visibleScoreboardColumns(ModeKind::k_shootout);
    std::vector<ScoreboardColumn> const tdm = visibleScoreboardColumns(ModeKind::k_tdm);
    ASSERT_EQ(shootout.size(), tdm.size() + 1);
    for (std::size_t i = 0; i < tdm.size(); ++i) {
        EXPECT_EQ(shootout[i + 1].id, tdm[i].id) << "column " << i;
    }
}

// -- scoreRowBefore -------------------------------------------------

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

// present rows sort before absent ones, ahead of every other key.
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

// with input sorted by scoreRowBefore, a block's absent rows sit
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

// -- scoreboardRowCapacity ------------------------------------------

TEST(ScoreboardRowCapacityTest, FloorsToWholeRows) {
    EXPECT_EQ(scoreboardRowCapacity(100.0F, 10.0F, 0.0F, 1), 10U);
    EXPECT_EQ(scoreboardRowCapacity(99.0F, 10.0F, 0.0F, 1), 9U);
}

TEST(ScoreboardRowCapacityTest, TakesOneGapOffBetweenEachPairOfBlocks) {
    EXPECT_EQ(scoreboardRowCapacity(100.0F, 10.0F, 5.0F, 3), 9U);
    EXPECT_EQ(scoreboardRowCapacity(100.0F, 10.0F, 5.0F, 4), 8U);
}

TEST(ScoreboardRowCapacityTest, ZeroOrOneBlockCountsNoGap) {
    EXPECT_EQ(scoreboardRowCapacity(100.0F, 10.0F, 50.0F, 0), 10U);
    EXPECT_EQ(scoreboardRowCapacity(100.0F, 10.0F, 50.0F, 1), 10U);
}

TEST(ScoreboardRowCapacityTest, IsZeroWhenNothingFits) {
    EXPECT_EQ(scoreboardRowCapacity(9.0F, 10.0F, 0.0F, 1), 0U);
    EXPECT_EQ(scoreboardRowCapacity(0.0F, 10.0F, 0.0F, 1), 0U);
    EXPECT_EQ(scoreboardRowCapacity(20.0F, 10.0F, 30.0F, 2), 0U);
}

// -- fitScoreboardBlocks --------------------------------------------

struct TeamShape {
    std::uint8_t team_id;
    std::size_t present;
    std::size_t absent;
};

// Team-contiguous rows, present before absent, every row with distinct stats so a total can only
// match when it covers all of them.
std::vector<unbound::ScoreRow> makeBoard(std::vector<TeamShape> const& teams) {
    std::vector<unbound::ScoreRow> rows;
    for (TeamShape const& team : teams) {
        for (std::size_t i = 0; i < team.present + team.absent; ++i) {
            auto const n = static_cast<std::int64_t>(rows.size()) + 1;
            unbound::ScoreRow row = makeRow("player", team.team_id, n, n, n, n, n, n, n);
            row.score = n;
            row.present = i < team.present;
            rows.push_back(row);
        }
    }
    return rows;
}

std::size_t countKind(ScoreboardBlock const& block, ScoreboardRowKind kind) {
    return static_cast<std::size_t>(
        std::count_if(block.rows.begin(), block.rows.end(),
                      [kind](ScoreboardRow const& row) { return row.kind == kind; }));
}

std::size_t countRows(std::vector<ScoreboardBlock> const& blocks) {
    std::size_t count = 0;
    for (ScoreboardBlock const& block : blocks) count += block.rows.size();
    return count;
}

std::size_t countFixedRows(std::vector<ScoreboardBlock> const& blocks) {
    std::size_t count = 0;
    for (ScoreboardBlock const& block : blocks) {
        count += block.rows.size() - countKind(block, ScoreboardRowKind::k_player);
    }
    return count;
}

std::size_t hiddenPlayers(ScoreboardBlock const& block) {
    for (ScoreboardRow const& row : block.rows) {
        if (row.kind == ScoreboardRowKind::k_more) return row.hidden_players;
    }
    return 0;
}

std::vector<ScoreboardRowKind> fixedKinds(ScoreboardBlock const& block) {
    std::vector<ScoreboardRowKind> kinds;
    for (ScoreboardRow const& row : block.rows) {
        if (row.kind != ScoreboardRowKind::k_player && row.kind != ScoreboardRowKind::k_more) {
            kinds.push_back(row.kind);
        }
    }
    return kinds;
}

void expectSameTotals(ScoreboardBlock const& fitted, ScoreboardBlock const& original) {
    ScoreboardTotals const& got = fitted.rows.back().totals;
    ScoreboardTotals const& want = original.rows.back().totals;
    for (ScoreboardColumn const& column : k_scoreboard_columns) {
        EXPECT_EQ(got.*column.total_field, want.*column.total_field)
            << "column " << static_cast<int>(column.id);
    }
}

void expectSameBlocks(std::vector<ScoreboardBlock> const& got,
                      std::vector<ScoreboardBlock> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t b = 0; b < want.size(); ++b) {
        EXPECT_EQ(got[b].has_team, want[b].has_team);
        EXPECT_EQ(got[b].team_id, want[b].team_id);
        ASSERT_EQ(got[b].rows.size(), want[b].rows.size());
        for (std::size_t r = 0; r < want[b].rows.size(); ++r) {
            EXPECT_EQ(got[b].rows[r].kind, want[b].rows[r].kind);
            EXPECT_EQ(got[b].rows[r].player_index, want[b].rows[r].player_index);
        }
        expectSameTotals(got[b], want[b]);
    }
}

TEST(FitScoreboardBlocksTest, EmptyBoardStaysEmpty) {
    EXPECT_TRUE(fitScoreboardBlocks({}, {}, 0).empty());
    EXPECT_TRUE(fitScoreboardBlocks({}, {}, 10).empty());
}

TEST(FitScoreboardBlocksTest, BlocksAreUnchangedWhenEveryRowFits) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 3, 2}, {2, 1, 0}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);
    std::size_t const all_rows = countRows(blocks);

    expectSameBlocks(fitScoreboardBlocks(blocks, rows, all_rows), blocks);
    expectSameBlocks(fitScoreboardBlocks(blocks, rows, all_rows + 5), blocks);
}

TEST(FitScoreboardBlocksTest, OneRowShortDropsEveryAbsentRowOnEveryBlock) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 1, 1}, {2, 2, 2}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    std::vector<ScoreboardBlock> const fitted =
        fitScoreboardBlocks(blocks, rows, countRows(blocks) - 1);

    for (ScoreboardBlock const& block : fitted) {
        for (ScoreboardRow const& row : block.rows) {
            if (row.kind == ScoreboardRowKind::k_player) {
                EXPECT_TRUE(rows[row.player_index].present);
            }
        }
    }
}

TEST(FitScoreboardBlocksTest, EqualTeamsShareTheRowsEvenly) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 5, 0}, {2, 5, 0}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    std::vector<ScoreboardBlock> const fitted =
        fitScoreboardBlocks(blocks, rows, countFixedRows(blocks) + 6);

    ASSERT_EQ(fitted.size(), 2U);
    for (ScoreboardBlock const& block : fitted) {
        EXPECT_EQ(countKind(block, ScoreboardRowKind::k_player), 2U);
        EXPECT_EQ(countKind(block, ScoreboardRowKind::k_more), 1U);
        EXPECT_EQ(hiddenPlayers(block), 3U);
    }
}

TEST(FitScoreboardBlocksTest, OddRowGoesToTheEarlierBlock) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 4, 0}, {2, 4, 0}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    std::vector<ScoreboardBlock> const fitted =
        fitScoreboardBlocks(blocks, rows, countFixedRows(blocks) + 3);

    ASSERT_EQ(fitted.size(), 2U);
    EXPECT_EQ(countKind(fitted[0], ScoreboardRowKind::k_player), 1U);
    EXPECT_EQ(hiddenPlayers(fitted[0]), 3U);
    EXPECT_EQ(countKind(fitted[1], ScoreboardRowKind::k_player), 0U);
    EXPECT_EQ(hiddenPlayers(fitted[1]), 4U);
}

TEST(FitScoreboardBlocksTest, ShortTeamCedesWhatItDoesNotNeed) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 1, 0}, {2, 8, 0}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    std::vector<ScoreboardBlock> const fitted =
        fitScoreboardBlocks(blocks, rows, countFixedRows(blocks) + 6);

    ASSERT_EQ(fitted.size(), 2U);
    EXPECT_EQ(countKind(fitted[0], ScoreboardRowKind::k_player), 1U);
    EXPECT_EQ(countKind(fitted[0], ScoreboardRowKind::k_more), 0U);
    EXPECT_EQ(countKind(fitted[1], ScoreboardRowKind::k_player), 4U);
    EXPECT_EQ(hiddenPlayers(fitted[1]), 4U);
}

TEST(FitScoreboardBlocksTest, MoreRowCountsHiddenPresentAndAbsentPlayers) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 3, 2}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    std::vector<ScoreboardBlock> const fitted =
        fitScoreboardBlocks(blocks, rows, countFixedRows(blocks) + 3);

    ASSERT_EQ(fitted.size(), 1U);
    EXPECT_EQ(countKind(fitted[0], ScoreboardRowKind::k_player), 2U);
    EXPECT_EQ(hiddenPlayers(fitted[0]), 3U);
}

TEST(FitScoreboardBlocksTest, BlockDealtAllItWantsShowsPresentPlayersAndCountsItsAbsentOnes) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 2, 3}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    std::vector<ScoreboardBlock> const fitted =
        fitScoreboardBlocks(blocks, rows, countFixedRows(blocks) + 3);

    ASSERT_EQ(fitted.size(), 1U);
    EXPECT_EQ(countKind(fitted[0], ScoreboardRowKind::k_player), 2U);
    EXPECT_EQ(hiddenPlayers(fitted[0]), 3U);
}

TEST(FitScoreboardBlocksTest, BlockOfOnlyAbsentPlayersCollapsesToItsMoreRow) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 0, 3}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    std::vector<ScoreboardBlock> const fitted =
        fitScoreboardBlocks(blocks, rows, countFixedRows(blocks) + 2);

    ASSERT_EQ(fitted.size(), 1U);
    EXPECT_EQ(countKind(fitted[0], ScoreboardRowKind::k_player), 0U);
    EXPECT_EQ(hiddenPlayers(fitted[0]), 3U);
}

TEST(FitScoreboardBlocksTest, ShownPlayersAreTheTopPresentScorersBestFirst) {
    std::vector<unbound::ScoreRow> rows = makeBoard({{1, 5, 0}});
    rows[0].present = false;
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    std::vector<ScoreboardBlock> const fitted =
        fitScoreboardBlocks(blocks, rows, countFixedRows(blocks) + 3);

    ASSERT_EQ(fitted.size(), 1U);
    std::vector<std::size_t> shown;
    for (ScoreboardRow const& row : fitted[0].rows) {
        if (row.kind == ScoreboardRowKind::k_player) shown.push_back(row.player_index);
    }
    EXPECT_EQ(shown, (std::vector<std::size_t>{4, 3}));
}

TEST(FitScoreboardBlocksTest, MoreRowIsTheLastRowBeforeTheTotal) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 5, 1}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    std::vector<ScoreboardBlock> const fitted =
        fitScoreboardBlocks(blocks, rows, countFixedRows(blocks) + 2);

    ASSERT_EQ(fitted.size(), 1U);
    std::vector<ScoreboardRow> const& fitted_rows = fitted[0].rows;
    ASSERT_GE(fitted_rows.size(), 2U);
    EXPECT_EQ(fitted_rows.back().kind, ScoreboardRowKind::k_total);
    EXPECT_EQ(fitted_rows[fitted_rows.size() - 2].kind, ScoreboardRowKind::k_more);
}

TEST(FitScoreboardBlocksTest, BlockDealtNoRowShowsNeitherPlayersNorAMoreRow) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 3, 0}, {2, 3, 0}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    std::vector<ScoreboardBlock> const fitted =
        fitScoreboardBlocks(blocks, rows, countFixedRows(blocks) + 1);

    ASSERT_EQ(fitted.size(), 2U);
    EXPECT_EQ(hiddenPlayers(fitted[0]), 3U);
    EXPECT_EQ(countKind(fitted[1], ScoreboardRowKind::k_player), 0U);
    EXPECT_EQ(countKind(fitted[1], ScoreboardRowKind::k_more), 0U);
}

TEST(FitScoreboardBlocksTest, CapacityBelowTheFixedRowsStillReturnsThemAll) {
    std::vector<unbound::ScoreRow> const rows = makeBoard({{1, 3, 1}, {2, 3, 0}});
    std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);

    for (std::size_t capacity : {std::size_t{0}, countFixedRows(blocks) - 1}) {
        std::vector<ScoreboardBlock> const fitted = fitScoreboardBlocks(blocks, rows, capacity);

        ASSERT_EQ(fitted.size(), blocks.size());
        EXPECT_EQ(countRows(fitted), countFixedRows(blocks));
        for (std::size_t b = 0; b < blocks.size(); ++b) {
            EXPECT_EQ(fixedKinds(fitted[b]), fixedKinds(blocks[b]));
            expectSameTotals(fitted[b], blocks[b]);
        }
    }
}

// Every documented property at once, across the capacity range of each board shape: teamless,
// a team-0 group on a teamed board, two to four teams, short teams, absent players.
TEST(FitScoreboardBlocksTest, OverflowKeepsItsPropertiesAtEveryCapacity) {
    std::vector<std::vector<TeamShape>> const boards{
        {{0, 7, 2}},
        {{0, 1, 1}, {1, 6, 0}},
        {{1, 6, 0}, {2, 1, 0}},
        {{1, 4, 3}, {2, 0, 2}, {3, 5, 0}},
        {{1, 6, 0}, {2, 1, 0}, {3, 6, 1}, {4, 3, 0}},
        {{1, 8, 2}, {2, 8, 2}, {3, 8, 2}, {4, 8, 2}},
    };

    for (std::vector<TeamShape> const& board : boards) {
        std::vector<unbound::ScoreRow> const rows = makeBoard(board);
        std::vector<ScoreboardBlock> const blocks = layoutScoreboard(rows);
        ASSERT_EQ(blocks.size(), board.size());
        std::size_t const fixed = countFixedRows(blocks);

        for (std::size_t capacity = 0; capacity < countRows(blocks); ++capacity) {
            SCOPED_TRACE(testing::Message() << "blocks " << board.size() << " cap " << capacity);
            std::vector<ScoreboardBlock> const fitted = fitScoreboardBlocks(blocks, rows, capacity);
            ASSERT_EQ(fitted.size(), blocks.size());
            EXPECT_LE(countRows(fitted), std::max(capacity, fixed));

            std::size_t wanted_sum = 0;
            std::size_t dealt_sum = 0;
            std::size_t fewest_short = rows.size() + 1;
            std::size_t most_short = 0;
            for (std::size_t b = 0; b < blocks.size(); ++b) {
                TeamShape const& team = board[b];
                ScoreboardBlock const& block = fitted[b];
                EXPECT_EQ(block.has_team, blocks[b].has_team);
                EXPECT_EQ(block.team_id, blocks[b].team_id);
                EXPECT_EQ(fixedKinds(block), fixedKinds(blocks[b]));
                expectSameTotals(block, blocks[b]);

                std::size_t const shown = countKind(block, ScoreboardRowKind::k_player);
                std::size_t const more = countKind(block, ScoreboardRowKind::k_more);
                EXPECT_LE(more, 1U);
                EXPECT_LE(shown, team.present);
                if (more == 1) {
                    EXPECT_EQ(shown + hiddenPlayers(block), team.present + team.absent);
                } else {
                    EXPECT_TRUE(shown == 0 || (shown == team.present && team.absent == 0));
                }

                std::size_t const wanted = team.present + (team.absent > 0 ? 1U : 0U);
                std::size_t const dealt = shown + more;
                wanted_sum += wanted;
                dealt_sum += dealt;
                if (dealt < wanted) {
                    fewest_short = std::min(fewest_short, dealt);
                    most_short = std::max(most_short, dealt);
                }
            }
            std::size_t const spare = capacity > fixed ? capacity - fixed : 0;
            EXPECT_EQ(dealt_sum, std::min(spare, wanted_sum));
            if (most_short > 0) {
                EXPECT_LE(most_short - fewest_short, 1U);
            }
        }
    }
}

// -- scoreboardPlayerText ----------------------------------------------------------------------

TEST(ScoreboardPlayerTextTest, EachRolesTagPrecedesTheNameWithTwoSpaces) {
    for (std::size_t i = 0; i < k_player_role_count; ++i) {
        auto const role = static_cast<PlayerRole>(i);
        unbound::ScoreRow row;
        row.name = "Benjamin";
        row.role = role;
        EXPECT_EQ(scoreboardPlayerText(row),
                  std::string{playerRoleAbbreviation(role)} + "  Benjamin");
    }
}

TEST(ScoreboardPlayerTextTest, NoRoleIsTheNameAlone) {
    unbound::ScoreRow row;
    row.name = "Benjamin";
    EXPECT_EQ(scoreboardPlayerText(row), "Benjamin");
}

TEST(ScoreboardPlayerTextTest, ARoleWithAnEmptyNameIsTheTagAndTwoSpaces) {
    unbound::ScoreRow row;
    row.role = PlayerRole::k_defense;
    EXPECT_EQ(scoreboardPlayerText(row),
              std::string{playerRoleAbbreviation(PlayerRole::k_defense)} + "  ");
}

}  // namespace
}  // namespace unbound::ui
