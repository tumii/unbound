/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/match_summary_layout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/accuracy.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound::ui {
namespace {

using weapon::WeaponType;

SummaryRow makeRow(std::uint64_t id, char const* name, std::uint8_t team, std::int64_t kills = 0,
                   std::int64_t deaths = 0, std::int64_t dealt = 0, bool present = true) {
    SummaryRow row;
    row.agent_id = id;
    row.name = name;
    row.team_id = team;
    row.present = present;
    row.base.kills = kills;
    row.base.deaths = deaths;
    row.base.damage_dealt = dealt;
    return row;
}

std::vector<std::string> namesOf(SummaryBlock const& block) {
    std::vector<std::string> out;
    for (auto const& p : block.players) out.push_back(p.name);
    return out;
}

std::vector<std::uint8_t> teamsOf(MatchSummaryLayout const& layout) {
    std::vector<std::uint8_t> out;
    for (auto const& b : layout.blocks) out.push_back(b.team_id);
    return out;
}

MatchSummary tdmSummary(std::vector<SummaryRow> rows) {
    MatchSummary s;
    s.kind = MatchSummaryKind::k_map;
    s.mode = ModeKind::k_tdm;
    s.rows = std::move(rows);
    return s;
}

// ---- MatchSummaryLayoutCache ----

TEST(MatchSummaryLayoutCacheTest, LaysOutEachSummaryShownAsLayoutMatchSummaryDoes) {
    auto const first = std::make_shared<MatchSummary const>(
        tdmSummary({makeRow(1, "alpha", 1, 3), makeRow(2, "bravo", 2, 1)}));
    auto const second = std::make_shared<MatchSummary const>(
        tdmSummary({makeRow(3, "charlie", 1, 5), makeRow(4, "delta", 2, 2)}));
    MatchSummaryLayoutCache cache;

    for (std::shared_ptr<MatchSummary const> const& summary : {first, first, second, first}) {
        MatchSummaryLayout const expected = layoutMatchSummary(*summary, render::SpeedUnit::k_kmh);
        MatchSummaryLayout const& shown = cache.layoutFor(summary, render::SpeedUnit::k_kmh);
        EXPECT_EQ(shown.title, expected.title);
        EXPECT_EQ(shown.verdict, expected.verdict);
        EXPECT_EQ(shown.headers, expected.headers);
        ASSERT_EQ(shown.blocks.size(), expected.blocks.size());
        for (std::size_t b = 0; b < shown.blocks.size(); ++b) {
            EXPECT_EQ(namesOf(shown.blocks[b]), namesOf(expected.blocks[b]));
        }
    }
}

TEST(MatchSummaryLayoutCacheTest, ClearLaysTheSameSummaryOutAgain) {
    auto const summary = std::make_shared<MatchSummary const>(
        tdmSummary({makeRow(1, "alpha", 1, 3), makeRow(2, "bravo", 2, 1)}));
    MatchSummaryLayoutCache cache;
    std::string const title = cache.layoutFor(summary, render::SpeedUnit::k_ms).title;
    cache.clear();
    EXPECT_EQ(cache.layoutFor(summary, render::SpeedUnit::k_ms).title, title);
}

// ---- layoutMatchSummary: any number of rows ----

TEST(MatchSummaryLayoutTest, MoreRowsThanAFullServerAreAllLaidOut) {
    std::vector<SummaryRow> rows;
    for (int i = 0; i < 150; ++i) {
        rows.push_back(
            makeRow(static_cast<std::uint64_t>(i), "p", static_cast<std::uint8_t>(1 + i % 2)));
    }
    MatchSummaryLayout const layout =
        layoutMatchSummary(tdmSummary(std::move(rows)), render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 2U);
    EXPECT_EQ(layout.blocks[0].players.size(), 75U);
    EXPECT_EQ(layout.blocks[1].players.size(), 75U);
}

// ---- summaryColumns / summaryHeader ----

TEST(MatchSummaryLayoutTest, CtfColumnsAreTheFlagList) {
    std::vector<SummaryColumnId> const expected{
        SummaryColumnId::k_role,
        SummaryColumnId::k_kills,
        SummaryColumnId::k_assists,
        SummaryColumnId::k_captures,
        SummaryColumnId::k_capture_assists,
        SummaryColumnId::k_grabs,
        SummaryColumnId::k_carrier_kills,
        SummaryColumnId::k_carrier_assists,
        SummaryColumnId::k_returns,
        SummaryColumnId::k_spotted,
        SummaryColumnId::k_score,
    };
    EXPECT_EQ(summaryColumns(ModeKind::k_ctf), expected);
}

TEST(MatchSummaryLayoutTest, DuelColumnsAreTheDuelList) {
    std::vector<SummaryColumnId> const expected{
        SummaryColumnId::k_kills,           SummaryColumnId::k_deaths,
        SummaryColumnId::k_damage_dealt,    SummaryColumnId::k_damage_taken,
        SummaryColumnId::k_midairs,         SummaryColumnId::k_damage_per_kill,
        SummaryColumnId::k_taken_per_death, SummaryColumnId::k_score,
    };
    EXPECT_EQ(summaryColumns(ModeKind::k_duel), expected);
}

TEST(MatchSummaryLayoutTest, OtherModesAddAssistsAfterDeathsToTheDuelList) {
    std::vector<SummaryColumnId> expected = summaryColumns(ModeKind::k_duel);
    auto const deaths = std::find(expected.begin(), expected.end(), SummaryColumnId::k_deaths);
    expected.insert(deaths + 1, SummaryColumnId::k_assists);
    EXPECT_EQ(summaryColumns(ModeKind::k_tdm), expected);
    EXPECT_EQ(summaryColumns(ModeKind::k_ffa), expected);
}

TEST(MatchSummaryLayoutTest, HeadersAreDistinctNonEmptyAndNeverSayFlag) {
    std::set<std::string_view> seen;
    for (int c = 0; c <= static_cast<int>(SummaryColumnId::k_spotted); ++c) {
        std::string_view const h = summaryHeader(static_cast<SummaryColumnId>(c));
        EXPECT_FALSE(h.empty());
        EXPECT_EQ(h.find("Flag"), std::string_view::npos) << h;
        seen.insert(h);
    }
    EXPECT_EQ(seen.size(), static_cast<std::size_t>(SummaryColumnId::k_spotted) + 1);
}

// ---- summaryCell ----

TEST(MatchSummaryLayoutTest, CellsReadTheirSourceFields) {
    SummaryRow row;
    row.base.kills = 11;
    row.base.deaths = 12;
    row.base.damage_dealt = 13;
    row.base.damage_taken = 14;
    row.base.midairs = 15;
    row.base.captures = 16;
    row.base.returns = 17;
    row.stats.assists = 21;
    row.stats.capture_assists = 22;
    row.stats.grabs = 23;
    row.stats.carrier_kills = 24;
    row.stats.carrier_assists = 25;
    row.stats.spotted_carriers = 26;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_kills, row), "11");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_deaths, row), "12");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_damage_dealt, row), "13");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_damage_taken, row), "14");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_midairs, row), "15");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_captures, row), "16");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_returns, row), "17");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_assists, row), "21");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_capture_assists, row), "22");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_grabs, row), "23");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_carrier_kills, row), "24");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_carrier_assists, row), "25");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_spotted, row), "26");
}

TEST(MatchSummaryLayoutTest, DamagePerKillIsDashWithoutKillsElseIntegerDivision) {
    SummaryRow row;
    row.base.damage_dealt = 250;
    row.base.kills = 0;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_damage_per_kill, row), "-");
    row.base.kills = 1;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_damage_per_kill, row), "250");
    row.base.kills = 3;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_damage_per_kill, row), "83");
}

TEST(MatchSummaryLayoutTest, TakenPerDeathTreatsZeroDeathsAsOne) {
    SummaryRow row;
    row.base.damage_taken = 170;
    row.base.deaths = 0;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_taken_per_death, row), "170");
    row.base.deaths = 4;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_taken_per_death, row), "42");
}

TEST(MatchSummaryLayoutTest, RoleCellNamesEachRole) {
    SummaryRow row;
    row.role = PlayerRole::k_offense;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_role, row), "OFF");
    row.role = PlayerRole::k_defense;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_role, row), "DEF");
    row.role = PlayerRole::k_flex;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_role, row), "FLX");
    row.role = PlayerRole::k_capper;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_role, row), "CAP");
    row.role = PlayerRole::k_on_flag;
    EXPECT_EQ(summaryCell(SummaryColumnId::k_role, row), "FLG");
}

// ---- accuracyRanking ----

MatchStatsRow withWeapons(int n) {
    // Weapons k_sword + i, accuracy strictly decreasing with i.
    MatchStatsRow row;
    for (int i = 0; i < n; ++i) {
        auto const w = static_cast<WeaponType>(static_cast<int>(WeaponType::k_sword) + i);
        row.accuracy[w] = WeaponAccuracy{.fired = 100, .hit = 90 - (i * 10)};
    }
    return row;
}

void expectDisjoint(std::vector<AccuracyLine> const& a, std::vector<AccuracyLine> const& b) {
    for (auto const& x : a) {
        for (auto const& y : b) EXPECT_NE(x.weapon, y.weapon);
    }
}

TEST(MatchSummaryLayoutTest, AccuracyRankingSizesFollowTheQualifyingCount) {
    struct Case {
        int n;
        std::size_t first;
        std::size_t second;
    };
    for (Case const c : {Case{0, 0, 0}, Case{1, 1, 0}, Case{3, 3, 0}, Case{4, 3, 1}, Case{6, 3, 3},
                         Case{7, 3, 3}}) {
        auto const [first, second] = accuracyRanking(withWeapons(c.n));
        EXPECT_EQ(first.size(), c.first) << c.n;
        EXPECT_EQ(second.size(), c.second) << c.n;
        expectDisjoint(first, second);
    }
}

TEST(MatchSummaryLayoutTest, AccuracyRankingOrdersBestFirstAndWorstFirst) {
    auto const [first, second] = accuracyRanking(withWeapons(7));
    ASSERT_EQ(first.size(), 3U);
    ASSERT_EQ(second.size(), 3U);
    EXPECT_GT(first[0].per_mille, first[1].per_mille);
    EXPECT_GT(first[1].per_mille, first[2].per_mille);
    // second: the worst three, worst first.
    EXPECT_LT(second[0].per_mille, second[1].per_mille);
    EXPECT_LT(second[1].per_mille, second[2].per_mille);
    EXPECT_EQ(second[0].per_mille, 300);  // the 7th weapon: 30 / 100
}

TEST(MatchSummaryLayoutTest, AccuracyRankingNeedsTheMinimumRounds) {
    MatchStatsRow row;
    row.accuracy[WeaponType::k_pistol] = WeaponAccuracy{.fired = k_accuracy_min_rounds, .hit = 1};
    row.accuracy[WeaponType::k_shotgun] =
        WeaponAccuracy{.fired = k_accuracy_min_rounds - 1, .hit = 1};
    auto const [first, second] = accuracyRanking(row);
    ASSERT_EQ(first.size(), 1U);
    EXPECT_EQ(first[0].weapon, WeaponType::k_pistol);
    EXPECT_TRUE(second.empty());
}

TEST(MatchSummaryLayoutTest, AccuracyTieBrokenByFiredThenWeaponValue) {
    MatchStatsRow row;
    row.accuracy[WeaponType::k_thumper] = WeaponAccuracy{.fired = 40, .hit = 20};
    row.accuracy[WeaponType::k_shotgun] = WeaponAccuracy{.fired = 20, .hit = 10};
    row.accuracy[WeaponType::k_pistol] = WeaponAccuracy{.fired = 20, .hit = 10};
    auto const [first, second] = accuracyRanking(row);
    ASSERT_EQ(first.size(), 3U);
    EXPECT_EQ(first[0].weapon, WeaponType::k_thumper);
    EXPECT_EQ(first[1].weapon, WeaponType::k_pistol);
    EXPECT_EQ(first[2].weapon, WeaponType::k_shotgun);
}

TEST(MatchSummaryLayoutTest, AccuracyTextRoundsPerMilleToPercent) {
    MatchStatsRow row;
    row.accuracy[WeaponType::k_pistol] = WeaponAccuracy{.fired = 1000, .hit = 545};
    row.accuracy[WeaponType::k_shotgun] = WeaponAccuracy{.fired = 1000, .hit = 544};
    auto const [first, second] = accuracyRanking(row);
    ASSERT_EQ(first.size(), 2U);
    EXPECT_EQ(first[0].per_mille, 545);
    EXPECT_EQ(first[0].text, std::string(weapon::displayName(WeaponType::k_pistol)) + " 55%");
    EXPECT_EQ(first[1].per_mille, 544);
    EXPECT_EQ(first[1].text, std::string(weapon::displayName(WeaponType::k_shotgun)) + " 54%");
}

// ---- layoutMatchSummary ----

TEST(MatchSummaryLayoutTest, BlocksAreNumberedTeamsThenTeamZeroThenSpectators) {
    MatchSummary const s = tdmSummary({makeRow(1, "a", k_spectator_team), makeRow(2, "b", 0),
                                       makeRow(3, "c", 2), makeRow(4, "d", 1)});
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    EXPECT_EQ(teamsOf(layout), (std::vector<std::uint8_t>{1, 2, 0, k_spectator_team}));
    EXPECT_EQ(layout.kind, SummaryLayoutKind::k_table);
    EXPECT_EQ(layout.columns, summaryColumns(ModeKind::k_tdm));
    ASSERT_EQ(layout.headers.size(), layout.columns.size());
    for (std::size_t i = 0; i < layout.columns.size(); ++i) {
        EXPECT_EQ(layout.headers[i], summaryHeader(layout.columns[i]));
    }
    for (auto const& b : layout.blocks) {
        for (auto const& p : b.players) EXPECT_EQ(p.cells.size(), layout.columns.size());
    }
}

TEST(MatchSummaryLayoutTest, RowsPresentFirstThenKillsDeathsDamageName) {
    // Each adjacent pair differs only in the next key.
    MatchSummary const s = tdmSummary({
        makeRow(1, "absent", 1, 99, 0, 999, false),
        makeRow(2, "z_dmg_lo", 1, 5, 2, 10),
        makeRow(3, "z_dmg_hi", 1, 5, 2, 20),
        makeRow(4, "z_more_deaths", 1, 5, 3, 20),
        makeRow(5, "z_fewer_kills", 1, 4, 0, 0),
        makeRow(6, "most_kills", 1, 6, 9, 0),
        makeRow(7, "b_name", 1, 5, 2, 10),
    });
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(namesOf(layout.blocks[0]),
              (std::vector<std::string>{"most_kills", "z_dmg_hi", "b_name", "z_dmg_lo",
                                        "z_more_deaths", "z_fewer_kills", "absent"}));
}

TEST(MatchSummaryLayoutTest, CtfRowsSortByCapturesBeforeKills) {
    MatchSummary s = tdmSummary({makeRow(1, "killer", 1, 9, 0, 0), makeRow(2, "capper", 1, 1, 0, 0),
                                 makeRow(3, "b", 1, 1, 0, 50), makeRow(4, "a", 1, 1, 0, 50)});
    s.mode = ModeKind::k_ctf;
    s.rows[1].base.captures = 2;
    s.rows[1].base.deaths = 50;  // deaths are not a CTF key
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"capper", "killer", "a", "b"}));
}

TEST(MatchSummaryLayoutTest, TeamScoreAndTeamWinner) {
    MatchSummary s = tdmSummary({makeRow(1, "a", 1), makeRow(2, "b", 2), makeRow(3, "c", 0)});
    s.team_scores[0] = 77;
    s.team_scores[1] = 5;
    s.team_scores[2] = 9;
    s.winner_team = 2;
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 3U);
    EXPECT_EQ(layout.blocks[0].team_score, 5);
    EXPECT_FALSE(layout.blocks[0].winner);
    EXPECT_EQ(layout.blocks[1].team_score, 9);
    EXPECT_TRUE(layout.blocks[1].winner);
    EXPECT_EQ(layout.blocks[2].team_score, 0);
    EXPECT_FALSE(layout.blocks[2].winner);
    EXPECT_EQ(layout.verdict, teamDisplayName(2) + " WINS");
    EXPECT_EQ(layout.title, "MATCH OVER");
}

TEST(MatchSummaryLayoutTest, TeamlessWinnerFlagsThePlayer) {
    MatchSummary s = tdmSummary({makeRow(1, "alice", 0), makeRow(2, "bob", 0)});
    s.mode = ModeKind::k_ffa;
    s.winner_agent = 2;
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    EXPECT_EQ(layout.verdict, "bob WINS");
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_FALSE(layout.blocks[0].winner);
    for (auto const& p : layout.blocks[0].players) EXPECT_EQ(p.winner, p.agent_id == 2);
}

TEST(MatchSummaryLayoutTest, UnknownWinnerAgentNamesQuestionMark) {
    MatchSummary s = tdmSummary({makeRow(1, "alice", 0)});
    s.winner_agent = 42;
    EXPECT_EQ(layoutMatchSummary(s, render::SpeedUnit::k_kmh).verdict, "? WINS");
}

TEST(MatchSummaryLayoutTest, DrawHasNoWinners) {
    MatchSummary const s = tdmSummary({makeRow(1, "a", 1), makeRow(2, "b", 2)});
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    EXPECT_EQ(layout.verdict, "DRAW");
    for (auto const& b : layout.blocks) {
        EXPECT_FALSE(b.winner);
        for (auto const& p : b.players) EXPECT_FALSE(p.winner);
    }
}

TEST(MatchSummaryLayoutTest, NoWinnerAgentIsADrawWithNoFlaggedPlayer) {
    MatchSummary s = tdmSummary({makeRow(0, "ego", 0), makeRow(2, "bob", 0)});
    s.mode = ModeKind::k_ffa;
    s.winner_agent = std::nullopt;
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    EXPECT_EQ(layout.verdict, "DRAW");
    for (auto const& b : layout.blocks) {
        for (auto const& p : b.players) EXPECT_FALSE(p.winner) << p.agent_id;
    }
}

TEST(MatchSummaryLayoutTest, AgentZeroAsWinnerNamesAndFlagsItsRow) {
    MatchSummary s = tdmSummary({makeRow(0, "ego", 0), makeRow(2, "bob", 0)});
    s.mode = ModeKind::k_ffa;
    s.winner_agent = 0;
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    EXPECT_EQ(layout.verdict, "ego WINS");
    ASSERT_EQ(layout.blocks.size(), 1U);
    for (auto const& p : layout.blocks[0].players) EXPECT_EQ(p.winner, p.agent_id == 0);
}

TEST(MatchSummaryLayoutTest, ANonZeroWinnerNextToAnAgentZeroRowFlagsOnlyTheWinner) {
    MatchSummary s = tdmSummary({makeRow(0, "ego", 0), makeRow(2, "bob", 0)});
    s.mode = ModeKind::k_ffa;
    s.winner_agent = 2;
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    EXPECT_EQ(layout.verdict, "bob WINS");
    ASSERT_EQ(layout.blocks.size(), 1U);
    for (auto const& p : layout.blocks[0].players) EXPECT_EQ(p.winner, p.agent_id == 2);
}

TEST(MatchSummaryLayoutTest, AWinnerAgentZeroWithoutARowNamesQuestionMark) {
    MatchSummary s = tdmSummary({makeRow(1, "alice", 0)});
    s.winner_agent = 0;
    EXPECT_EQ(layoutMatchSummary(s, render::SpeedUnit::k_kmh).verdict, "? WINS");
}

TEST(MatchSummaryLayoutTest, ATeamWinnerTakesPrecedenceOverTheWinnerAgent) {
    MatchSummary s = tdmSummary({makeRow(0, "ego", 1), makeRow(2, "bob", 2)});
    s.winner_team = 2;
    s.winner_agent = 0;
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    EXPECT_EQ(layout.verdict, teamDisplayName(2) + " WINS");
}

TEST(MatchSummaryLayoutTest, DuelSetIsTwoCardsTeamOneThenTwo) {
    MatchSummary s;
    s.kind = MatchSummaryKind::k_match;
    s.mode = ModeKind::k_duel;
    s.round_index = 2;
    s.rows = {makeRow(1, "spec1", k_spectator_team), makeRow(2, "two", 2), makeRow(3, "spec2", 0),
              makeRow(4, "one", 1)};
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    EXPECT_EQ(layout.kind, SummaryLayoutKind::k_duel_cards);
    EXPECT_EQ(layout.title, "SET 3");
    ASSERT_EQ(layout.blocks.size(), 2U);
    EXPECT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"one"}));
    EXPECT_EQ(namesOf(layout.blocks[1]), (std::vector<std::string>{"two"}));
}

TEST(MatchSummaryLayoutTest, DuelSetWithOneDuelistIsOneCard) {
    MatchSummary s;
    s.kind = MatchSummaryKind::k_match;
    s.mode = ModeKind::k_duel;
    s.rows = {makeRow(2, "two", 2), makeRow(3, "spec", k_spectator_team)};
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"two"}));
}

TEST(MatchSummaryLayoutTest, DuelMapIsOneTableOfEveryRow) {
    MatchSummary s;
    s.kind = MatchSummaryKind::k_map;
    s.mode = ModeKind::k_duel;
    s.rows = {makeRow(1, "a", 1), makeRow(2, "b", 2), makeRow(3, "c", k_spectator_team)};
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    EXPECT_EQ(layout.kind, SummaryLayoutKind::k_table);
    EXPECT_EQ(layout.title, "MAP OVER");
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(layout.blocks[0].team_id, 0U);
    EXPECT_EQ(layout.blocks[0].players.size(), 3U);
}

TEST(MatchSummaryLayoutTest, AccuracyLinesForTdmButNotCtf) {
    SummaryRow row = makeRow(1, "a", 1);
    row.stats = withWeapons(4);
    MatchSummary s = tdmSummary({row});
    auto const tdm = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    auto const [first, second] = accuracyRanking(row.stats);
    ASSERT_EQ(tdm.blocks.size(), 1U);
    EXPECT_EQ(tdm.blocks[0].players[0].top.size(), first.size());
    EXPECT_EQ(tdm.blocks[0].players[0].flop.size(), second.size());
    s.mode = ModeKind::k_ctf;
    auto const ctf = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    EXPECT_TRUE(ctf.blocks[0].players[0].top.empty());
    EXPECT_TRUE(ctf.blocks[0].players[0].flop.empty());
    EXPECT_EQ(ctf.title, "MATCH OVER");
}

TEST(MatchSummaryLayoutTest, AwardLinesKeepOrderNameUnknownAndCarryMoments) {
    MatchSummary s = tdmSummary({makeRow(1, "alice", 1)});
    Award with_moment{.kind = AwardKind::k_longest_midair_kill, .agent_id = 1, .value = 20'000};
    with_moment.moment =
        StatHighlight{.value = 20'000, .tick = tickFromNanos(5'000'000), .set = true};
    Award const count{.kind = AwardKind::k_most_midairs, .agent_id = 99, .value = 4};
    s.awards = {with_moment, count};
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.awards.size(), 2U);
    EXPECT_EQ(layout.awards[0].kind, AwardKind::k_longest_midair_kill);
    EXPECT_EQ(layout.awards[0].label, awardLabel(AwardKind::k_longest_midair_kill));
    EXPECT_EQ(layout.awards[0].player, "alice");
    EXPECT_EQ(layout.awards[0].value, awardValueText(with_moment, render::SpeedUnit::k_kmh));
    ASSERT_TRUE(layout.awards[0].moment_tick.has_value());
    EXPECT_TRUE(*layout.awards[0].moment_tick == tickFromNanos(5'000'000));
    EXPECT_EQ(layout.awards[1].kind, AwardKind::k_most_midairs);
    EXPECT_EQ(layout.awards[1].agent_id, 99U);
    EXPECT_EQ(layout.awards[1].player, "?");
    EXPECT_FALSE(layout.awards[1].moment_tick.has_value());
}

// ---- score column ----

MatchSummary ffaSummary(std::vector<SummaryRow> rows) {
    MatchSummary s = tdmSummary(std::move(rows));
    s.mode = ModeKind::k_ffa;
    return s;
}

SummaryRow scored(SummaryRow row, std::int64_t score) {
    row.score = score;
    return row;
}

TEST(MatchSummaryLayoutTest, EveryModeEndsInTheScoreColumnExactlyOnce) {
    for (ModeKind const mode : k_all_mode_kinds) {
        std::vector<SummaryColumnId> const columns = summaryColumns(mode);
        ASSERT_FALSE(columns.empty()) << static_cast<int>(mode);
        EXPECT_EQ(columns.back(), SummaryColumnId::k_score) << static_cast<int>(mode);
        EXPECT_EQ(std::count(columns.begin(), columns.end(), SummaryColumnId::k_score), 1)
            << static_cast<int>(mode);
    }
}

TEST(MatchSummaryLayoutTest, ScoreHeaderIsScoreAndDistinctFromTheOthers) {
    EXPECT_EQ(summaryHeader(SummaryColumnId::k_score), "Score");
    for (int c = 0; c < static_cast<int>(SummaryColumnId::k_score); ++c) {
        EXPECT_NE(summaryHeader(static_cast<SummaryColumnId>(c)), "Score") << c;
    }
}

TEST(MatchSummaryLayoutTest, ScoreCellIsTheDecimalScoreWithItsSign) {
    SummaryRow row;
    row.base.kills = 7;  // the score cell reads row.score, never the stats
    EXPECT_EQ(summaryCell(SummaryColumnId::k_score, scored(row, 0)), "0");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_score, scored(row, 312)), "312");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_score, scored(row, -4)), "-4");
    EXPECT_EQ(summaryCell(SummaryColumnId::k_score, scored(row, INT64_MAX)),
              std::to_string(INT64_MAX));
    EXPECT_EQ(summaryCell(SummaryColumnId::k_score, scored(row, INT64_MIN)),
              std::to_string(INT64_MIN));
}

TEST(MatchSummaryLayoutTest, FfaRowsSortByScoreBeforeKills) {
    MatchSummary const s = ffaSummary({
        scored(makeRow(1, "killer", 0, 9, 0, 900), 5),
        scored(makeRow(2, "carrier", 0, 1, 5, 10), 40),
    });
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"carrier", "killer"}));
}

TEST(MatchSummaryLayoutTest, FfaEqualScoresFallBackToKillsDeathsDamageName) {
    // Every row scores the same; each adjacent pair differs only in the next key.
    MatchSummary const s = ffaSummary({
        scored(makeRow(2, "z_dmg_lo", 0, 5, 2, 10), 20),
        scored(makeRow(3, "z_dmg_hi", 0, 5, 2, 20), 20),
        scored(makeRow(4, "z_more_deaths", 0, 5, 3, 20), 20),
        scored(makeRow(5, "z_fewer_kills", 0, 4, 0, 0), 20),
        scored(makeRow(6, "most_kills", 0, 6, 9, 0), 20),
        scored(makeRow(7, "b_name", 0, 5, 2, 10), 20),
    });
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(namesOf(layout.blocks[0]),
              (std::vector<std::string>{"most_kills", "z_dmg_hi", "b_name", "z_dmg_lo",
                                        "z_more_deaths", "z_fewer_kills"}));
}

TEST(MatchSummaryLayoutTest, FfaAbsentRowWithTheTopScoreStaysBelowPresentRows) {
    MatchSummary const s = ffaSummary({
        scored(makeRow(1, "gone", 0, 50, 0, 0, false), 1000),
        scored(makeRow(2, "low", 0, 0, 0, 0), -3),
        scored(makeRow(3, "high", 0, 0, 0, 0), 2),
    });
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"high", "low", "gone"}));
}

TEST(MatchSummaryLayoutTest, TeamModeOrderIgnoresTheScore) {
    MatchSummary const s = tdmSummary({
        scored(makeRow(1, "few_kills", 1, 1, 0, 0), 900),
        scored(makeRow(2, "many_kills", 1, 8, 0, 0), -900),
    });
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"many_kills", "few_kills"}));
}

TEST(MatchSummaryLayoutTest, CtfOrderIgnoresTheScore) {
    MatchSummary s = tdmSummary({
        scored(makeRow(1, "killer", 1, 9, 0, 0), 900),
        scored(makeRow(2, "capper", 1, 1, 0, 0), 0),
    });
    s.mode = ModeKind::k_ctf;
    s.rows[1].base.captures = 1;
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"capper", "killer"}));
}

TEST(MatchSummaryLayoutTest, DuelMapOrderIgnoresTheScore) {
    MatchSummary s = tdmSummary({
        scored(makeRow(1, "few_kills", 1, 1, 0, 0), 900),
        scored(makeRow(2, "many_kills", 2, 8, 0, 0), 0),
    });
    s.mode = ModeKind::k_duel;
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.blocks.size(), 1U);
    EXPECT_EQ(namesOf(layout.blocks[0]), (std::vector<std::string>{"many_kills", "few_kills"}));
}

TEST(MatchSummaryLayoutTest, DuelCardsCarryTheScoreHeaderAndCell) {
    MatchSummary s;
    s.kind = MatchSummaryKind::k_match;
    s.mode = ModeKind::k_duel;
    s.rows = {scored(makeRow(1, "one", 1), 3), scored(makeRow(2, "two", 2), -1)};
    auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
    ASSERT_EQ(layout.kind, SummaryLayoutKind::k_duel_cards);
    ASSERT_FALSE(layout.headers.empty());
    EXPECT_EQ(layout.headers.back(), summaryHeader(SummaryColumnId::k_score));
    for (auto const& b : layout.blocks) {
        for (auto const& p : b.players) {
            ASSERT_EQ(p.cells.size(), layout.columns.size());
            std::int64_t const score = p.agent_id == 1 ? 3 : -1;
            EXPECT_EQ(p.cells.back(), std::to_string(score));
        }
    }
}

TEST(MatchSummaryLayoutTest, EveryModeAndKindGivesOneCellPerColumnEndingInTheScore) {
    for (ModeKind const mode : k_all_mode_kinds) {
        for (MatchSummaryKind const kind : {MatchSummaryKind::k_match, MatchSummaryKind::k_map}) {
            MatchSummary s;
            s.kind = kind;
            s.mode = mode;
            s.rows = {scored(makeRow(1, "a", 1, 2), 11), scored(makeRow(2, "b", 2, 1), -7),
                      scored(makeRow(3, "c", 0), 0)};
            auto const layout = layoutMatchSummary(s, render::SpeedUnit::k_kmh);
            EXPECT_EQ(layout.columns, summaryColumns(mode));
            EXPECT_EQ(layout.headers.size(), layout.columns.size());
            for (auto const& b : layout.blocks) {
                for (auto const& p : b.players) {
                    ASSERT_EQ(p.cells.size(), layout.columns.size()) << static_cast<int>(mode);
                    SummaryRow const& row = s.rows[p.agent_id - 1];
                    EXPECT_EQ(p.cells.back(), std::to_string(row.score)) << static_cast<int>(mode);
                }
            }
        }
    }
}

// ---- awardLabel / awardValueText ----

TEST(MatchSummaryLayoutTest, AwardLabelsAreDistinctAndNonEmpty) {
    std::set<std::string_view> seen;
    for (std::size_t k = 0; k < k_award_kind_count; ++k) {
        std::string_view const label = awardLabel(static_cast<AwardKind>(k));
        EXPECT_FALSE(label.empty());
        seen.insert(label);
    }
    EXPECT_EQ(seen.size(), k_award_kind_count);
}

std::string valueText(AwardKind kind, std::int64_t value,
                      render::SpeedUnit unit = render::SpeedUnit::k_kmh) {
    return awardValueText(Award{.kind = kind, .value = value}, unit);
}

TEST(MatchSummaryLayoutTest, GrabSpeedIsRoundedInEachUnitWithCaption) {
    for (auto const unit :
         {render::SpeedUnit::k_kmh, render::SpeedUnit::k_ms, render::SpeedUnit::k_mph}) {
        std::string const expected =
            std::to_string(std::llround(render::speedInUnit(23'456.0, unit))) + " " +
            std::string(render::speedUnitCaption(unit));
        EXPECT_EQ(valueText(AwardKind::k_fastest_grab, 23'456, unit), expected);
        EXPECT_EQ(valueText(AwardKind::k_slowest_grab, 23'456, unit), expected);
    }
}

TEST(MatchSummaryLayoutTest, ConversionIsMinutesSecondsTenthsTruncated) {
    EXPECT_EQ(valueText(AwardKind::k_quickest_conversion, 61'250'000'000), "1:01.2");
    EXPECT_EQ(valueText(AwardKind::k_longest_conversion, 9'999'999'999), "0:09.9");
}

TEST(MatchSummaryLayoutTest, LongestPassIsLabelledLongestPass) {
    EXPECT_EQ(awardLabel(AwardKind::k_longest_pass), "Longest pass");
}

TEST(MatchSummaryLayoutTest, LongestPassIsSecondsAndTenthsTruncated) {
    EXPECT_EQ(valueText(AwardKind::k_longest_pass, 0), "0.0 s");
    EXPECT_EQ(valueText(AwardKind::k_longest_pass, 1'450'000'000), "1.4 s");
    EXPECT_EQ(valueText(AwardKind::k_longest_pass, 12'099'999'999), "12.0 s");
}

TEST(MatchSummaryLayoutTest, TheDenialKindsAreLabelledClosestFlagDenialAndClosestClutchReturn) {
    EXPECT_EQ(awardLabel(AwardKind::k_closest_flag_denial), "Closest flag denial");
    EXPECT_EQ(awardLabel(AwardKind::k_closest_clutch_return), "Closest clutch return");
}

TEST(MatchSummaryLayoutTest, TheDenialKindsAreWholeMillisecondsTruncated) {
    for (AwardKind const kind :
         {AwardKind::k_closest_flag_denial, AwardKind::k_closest_clutch_return}) {
        EXPECT_EQ(valueText(kind, 0), "0 ms");
        EXPECT_EQ(valueText(kind, 450'000'000), "450 ms");
        EXPECT_EQ(valueText(kind, 120'999'999), "120 ms");
    }
}

TEST(MatchSummaryLayoutTest, MidairDistanceRoundsHalfUpToMetres) {
    EXPECT_EQ(valueText(AwardKind::k_longest_midair_kill, 12'499), "12 m");
    EXPECT_EQ(valueText(AwardKind::k_longest_midair_hit, 12'500), "13 m");
}

TEST(MatchSummaryLayoutTest, CountAndRatioAwardsCarryTheirSuffix) {
    EXPECT_EQ(valueText(AwardKind::k_best_damage_window, 140), "140 dmg");
    EXPECT_EQ(valueText(AwardKind::k_most_midairs, 7), "7 midairs");
    EXPECT_EQ(valueText(AwardKind::k_most_efficient, 55), "55 dmg/kill");
    EXPECT_EQ(valueText(AwardKind::k_hardest_to_kill, 210), "210 dmg/death");
}

TEST(MatchSummaryLayoutTest, BestAccuracyIsPerMilleWithOneDecimal) {
    EXPECT_EQ(valueText(AwardKind::k_best_accuracy, 543), "54.3%");
    EXPECT_EQ(valueText(AwardKind::k_best_accuracy, 1000), "100.0%");
}

// ---- awardReplayable ----

SummaryAwardLine lineAt(std::optional<TickPoint> tick) {
    SummaryAwardLine line;
    line.moment_tick = tick;
    return line;
}

TEST(MatchSummaryLayoutTest, ReplayableNeedsMomentBufferAndPermission) {
    TickPoint const first = tickFromNanos(1'000'000'000);
    TickPoint const before = tickFromNanos(999'000'000);
    EXPECT_FALSE(awardReplayable(lineAt(std::nullopt), first, true));
    EXPECT_FALSE(awardReplayable(lineAt(first), std::nullopt, true));
    EXPECT_FALSE(awardReplayable(lineAt(before), first, true));
    EXPECT_TRUE(awardReplayable(lineAt(first), first, true));
    EXPECT_TRUE(awardReplayable(lineAt(tickFromNanos(2'000'000'000)), first, true));
    EXPECT_FALSE(awardReplayable(lineAt(first), first, false));
}

}  // namespace
}  // namespace unbound::ui
