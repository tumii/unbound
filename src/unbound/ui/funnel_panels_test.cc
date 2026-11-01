#include "src/unbound/ui/funnel_panels.hpp"

#include <gtest/gtest.h>

#include <optional>

#include "src/unbound/ui/join_prompt.hpp"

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

TEST(FunnelPanelsTest, PanelAlphaLockedLiesBetweenDoneAndActive) {
    EXPECT_EQ(panelAlpha(PanelState::k_active), k_active_panel_alpha);
    EXPECT_EQ(panelAlpha(PanelState::k_locked), k_locked_panel_alpha);
    EXPECT_EQ(panelAlpha(PanelState::k_done), k_done_panel_alpha);
    EXPECT_GT(k_locked_panel_alpha, k_done_panel_alpha);
    EXPECT_LT(k_locked_panel_alpha, k_active_panel_alpha);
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
        FunnelColumnLayout const l = funnelColumnLayout(frame, teams);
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

}  // namespace
}  // namespace unbound::ui
