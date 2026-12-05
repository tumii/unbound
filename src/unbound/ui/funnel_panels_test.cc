/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/funnel_panels.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/join_prompt.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound::ui {
namespace {

JoinFunnel funnelWith(bool team, bool loadout, bool watching, bool auto_pending, bool has_body) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    if (team) funnel.team = 1;
    funnel.loadout_confirmed = loadout;
    funnel.watching = watching;
    funnel.auto_pending = auto_pending;
    funnel.has_body = has_body;
    return funnel;
}

TEST(FunnelPanelsTest, PanelAlphaDoneOutranksLocked) {
    EXPECT_EQ(panelAlpha(PanelState::k_active), k_active_panel_alpha);
    EXPECT_EQ(panelAlpha(PanelState::k_locked), k_locked_panel_alpha);
    EXPECT_EQ(panelAlpha(PanelState::k_done), k_done_panel_alpha);
    EXPECT_GT(k_active_panel_alpha, k_done_panel_alpha);
    EXPECT_GT(k_done_panel_alpha, k_locked_panel_alpha);
    EXPECT_GT(k_locked_panel_alpha, 0.0F);
}

TEST(FunnelPanelsTest, PanelAlphaIsSixtyPercentForDoneAndTwentyForLocked) {
    EXPECT_FLOAT_EQ(panelAlpha(PanelState::k_active), 1.0F);
    EXPECT_FLOAT_EQ(panelAlpha(PanelState::k_done), 0.6F);
    EXPECT_FLOAT_EQ(panelAlpha(PanelState::k_locked), 0.2F);
}

TEST(FunnelPanelsTest, FreshJoinOwesTheTeam) {
    FunnelPanels const p =
        funnelPanels({funnelWith(false, false, false, false, false), false, true});
    EXPECT_EQ(p.team, PanelState::k_active);
    EXPECT_EQ(p.loadout, PanelState::k_locked);
    EXPECT_EQ(p.spawn, PanelState::k_locked);
    EXPECT_FALSE(p.map_active);
    EXPECT_TRUE(p.scoreboard_over_lower);
}

TEST(FunnelPanelsTest, TeamPickedOwesTheLoadout) {
    FunnelPanels const p =
        funnelPanels({funnelWith(true, false, false, false, false), false, true});
    EXPECT_EQ(p.team, PanelState::k_done);
    EXPECT_EQ(p.loadout, PanelState::k_active);
    EXPECT_EQ(p.spawn, PanelState::k_locked);
    EXPECT_FALSE(p.map_active);
    EXPECT_FALSE(p.scoreboard_over_lower);
}

TEST(FunnelPanelsTest, LoadoutConfirmedActivatesSpawnAndMap) {
    FunnelPanels const p = funnelPanels({funnelWith(true, true, false, false, false), false, true});
    EXPECT_EQ(p.team, PanelState::k_done);
    EXPECT_EQ(p.loadout, PanelState::k_active);
    EXPECT_EQ(p.spawn, PanelState::k_active);
    EXPECT_TRUE(p.map_active);
    EXPECT_FALSE(p.scoreboard_over_lower);
}

TEST(FunnelPanelsTest, ReopenedTeamPanelLocksTheRest) {
    FunnelPanels const p = funnelPanels({funnelWith(true, true, false, false, true), true, true});
    EXPECT_EQ(p.team, PanelState::k_active);
    EXPECT_EQ(p.loadout, PanelState::k_locked);
    EXPECT_EQ(p.spawn, PanelState::k_locked);
    EXPECT_FALSE(p.map_active);
    EXPECT_TRUE(p.scoreboard_over_lower);
}

TEST(FunnelPanelsTest, WatchingAndAutoPendingOweTheTeam) {
    FunnelPanels const watching =
        funnelPanels({funnelWith(true, true, true, false, false), false, true});
    EXPECT_EQ(watching.team, PanelState::k_active);
    EXPECT_EQ(watching.loadout, PanelState::k_locked);
    FunnelPanels const pending =
        funnelPanels({funnelWith(true, true, false, true, false), false, true});
    EXPECT_EQ(pending.team, PanelState::k_active);
    EXPECT_EQ(pending.spawn, PanelState::k_locked);
}

TEST(FunnelPanelsTest, NoTeamChoiceLocksTheTeamPanel) {
    FunnelPanels const p = funnelPanels({funnelWith(true, true, false, false, false), true, false});
    EXPECT_EQ(p.team, PanelState::k_locked);
    EXPECT_EQ(p.loadout, PanelState::k_active);
    EXPECT_EQ(p.spawn, PanelState::k_active);
    EXPECT_TRUE(p.map_active);
}

TEST(FunnelPanelsTest, InvariantsHoldOverEveryInputClass) {
    for (int bits = 0; bits < 128; ++bits) {
        bool const team = (bits & 1) != 0;
        bool const loadout = (bits & 2) != 0;
        bool const watching = (bits & 4) != 0;
        bool const pending = (bits & 8) != 0;
        bool const open = (bits & 16) != 0;
        bool const choice = (bits & 32) != 0;
        bool const body = (bits & 64) != 0;
        SCOPED_TRACE(bits);
        FunnelPanelInputs const in{funnelWith(team, loadout, watching, pending, body), open,
                                   choice};
        FunnelPanels const p = funnelPanels(in);
        FunnelPanelInputs flipped = in;
        flipped.funnel.has_body = !body;
        FunnelPanels const q = funnelPanels(flipped);
        EXPECT_EQ(p.team, q.team);
        EXPECT_EQ(p.loadout, q.loadout);
        EXPECT_EQ(p.spawn, q.spawn);
        EXPECT_EQ(p.map_active, q.map_active);
        EXPECT_EQ(p.scoreboard_over_lower, q.scoreboard_over_lower);
        EXPECT_EQ(p.map_active, p.spawn == PanelState::k_active);
        if (p.scoreboard_over_lower) {
            EXPECT_EQ(p.loadout, PanelState::k_locked);
            EXPECT_EQ(p.spawn, PanelState::k_locked);
        }
        if (p.team == PanelState::k_done) EXPECT_TRUE(choice);
        if (p.spawn == PanelState::k_active) EXPECT_EQ(p.loadout, PanelState::k_active);
    }
}

TEST(FunnelPanelsTest, OwedPanelNamesTheFirstOpenStep) {
    JoinFunnel const none = funnelWith(false, false, false, false, false);
    EXPECT_EQ(owedPanel(funnelPanels({none, false, true}), none), FunnelPanelId::k_team);
    JoinFunnel const team = funnelWith(true, false, false, false, false);
    EXPECT_EQ(owedPanel(funnelPanels({team, false, true}), team), FunnelPanelId::k_loadout);
    JoinFunnel const loadout = funnelWith(true, true, false, false, false);
    EXPECT_EQ(owedPanel(funnelPanels({loadout, false, true}), loadout), FunnelPanelId::k_spawn);
}

TEST(FunnelPanelsTest, ReopenWithSpotNeedsACompleteUnwatchingFunnelAndASpot) {
    EXPECT_TRUE(reopenWithSpot(funnelWith(true, true, false, false, false), true));
    EXPECT_TRUE(reopenWithSpot(funnelWith(true, true, false, false, true), true));
    EXPECT_FALSE(reopenWithSpot(funnelWith(true, true, false, false, false), false));
    EXPECT_FALSE(reopenWithSpot(funnelWith(true, false, false, false, false), true));
    EXPECT_FALSE(reopenWithSpot(funnelWith(false, false, false, false, false), true));
    EXPECT_FALSE(reopenWithSpot(funnelWith(true, true, true, false, false), true));
}

TEST(FunnelPanelsTest, ClosesOnPickTruthTable) {
    for (bool const reopen : {false, true}) {
        for (bool const auto_close : {false, true}) {
            for (bool const tutorial : {false, true}) {
                SCOPED_TRACE(::testing::Message() << reopen << auto_close << tutorial);
                bool const governed = reopen && !tutorial;
                EXPECT_EQ(
                    spawnScreenClosesOnPick(FunnelPick::k_spawn, reopen, auto_close, tutorial),
                    governed ? auto_close : true);
                EXPECT_EQ(
                    spawnScreenClosesOnPick(FunnelPick::k_loadout, reopen, auto_close, tutorial),
                    governed ? auto_close : false);
            }
        }
    }
}

TEST(FunnelPanelsTest, SuitCapTeamSizeCountsTheLocalPlayerOnce) {
    MatchViewState match;
    match.team_count = 2;
    match.team_population[1] = 3;
    match.local_agent_id = 7;
    match.local_team = 1;
    EXPECT_EQ(suitCapTeamSize(match, std::uint8_t{1}, 1), 3U);
    EXPECT_EQ(suitCapTeamSize(match, std::uint8_t{2}, 1), 4U);
    EXPECT_EQ(suitCapTeamSize(match, std::nullopt, 1), 4U);
    match.queue = {7};
    EXPECT_EQ(suitCapTeamSize(match, std::nullopt, 1), 3U);
    match.queue = {8};
    EXPECT_EQ(suitCapTeamSize(match, std::nullopt, 1), 4U);
    match.team_population[1] = 0;
    EXPECT_EQ(suitCapTeamSize(match, std::nullopt, 1), 1U);
}

TEST(FunnelPanelsTest, SuitCountForAddsTheOwnBodyOnlyInItsSuitAndTeam) {
    MatchViewState match;
    match.team_count = 2;
    match.team_population[1] = 4;
    match.suit_cap_thirds = {1, 3, 1};
    using suit::SuitType;
    EXPECT_EQ(
        suitCountFor(match, std::uint8_t{1}, SuitType::k_light, 1, SuitType::k_light, 2).in_suit,
        3U);
    EXPECT_EQ(
        suitCountFor(match, std::uint8_t{1}, SuitType::k_heavy, 1, SuitType::k_light, 2).in_suit,
        2U);
    EXPECT_EQ(
        suitCountFor(match, std::uint8_t{2}, SuitType::k_light, 1, SuitType::k_light, 2).in_suit,
        2U);
    EXPECT_EQ(suitCountFor(match, std::nullopt, std::nullopt, 1, SuitType::k_light, 2).in_suit, 2U);

    SuitCount const capped =
        suitCountFor(match, std::uint8_t{1}, SuitType::k_light, 1, SuitType::k_light, 0);
    ASSERT_TRUE(capped.cap.has_value());
    EXPECT_EQ(*capped.cap, suitCap(1, suitCapTeamSize(match, std::uint8_t{1}, 1)));
    EXPECT_FALSE(
        suitCountFor(match, std::nullopt, std::nullopt, 1, SuitType::k_medium, 0).cap.has_value());
    EXPECT_FALSE(
        suitCountFor(match, std::nullopt, std::nullopt, 0, SuitType::k_light, 0).cap.has_value());
    EXPECT_FALSE(
        suitCountFor(match, std::nullopt, std::nullopt, k_spectator_team, SuitType::k_light, 0)
            .cap.has_value());
}

TEST(FunnelPanelsTest, SuitCountTextPrintsDashForUnlimited) {
    EXPECT_EQ(suitCountText({0, std::nullopt}), "0 / -");
    EXPECT_EQ(suitCountText({2, 3}), "2 / 3");
    EXPECT_EQ(suitCountText({12, 120}), "12 / 120");
}

TEST(FunnelPanelsTest, SuitLetterNamesTheThreeSuits) {
    EXPECT_EQ(suitLetter(suit::SuitType::k_light), 'L');
    EXPECT_EQ(suitLetter(suit::SuitType::k_medium), 'M');
    EXPECT_EQ(suitLetter(suit::SuitType::k_heavy), 'H');
}

TEST(FunnelPanelsTest, SpawnPanelTextPrefersNoLivesThenRefusalThenHint) {
    for (SpawnPickRefusal const refusal :
         {SpawnPickRefusal::k_none, SpawnPickRefusal::k_outside_zone,
          SpawnPickRefusal::k_reserved_nearby, SpawnPickRefusal::k_outside_bounds}) {
        EXPECT_STREQ(spawnPanelText(true, refusal), k_no_lives_text);
    }
    EXPECT_STREQ(spawnPanelText(false, SpawnPickRefusal::k_outside_zone),
                 k_spawn_zone_refusal_text);
    EXPECT_STREQ(spawnPanelText(false, SpawnPickRefusal::k_reserved_nearby),
                 k_spawn_reserved_refusal_text);
    EXPECT_STREQ(spawnPanelText(false, SpawnPickRefusal::k_outside_bounds),
                 k_spawn_bounds_refusal_text);
    EXPECT_STREQ(spawnPanelText(false, SpawnPickRefusal::k_none), k_spawn_panel_hint);
}

TEST(FunnelPanelsTest, CompactScoreboardKeepsKillsDeathsScoreInOrder) {
    for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_tdm}) {
        std::vector<ScoreboardColumn> const columns = compactScoreboardColumns(mode);
        ASSERT_EQ(columns.size(), 3U);
        EXPECT_EQ(columns[0].id, ScoreboardColumnId::k_kills);
        EXPECT_EQ(columns[1].id, ScoreboardColumnId::k_deaths);
        EXPECT_EQ(columns[2].id, ScoreboardColumnId::k_score);
    }
}

TEST(FunnelPanelsTest, ColumnLayoutStacksWithoutOverlapAndFits720p) {
    ColumnFrame const frame{1280.0F - 16.0F, 16.0F, 320.0F, 16.0F};
    float previous_team_height = 0.0F;
    for (std::uint8_t teams = 0; teams <= 4; ++teams) {
        SCOPED_TRACE(static_cast<int>(teams));
        FunnelColumnLayout const l = funnelColumnLayout(frame, teams, false);
        EXPECT_LE(l.team.y + l.team.h, l.loadout.y);
        EXPECT_LE(l.loadout.y + l.loadout.h, l.spawn.y);
        EXPECT_LE(l.spawn.y + l.spawn.h, l.settings.y);
        for (PanelRect const& r : {l.team, l.loadout, l.spawn, l.scoreboard, l.settings}) {
            EXPECT_EQ(r.x, frame.right_px - frame.width_px);
            EXPECT_EQ(r.w, frame.width_px);
        }
        EXPECT_EQ(l.scoreboard.y, l.loadout.y);
        EXPECT_EQ(l.scoreboard.y + l.scoreboard.h, l.spawn.y + l.spawn.h);
        EXPECT_LE(l.settings.y + l.settings.h, 720.0F - 16.0F);
        if (teams <= 1) {
            if (teams == 1) EXPECT_EQ(l.team.h, previous_team_height);
        } else {
            EXPECT_GT(l.team.h, previous_team_height);
        }
        previous_team_height = l.team.h;
    }
}

TEST(FunnelPanelsTest, EveryFieldFollowsTheTeamOwedRuleOverEveryInputClass) {
    for (int bits = 0; bits < 64; ++bits) {
        bool const team = (bits & 1) != 0;
        bool const loadout = (bits & 2) != 0;
        bool const watching = (bits & 4) != 0;
        bool const pending = (bits & 8) != 0;
        bool const open = (bits & 16) != 0;
        bool const choice = (bits & 32) != 0;
        SCOPED_TRACE(bits);
        FunnelPanels const p =
            funnelPanels({funnelWith(team, loadout, watching, pending, false), open, choice});
        bool const owed = choice && (!team || watching || pending || open);
        bool const loadout_on = !owed && team && !watching;
        bool const spawn_on = loadout_on && loadout;
        PanelState const settled = choice ? PanelState::k_done : PanelState::k_locked;
        EXPECT_EQ(p.team, owed ? PanelState::k_active : settled);
        EXPECT_EQ(p.loadout, loadout_on ? PanelState::k_active : PanelState::k_locked);
        EXPECT_EQ(p.spawn, spawn_on ? PanelState::k_active : PanelState::k_locked);
        EXPECT_EQ(p.map_active, spawn_on);
        EXPECT_EQ(p.scoreboard_over_lower, owed);
    }
}

TEST(FunnelPanelsTest, NoTeamChoiceIgnoresAutoPendingAndAnOpenTeamPanel) {
    FunnelPanels const p = funnelPanels({funnelWith(true, true, false, true, false), true, false});
    EXPECT_EQ(p.team, PanelState::k_locked);
    EXPECT_EQ(p.loadout, PanelState::k_active);
    EXPECT_EQ(p.spawn, PanelState::k_active);
    EXPECT_TRUE(p.map_active);
    EXPECT_FALSE(p.scoreboard_over_lower);
}

TEST(FunnelPanelsTest, NoTeamChoiceWithoutATeamLeavesEveryPanelLockedAndNoScoreboard) {
    for (bool const team : {false, true}) {
        FunnelPanels const p =
            funnelPanels({funnelWith(team, false, team, false, false), false, false});
        EXPECT_EQ(p.team, PanelState::k_locked);
        EXPECT_EQ(p.loadout, PanelState::k_locked);
        EXPECT_EQ(p.spawn, PanelState::k_locked);
        EXPECT_FALSE(p.map_active);
        EXPECT_FALSE(p.scoreboard_over_lower);
    }
}

TEST(FunnelPanelsTest, OwedPanelIsTheTeamWhileItIsReopenedOverAFullFunnel) {
    JoinFunnel const full = funnelWith(true, true, false, false, false);
    EXPECT_EQ(owedPanel(funnelPanels({full, true, true}), full), FunnelPanelId::k_team);
}

TEST(FunnelPanelsTest, OwedPanelSkipsALockedTeamPanel) {
    JoinFunnel const team = funnelWith(true, false, false, false, false);
    EXPECT_EQ(owedPanel(funnelPanels({team, false, false}), team), FunnelPanelId::k_loadout);
    JoinFunnel const full = funnelWith(true, true, false, false, false);
    EXPECT_EQ(owedPanel(funnelPanels({full, false, false}), full), FunnelPanelId::k_spawn);
}

TEST(FunnelPanelsTest, ReopenWithSpotIsCanRequestSpawnWhileNotWatchingWithASpot) {
    for (int bits = 0; bits < 32; ++bits) {
        JoinFunnel const funnel = funnelWith((bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0,
                                             (bits & 8) != 0, (bits & 16) != 0);
        SCOPED_TRACE(bits);
        EXPECT_FALSE(reopenWithSpot(funnel, false));
        EXPECT_EQ(reopenWithSpot(funnel, true), canRequestSpawn(funnel) && !funnel.watching);
    }
}

TEST(FunnelPanelsTest, SuitCapTeamSizeLetsTheBodyDecideOverTheQueue) {
    MatchViewState match;
    match.team_count = 2;
    match.team_population[1] = 3;
    match.local_agent_id = 7;
    match.local_team = 1;
    match.queue = {7};
    EXPECT_EQ(suitCapTeamSize(match, std::uint8_t{2}, 1), 4U);
}

TEST(FunnelPanelsTest, SuitCapTeamSizeDoesNotCountAQueuedEntrantOfAnotherTeam) {
    MatchViewState match;
    match.team_count = 2;
    match.team_population[1] = 3;
    match.local_agent_id = 7;
    match.local_team = 2;
    match.queue = {8, 7};
    EXPECT_EQ(suitCapTeamSize(match, std::nullopt, 1), 4U);
    match.local_team = 1;
    EXPECT_EQ(suitCapTeamSize(match, std::nullopt, 1), 3U);
}

TEST(FunnelPanelsTest, SuitCapTeamSizeOfAnEmptyTeamCountsACountedBodyOnlyOnce) {
    MatchViewState match;
    match.team_count = 2;
    EXPECT_EQ(suitCapTeamSize(match, std::uint8_t{1}, 1), 0U);
    EXPECT_EQ(suitCapTeamSize(match, std::uint8_t{2}, 1), 1U);
}

TEST(FunnelPanelsTest, SuitCapTeamSizeReadsTheHighestTeamSlot) {
    MatchViewState match;
    match.team_population[k_max_teams] = 5;
    EXPECT_EQ(suitCapTeamSize(match, k_max_teams, k_max_teams), 5U);
}

TEST(FunnelPanelsTest, SuitCountForIgnoresAOwnSuitWithoutABodyTeam) {
    MatchViewState match;
    match.team_count = 2;
    using suit::SuitType;
    EXPECT_EQ(suitCountFor(match, std::nullopt, SuitType::k_light, 1, SuitType::k_light, 2).in_suit,
              2U);
}

TEST(FunnelPanelsTest, SuitCountForMeasuresTheCapAgainstAnUncountedPlayer) {
    MatchViewState match;
    match.team_count = 2;
    match.team_population[1] = 4;
    match.suit_cap_thirds = {1, 2, 1};
    using suit::SuitType;
    SuitCount const count =
        suitCountFor(match, std::nullopt, std::nullopt, 1, SuitType::k_medium, 0);
    ASSERT_TRUE(count.cap.has_value());
    EXPECT_EQ(*count.cap, suitCap(2, suitCapTeamSize(match, std::nullopt, 1)));
}

TEST(FunnelPanelsTest, SuitCountForKeepsAClosedSuitCappedAndTreatsAboveLimitAsUnlimited) {
    MatchViewState match;
    match.team_count = 2;
    match.team_population[1] = 4;
    match.suit_cap_thirds = {0, 4, 1};
    using suit::SuitType;
    SuitCount const closed =
        suitCountFor(match, std::nullopt, std::nullopt, 1, SuitType::k_light, 0);
    ASSERT_TRUE(closed.cap.has_value());
    EXPECT_EQ(*closed.cap, suitCap(0, suitCapTeamSize(match, std::nullopt, 1)));
    EXPECT_FALSE(
        suitCountFor(match, std::nullopt, std::nullopt, 1, SuitType::k_medium, 0).cap.has_value());
}

TEST(FunnelPanelsTest, SuitCountForTeamlessModePlaysTeamZeroAndNoOther) {
    MatchViewState match;
    match.team_count = 0;
    match.team_population[0] = 6;
    match.suit_cap_thirds = {1, 1, 1};
    using suit::SuitType;
    SuitCount const zero = suitCountFor(match, std::nullopt, std::nullopt, 0, SuitType::k_light, 1);
    ASSERT_TRUE(zero.cap.has_value());
    EXPECT_EQ(*zero.cap, suitCap(1, suitCapTeamSize(match, std::nullopt, 0)));
    EXPECT_FALSE(
        suitCountFor(match, std::nullopt, std::nullopt, 1, SuitType::k_light, 1).cap.has_value());
}

TEST(FunnelPanelsTest, SuitCountForAnUnplayableTeamStillCountsTheSuit) {
    MatchViewState match;
    match.team_count = 2;
    match.suit_cap_thirds = {1, 1, 1};
    using suit::SuitType;
    SuitCount const count =
        suitCountFor(match, std::uint8_t{0}, SuitType::k_light, 0, SuitType::k_light, 2);
    EXPECT_EQ(count.in_suit, 3U);
    EXPECT_FALSE(count.cap.has_value());
}

TEST(FunnelPanelsTest, SuitCountTextPrintsAZeroCapAsANumber) {
    EXPECT_EQ(suitCountText({0, 0}), "0 / 0");
}

TEST(FunnelPanelsTest, CompactScoreboardIsTheSameInEveryModeBesideTheShootoutLine) {
    for (ModeKind const mode : k_all_mode_kinds) {
        SCOPED_TRACE(modeName(mode));
        std::vector<ScoreboardColumn> columns = compactScoreboardColumns(mode);
        if (mode == ModeKind::k_shootout) {
            ASSERT_FALSE(columns.empty());
            EXPECT_EQ(columns.front().id, ScoreboardColumnId::k_line);
            columns.erase(columns.begin());
        }
        ASSERT_EQ(columns.size(), 3U);
        EXPECT_EQ(columns[0].id, ScoreboardColumnId::k_kills);
        EXPECT_EQ(columns[1].id, ScoreboardColumnId::k_deaths);
        EXPECT_EQ(columns[2].id, ScoreboardColumnId::k_score);
        for (ScoreboardColumn const& column : columns) EXPECT_FALSE(column.ctf_only);
    }
}

TEST(FunnelPanelsTest, ColumnLayoutStartsAtTheFrameTopAndKeepsTheGapBetweenItsParts) {
    ColumnFrame const frame{900.0F, 40.0F, 250.0F, 11.0F};
    for (std::uint8_t teams = 0; teams <= 4; ++teams) {
        SCOPED_TRACE(static_cast<int>(teams));
        FunnelColumnLayout const l = funnelColumnLayout(frame, teams, false);
        EXPECT_FLOAT_EQ(l.team.y, frame.top_px);
        EXPECT_FLOAT_EQ(l.team.y + l.team.h + frame.gap_px, l.loadout.y);
        EXPECT_FLOAT_EQ(l.loadout.y + l.loadout.h + frame.gap_px, l.spawn.y);
        EXPECT_FLOAT_EQ(l.spawn.y + l.spawn.h + frame.gap_px, l.settings.y);
    }
}

TEST(FunnelPanelsTest, ColumnLayoutScoreboardClearsTheTeamPanelAndTheSettingsButton) {
    ColumnFrame const frame{1264.0F, 16.0F, 320.0F, 16.0F};
    for (std::uint8_t teams = 0; teams <= 4; ++teams) {
        SCOPED_TRACE(static_cast<int>(teams));
        FunnelColumnLayout const l = funnelColumnLayout(frame, teams, false);
        EXPECT_LE(l.team.y + l.team.h, l.scoreboard.y);
        EXPECT_LE(l.scoreboard.y + l.scoreboard.h, l.settings.y);
    }
}

TEST(FunnelPanelsTest, ColumnLayoutGrowsOnlyTheTeamPanelByOneEqualStepPerTeam) {
    ColumnFrame const frame{1264.0F, 16.0F, 320.0F, 16.0F};
    FunnelColumnLayout const one = funnelColumnLayout(frame, 1, false);
    float const step = funnelColumnLayout(frame, 2, false).team.h - one.team.h;
    EXPECT_GT(step, 0.0F);
    for (std::uint8_t teams = 2; teams <= 4; ++teams) {
        SCOPED_TRACE(static_cast<int>(teams));
        FunnelColumnLayout const l = funnelColumnLayout(frame, teams, false);
        EXPECT_FLOAT_EQ(l.team.h - one.team.h, step * static_cast<float>(teams - 1));
        EXPECT_FLOAT_EQ(l.loadout.h, one.loadout.h);
        EXPECT_FLOAT_EQ(l.spawn.h, one.spawn.h);
        EXPECT_FLOAT_EQ(l.settings.h, one.settings.h);
    }
}

/// The width at which `button_w` reaches 0: every fixed column plus the three gaps between them.
float rowFixedWidth(float spacing) {
    return k_funnel_loadout_row_height_px + k_funnel_suit_letter_column_px +
           k_funnel_suit_count_column_px + 3.0F * spacing;
}

/// The columns keep their order and no column reaches into the next; holds at every width.
void expectOrderedWithoutOverlap(LoadoutRowColumns const& c) {
    EXPECT_FLOAT_EQ(c.key_x, 0.0F);
    EXPECT_FLOAT_EQ(c.key_w, k_funnel_loadout_row_height_px);
    EXPECT_GE(c.button_w, 0.0F);
    EXPECT_LE(c.key_x, c.button_x);
    EXPECT_LT(c.button_x, c.letter_x);
    EXPECT_LT(c.letter_x, c.count_x);
    EXPECT_LE(c.key_x + c.key_w, c.button_x);
    EXPECT_LE(c.button_x + c.button_w, c.letter_x);
    EXPECT_LE(c.letter_x + k_funnel_suit_letter_column_px, c.count_x);
}

TEST(FunnelPanelsTest, LoadoutRowColumnsFillAWidePanelInOrder) {
    float const spacing = 4.0F;
    float const inner_w = rowFixedWidth(spacing) + 200.0F;
    LoadoutRowColumns const c = loadoutRowColumns(inner_w, spacing);
    expectOrderedWithoutOverlap(c);
    EXPECT_GT(c.button_w, 0.0F);
    EXPECT_FLOAT_EQ(c.count_x + k_funnel_suit_count_column_px, inner_w);
}

TEST(FunnelPanelsTest, LoadoutRowColumnsKeepTheSpacingBetweenColumns) {
    float const spacing = 7.0F;
    LoadoutRowColumns const c = loadoutRowColumns(rowFixedWidth(spacing) + 100.0F, spacing);
    EXPECT_FLOAT_EQ(c.button_x, c.key_x + c.key_w + spacing);
    EXPECT_FLOAT_EQ(c.letter_x, c.button_x + c.button_w + spacing);
    EXPECT_FLOAT_EQ(c.count_x, c.letter_x + k_funnel_suit_letter_column_px + spacing);
}

TEST(FunnelPanelsTest, LoadoutRowColumnsGiveEveryExtraPixelToTheButton) {
    float const spacing = 4.0F;
    float const fixed = rowFixedWidth(spacing);
    LoadoutRowColumns const narrow = loadoutRowColumns(fixed + 40.0F, spacing);
    LoadoutRowColumns const wide = loadoutRowColumns(fixed + 90.0F, spacing);
    EXPECT_FLOAT_EQ(wide.button_x, narrow.button_x);
    EXPECT_FLOAT_EQ(wide.button_w - narrow.button_w, 50.0F);
    EXPECT_FLOAT_EQ(wide.letter_x - narrow.letter_x, 50.0F);
    EXPECT_FLOAT_EQ(wide.count_x - narrow.count_x, 50.0F);
}

TEST(FunnelPanelsTest, LoadoutRowColumnsCloseTheButtonAtExactlyTheFixedWidth) {
    float const spacing = 4.0F;
    float const inner_w = rowFixedWidth(spacing);
    LoadoutRowColumns const c = loadoutRowColumns(inner_w, spacing);
    expectOrderedWithoutOverlap(c);
    EXPECT_EQ(c.button_w, 0.0F);
    EXPECT_FLOAT_EQ(c.count_x + k_funnel_suit_count_column_px, inner_w);
}

TEST(FunnelPanelsTest, LoadoutRowColumnsOpenTheButtonJustAboveTheFixedWidth) {
    float const spacing = 4.0F;
    EXPECT_FLOAT_EQ(loadoutRowColumns(rowFixedWidth(spacing) + 1.0F, spacing).button_w, 1.0F);
}

TEST(FunnelPanelsTest, LoadoutRowColumnsOverrunANarrowPanelWithoutANegativeButton) {
    float const spacing = 4.0F;
    float const fixed = rowFixedWidth(spacing);
    LoadoutRowColumns const at_fixed = loadoutRowColumns(fixed, spacing);
    for (float const inner_w : {fixed - 1.0F, fixed / 2.0F, 0.0F}) {
        SCOPED_TRACE(inner_w);
        LoadoutRowColumns const c = loadoutRowColumns(inner_w, spacing);
        expectOrderedWithoutOverlap(c);
        EXPECT_EQ(c.button_w, 0.0F);
        EXPECT_GT(c.count_x + k_funnel_suit_count_column_px, inner_w);
        EXPECT_FLOAT_EQ(c.count_x, at_fixed.count_x);
    }
}

TEST(FunnelPanelsTest, LoadoutRowColumnsAbutAtZeroSpacing) {
    float const inner_w = rowFixedWidth(0.0F) + 120.0F;
    LoadoutRowColumns const c = loadoutRowColumns(inner_w, 0.0F);
    EXPECT_FLOAT_EQ(c.button_x, c.key_x + c.key_w);
    EXPECT_FLOAT_EQ(c.letter_x, c.button_x + c.button_w);
    EXPECT_FLOAT_EQ(c.count_x, c.letter_x + k_funnel_suit_letter_column_px);
    EXPECT_FLOAT_EQ(c.count_x + k_funnel_suit_count_column_px, inner_w);
}

TEST(FunnelPanelsTest, LoadoutRowColumnsAreAConstantExpression) {
    static constexpr LoadoutRowColumns k_c = loadoutRowColumns(300.0F, 4.0F);
    EXPECT_GT(k_c.button_w, 0.0F);
}

// --- the role step ---

TEST(FunnelPanelsRoleTest, TeamOwedWithRolesIsTheTeamStateWithoutTheRoleStep) {
    JoinFunnel funnel = funnelWith(false, false, false, false, false);
    funnel.roles = true;
    FunnelPanels const p = funnelPanels({funnel, false, true});
    EXPECT_EQ(p.team, PanelState::k_active);
    EXPECT_FALSE(p.role_step);
    EXPECT_EQ(p.loadout, PanelState::k_locked);
    EXPECT_EQ(p.spawn, PanelState::k_locked);
    EXPECT_TRUE(p.scoreboard_over_lower);

    FunnelPanels const reopened =
        funnelPanels({funnelWith(true, false, false, false, false), true, true});
    EXPECT_FALSE(reopened.role_step);
}

TEST(FunnelPanelsRoleTest, RoleOwedIsTheRoleStepState) {
    JoinFunnel funnel = funnelWith(true, true, false, false, false);
    funnel.roles = true;
    FunnelPanels const p = funnelPanels({funnel, false, true});
    EXPECT_EQ(p.team, PanelState::k_active);
    EXPECT_TRUE(p.role_step);
    EXPECT_EQ(p.loadout, PanelState::k_locked);
    EXPECT_EQ(p.spawn, PanelState::k_locked);
    EXPECT_FALSE(p.map_active);
    EXPECT_TRUE(p.scoreboard_over_lower);
}

TEST(FunnelPanelsRoleTest, RolePickedGivesTheStatesOfAModeWithoutRoles) {
    for (bool const loadout : {false, true}) {
        SCOPED_TRACE(loadout);
        JoinFunnel const plain = funnelWith(true, loadout, false, false, false);
        JoinFunnel picked = plain;
        picked.roles = true;
        picked.role = PlayerRole::k_capper;
        FunnelPanels const want = funnelPanels({plain, false, true});
        FunnelPanels const got = funnelPanels({picked, false, true});
        EXPECT_EQ(got.team, want.team);
        EXPECT_EQ(got.loadout, want.loadout);
        EXPECT_EQ(got.spawn, want.spawn);
        EXPECT_EQ(got.map_active, want.map_active);
        EXPECT_EQ(got.scoreboard_over_lower, want.scoreboard_over_lower);
        EXPECT_FALSE(got.role_step);
    }
}

TEST(FunnelPanelsRoleTest, NoTeamChoiceNeverShowsTheRoleStep) {
    JoinFunnel funnel = funnelWith(true, false, false, false, false);
    funnel.roles = true;
    FunnelPanels const p = funnelPanels({funnel, false, false});
    EXPECT_FALSE(p.role_step);
    EXPECT_EQ(p.team, PanelState::k_locked);
    EXPECT_EQ(p.loadout, PanelState::k_active);
}

TEST(FunnelPanelsRoleTest, ColumnLayoutWithRolesEqualsWithoutForTwoToFourTeams) {
    ColumnFrame const frame{1264.0F, 16.0F, 320.0F, 16.0F};
    for (std::uint8_t teams = 2; teams <= 4; ++teams) {
        SCOPED_TRACE(static_cast<int>(teams));
        FunnelColumnLayout const a = funnelColumnLayout(frame, teams, false);
        FunnelColumnLayout const b = funnelColumnLayout(frame, teams, true);
        for (auto const& [ra, rb] : {std::pair{a.team, b.team}, std::pair{a.loadout, b.loadout},
                                     std::pair{a.spawn, b.spawn}, std::pair{a.settings, b.settings},
                                     std::pair{a.scoreboard, b.scoreboard}}) {
            EXPECT_FLOAT_EQ(ra.x, rb.x);
            EXPECT_FLOAT_EQ(ra.y, rb.y);
            EXPECT_FLOAT_EQ(ra.w, rb.w);
            EXPECT_FLOAT_EQ(ra.h, rb.h);
        }
    }
}

TEST(FunnelPanelsRoleTest, ColumnLayoutWithRolesGivesOneTeamTheTwoTeamPanelHeight) {
    ColumnFrame const frame{1264.0F, 16.0F, 320.0F, 16.0F};
    float const two = funnelColumnLayout(frame, 2, false).team.h;
    EXPECT_FLOAT_EQ(funnelColumnLayout(frame, 1, true).team.h, two);
    EXPECT_GT(two, funnelColumnLayout(frame, 1, false).team.h);
    FunnelColumnLayout const l = funnelColumnLayout(frame, 1, true);
    EXPECT_FLOAT_EQ(l.team.y + l.team.h + frame.gap_px, l.loadout.y);
}

}  // namespace
}  // namespace unbound::ui
