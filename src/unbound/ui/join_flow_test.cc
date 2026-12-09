/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/join_flow.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/suit_cap.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::ui {
namespace {

// A fresh join is a bodiless spectator standing at the team step: the funnel's
// entry state, whatever the mode is.
TEST(JoinFlowTest, AFreshJoinIsBodilessAtTheTeamStep) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team);
    EXPECT_FALSE(funnel.has_body);
    EXPECT_FALSE(canRequestSpawn(funnel));
}

// team -> loadout -> spawn, in that order, and nothing may ask for a body
// before the last step is reached.
TEST(JoinFlowTest, TheFunnelAdvancesTeamThenLoadoutThenSpawn) {
    JoinFunnel funnel;
    funnel.team_count = 2;

    EXPECT_FALSE(canRequestSpawn(funnel));
    confirmLoadout(&funnel);  // out of order: ignored
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team);
    EXPECT_FALSE(canRequestSpawn(funnel));

    ASSERT_TRUE(pickTeam(&funnel, 1));
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
    EXPECT_FALSE(canRequestSpawn(funnel)) << "a team alone must not spawn anyone";

    confirmLoadout(&funnel);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_spawn);
    EXPECT_TRUE(canRequestSpawn(funnel));

    funnel.has_body = true;  // the authoritative snapshot's answer
    EXPECT_EQ(joinStage(funnel), JoinStage::k_playing);
    EXPECT_TRUE(canRequestSpawn(funnel)) << "a mid-life re-pick stays allowed";
}

// The reported bug: with teams, team 0 must be unreachable as a PLAYED team --
// there is no "no team" to sit in. Without teams it is the only option.
TEST(JoinFlowTest, TeamZeroIsPlayableExactlyWhenTheModeHasNoTeams) {
    JoinFunnel teamed;
    teamed.team_count = 2;
    EXPECT_FALSE(teamPlayable(0, 2));
    EXPECT_FALSE(pickTeam(&teamed, 0));
    EXPECT_EQ(joinStage(teamed), JoinStage::k_pick_team) << "a refused pick advances nothing";
    EXPECT_FALSE(pickTeam(&teamed, 3)) << "past this mode's team count";
    EXPECT_FALSE(pickTeam(&teamed, k_spectator_team)) << "never a team";
    EXPECT_TRUE(pickTeam(&teamed, 2));

    JoinFunnel teamless;  // team_count 0
    EXPECT_TRUE(teamPlayable(0, 0));
    EXPECT_FALSE(teamPlayable(1, 0));
    EXPECT_FALSE(pickTeam(&teamless, 1));
    EXPECT_TRUE(pickTeam(&teamless, 0)) << "1 = play, on the no-team team";
    EXPECT_EQ(joinStage(teamless), JoinStage::k_pick_loadout);
}

// No body survives a team change: the funnel drops back to the loadout step and
// refuses a spawn intent until it is walked again.
TEST(JoinFlowTest, SwitchingTeamInvalidatesTheBody) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    ASSERT_TRUE(pickTeam(&funnel, 1));
    confirmLoadout(&funnel);
    funnel.has_body = true;
    ASSERT_EQ(joinStage(funnel), JoinStage::k_playing);

    ASSERT_TRUE(pickTeam(&funnel, 2));
    EXPECT_FALSE(funnel.has_body);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
    EXPECT_FALSE(canRequestSpawn(funnel));

    // Re-picking the SAME team is not a switch and costs nothing.
    confirmLoadout(&funnel);
    funnel.has_body = true;
    ASSERT_TRUE(pickTeam(&funnel, 2));
    EXPECT_TRUE(funnel.has_body);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_playing);
}

// Watching is parked beside the funnel, not a step in it: it has no body, and
// coming back needs only the loadout/spawn steps.
TEST(JoinFlowTest, WatchingParksTheFunnelAndKeepsTheTeamPick) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    ASSERT_TRUE(pickTeam(&funnel, 1));
    confirmLoadout(&funnel);
    funnel.has_body = true;

    pickWatch(&funnel);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_watching);
    EXPECT_FALSE(funnel.has_body);
    EXPECT_FALSE(canRequestSpawn(funnel));
    confirmLoadout(&funnel);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_watching) << "watching swallows the loadout step";

    ASSERT_TRUE(pickTeam(&funnel, 1));
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_spawn) << "same team: only the spawn is missing";
}

// The picker follows the server's announced count: a pick the mode turns out
// not to have sends the player back to the team step.
TEST(JoinFlowTest, ATeamCountChangeDropsAPickTheModeHasNotGot) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    ASSERT_TRUE(pickTeam(&funnel, 2));
    confirmLoadout(&funnel);

    syncTeamCount(&funnel, 2);  // the same count changes nothing
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_spawn);

    syncTeamCount(&funnel, 0);  // the server is teamless after all
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team);
    EXPECT_FALSE(canRequestSpawn(funnel));
}

// Before any announcement every suit is allowed for every team.
TEST(JoinFlowTest, EverySuitIsAllowedForEveryTeamWithoutAnAnnouncement) {
    MatchViewState const match;
    for (std::uint8_t team = 0; team <= k_max_teams; ++team) {
        EXPECT_TRUE(suitAllowedForTeam(match, std::nullopt, team, suit::SuitType::k_light, 0));
        EXPECT_TRUE(suitAllowedForTeam(match, std::nullopt, team, suit::SuitType::k_medium, 0));
        EXPECT_TRUE(suitAllowedForTeam(match, std::nullopt, team, suit::SuitType::k_heavy, 0));
    }
}

// A spawn position may not be clicked before a team is picked -- the two-click
// bird's-eye sequence (position, then direction) must not even START out of
// order, since the second click cannot be undone once armed. canRequestSpawn
// is the one gate every spawn intent already answers to (the picker's click
// handler must consult the SAME one, not a copy).
TEST(JoinFlowTest, ASpawnPositionCannotBePickedBeforeATeam) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    EXPECT_FALSE(canRequestSpawn(funnel)) << "no team yet -- the picker's first click must refuse";

    ASSERT_TRUE(pickTeam(&funnel, 1));
    EXPECT_FALSE(canRequestSpawn(funnel)) << "team but no loadout -- still refused";

    confirmLoadout(&funnel);
    EXPECT_TRUE(canRequestSpawn(funnel)) << "team + loadout -- the click may now start";
}

// F5 (or the Auto button): no team is picked locally -- the funnel just marks
// that it is waiting on the server's answer, staying at the team step, and it
// cancels watching (auto-join is a way IN, not a way to keep watching).
TEST(JoinFlowTest, RequestAutoTeamMarksPendingAndClearsWatchingWithoutAdvancingTheStage) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    pickWatch(&funnel);
    ASSERT_EQ(joinStage(funnel), JoinStage::k_watching);

    requestAutoTeam(&funnel);
    EXPECT_TRUE(funnel.auto_pending);
    EXPECT_FALSE(funnel.watching);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team) << "still waiting on the server's answer";
}

// The server's answer only lands while the funnel is actually waiting for
// one, and only when it names a team this mode has -- a stale spectator
// sentinel or a teamless 0 in a team mode changes nothing and leaves
// auto_pending set.
TEST(JoinFlowTest, AdoptServerTeamOnlyAdoptsAPlayableTeamWhilePending) {
    JoinFunnel funnel;
    funnel.team_count = 2;

    EXPECT_FALSE(adoptServerTeam(&funnel, 2)) << "no auto-join was ever requested";
    EXPECT_FALSE(funnel.team.has_value());

    requestAutoTeam(&funnel);
    EXPECT_FALSE(adoptServerTeam(&funnel, k_spectator_team))
        << "the spectator sentinel never lands as a team";
    EXPECT_TRUE(funnel.auto_pending) << "still waiting";
    EXPECT_FALSE(funnel.team.has_value());

    EXPECT_FALSE(adoptServerTeam(&funnel, 0)) << "team 0 is not playable in a team mode";
    EXPECT_TRUE(funnel.auto_pending);

    EXPECT_TRUE(adoptServerTeam(&funnel, 2));
    EXPECT_EQ(funnel.team, std::uint8_t{2});
    EXPECT_FALSE(funnel.auto_pending);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
}

// Adopting a DIFFERENT team than one already picked is a switch, exactly like
// a manual pickTeam: any body standing is destroyed and the funnel rewinds.
TEST(JoinFlowTest, AdoptServerTeamDestroysTheBodyOnASwitchLikeAManualPick) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    ASSERT_TRUE(pickTeam(&funnel, 1));
    confirmLoadout(&funnel);
    funnel.has_body = true;
    ASSERT_EQ(joinStage(funnel), JoinStage::k_playing);

    requestAutoTeam(&funnel);
    ASSERT_TRUE(adoptServerTeam(&funnel, 2));
    EXPECT_FALSE(funnel.has_body) << "switching team destroys the body, like pickTeam";
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
}

// The funnel's own input (the funnel digits) must answer while a watcher
// looks at ITS OWN screen, not just the map screen -- the funnel's prompt
// invites the watcher to join in whenever they want with the digits and that promise must hold
// even though the app's render mode reads "playing" for the spectator
// cameras' unrelated sake (the keys are not gated on the render mode alone).
TEST(JoinFlowTest, FunnelInputAnswersOnTheMapScreenAndWhileWatching) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    EXPECT_TRUE(funnelInputLive(funnel, /*on_map_screen=*/true));
    EXPECT_FALSE(funnelInputLive(funnel, /*on_map_screen=*/false))
        << "actually playing (render mode says so, not watching): the funnel is done or moot";

    pickWatch(&funnel);
    EXPECT_TRUE(funnelInputLive(funnel, /*on_map_screen=*/false))
        << "watching: render mode reads playing for the cameras, but the funnel is still live";
    EXPECT_TRUE(funnelInputLive(funnel, /*on_map_screen=*/true));
}

// bind_map (M) never discards; it preserves the body it finds, EXACTLY when
// there is one to preserve. Bodiless (watching, a step still owed, or a
// re-spawn waiting) has nothing an edit could protect, so M is a plain
// reopen -- this is not derivable from
// "app_mode == k_playing", which is also true while watching.
TEST(JoinFlowTest, TheMapKeyPreservesOnlyWhenThereIsABodyToPreserve) {
    FunnelReopen const alive = mapKeyReopen(/*has_body=*/true);
    EXPECT_FALSE(alive.discard_body);
    EXPECT_TRUE(alive.preserve_body);

    FunnelReopen const bodiless = mapKeyReopen(/*has_body=*/false);
    EXPECT_FALSE(bodiless.discard_body);
    EXPECT_FALSE(bodiless.preserve_body);
}

// The spectator camera set belongs to a deliberate watch alone. A funnel step
// still owed is bodiless too, but must land on the map screen instead --
// this is a distinct fact from is_spectator
// (see shell/session_datums.hpp's LocalPlayerView / ui/bodiless_kind.hpp).
TEST(JoinFlowTest, SpectatorCamerasBelongToADeliberateWatchAlone) {
    EXPECT_TRUE(usesSpectatorCameras(/*has_body=*/false, BodilessKind::k_watching));
    EXPECT_FALSE(usesSpectatorCameras(/*has_body=*/false, BodilessKind::k_owed));
    EXPECT_FALSE(usesSpectatorCameras(/*has_body=*/true, BodilessKind::k_watching))
        << "a body makes the question moot";
}

TEST(JoinFlowTest, SpectatorCamerasCoverTheWholeBodyByKindGrid) {
    EXPECT_TRUE(usesSpectatorCameras(/*has_body=*/false, BodilessKind::k_watching));
    EXPECT_TRUE(usesSpectatorCameras(/*has_body=*/false, BodilessKind::k_waiting_turn))
        << "a shootout player waiting for its turn watches the round";
    EXPECT_FALSE(usesSpectatorCameras(/*has_body=*/false, BodilessKind::k_owed));
    for (BodilessKind const kind :
         {BodilessKind::k_owed, BodilessKind::k_watching, BodilessKind::k_waiting_turn}) {
        EXPECT_FALSE(usesSpectatorCameras(/*has_body=*/true, kind)) << int(kind);
    }
}

// --- adoptForcedTeam / resetFunnelForMode ------------------------------

JoinFunnel playingOn(std::uint8_t team) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    funnel.team = team;
    funnel.loadout_confirmed = true;
    funnel.has_body = true;
    return funnel;
}

TEST(AdoptForcedTeamTest, AnotherPlayableTeamLandsOnTheLoadoutStep) {
    JoinFunnel funnel = playingOn(2);
    EXPECT_TRUE(adoptForcedTeam(&funnel, 1));
    ASSERT_TRUE(funnel.team.has_value());
    EXPECT_EQ(*funnel.team, 1);
    EXPECT_FALSE(funnel.has_body);
    EXPECT_FALSE(funnel.loadout_confirmed);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
}

TEST(AdoptForcedTeamTest, AFirstTeamFromUnsetLandsOnTheLoadoutStep) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    EXPECT_TRUE(adoptForcedTeam(&funnel, 2));
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
}

TEST(AdoptForcedTeamTest, TheSameTeamKeepsTheBodyAndLoadout) {
    JoinFunnel funnel = playingOn(1);
    EXPECT_FALSE(adoptForcedTeam(&funnel, 1));  // nothing changed
    EXPECT_TRUE(funnel.has_body);
    EXPECT_TRUE(funnel.loadout_confirmed);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_playing);
}

TEST(AdoptForcedTeamTest, AForcedTeamLeavesWatching) {
    JoinFunnel funnel = playingOn(1);
    pickWatch(&funnel);
    EXPECT_TRUE(adoptForcedTeam(&funnel, 2));
    EXPECT_FALSE(funnel.watching);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
}

TEST(AdoptForcedTeamTest, SpectatorWatchesBodilessAndKeepsTheTeam) {
    JoinFunnel funnel = playingOn(2);
    EXPECT_TRUE(adoptForcedTeam(&funnel, k_spectator_team));
    EXPECT_TRUE(funnel.watching);
    EXPECT_FALSE(funnel.has_body);
    ASSERT_TRUE(funnel.team.has_value());
    EXPECT_EQ(*funnel.team, 2);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_watching);
}

TEST(AdoptForcedTeamTest, AnUnplayableTeamChangesNothing) {
    for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{3}}) {
        JoinFunnel funnel = playingOn(1);
        funnel.auto_pending = true;
        EXPECT_FALSE(adoptForcedTeam(&funnel, team)) << int{team};
        EXPECT_EQ(*funnel.team, 1);
        EXPECT_TRUE(funnel.has_body);
        EXPECT_TRUE(funnel.loadout_confirmed);
        EXPECT_TRUE(funnel.auto_pending);
    }
}

TEST(AdoptForcedTeamTest, ClearsAutoPendingInBothAcceptedCases) {
    JoinFunnel to_team;
    to_team.team_count = 2;
    requestAutoTeam(&to_team);
    EXPECT_TRUE(adoptForcedTeam(&to_team, 1));
    EXPECT_FALSE(to_team.auto_pending);

    JoinFunnel to_spec;
    to_spec.team_count = 2;
    requestAutoTeam(&to_spec);
    EXPECT_TRUE(adoptForcedTeam(&to_spec, k_spectator_team));
    EXPECT_FALSE(to_spec.auto_pending);
}

TEST(AdoptForcedTeamTest, TeamZeroIsPlayableInATeamlessMode) {
    JoinFunnel funnel;
    funnel.team_count = 0;
    EXPECT_TRUE(adoptForcedTeam(&funnel, 0));
    ASSERT_TRUE(funnel.team.has_value());
    EXPECT_EQ(*funnel.team, 0);
}

TEST(ResetFunnelForModeTest, PutsTheFunnelOnTheTeamStepWithTheNewCount) {
    JoinFunnel funnel = playingOn(2);
    funnel.watching = true;
    funnel.auto_pending = true;
    resetFunnelForMode(&funnel, 0, false);
    EXPECT_EQ(funnel.team_count, 0);
    EXPECT_FALSE(funnel.team.has_value());
    EXPECT_FALSE(funnel.loadout_confirmed);
    EXPECT_FALSE(funnel.has_body);
    EXPECT_FALSE(funnel.watching);
    EXPECT_FALSE(funnel.auto_pending);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team);
}

TEST(ResetFunnelForModeTest, AKeptTeamStaysAndEverythingElseClears) {
    JoinFunnel funnel = playingOn(2);
    funnel.roles = true;
    funnel.role = PlayerRole::k_defense;
    funnel.auto_pending = true;
    resetFunnelForMode(&funnel, 2, true);
    EXPECT_EQ(funnel.team, std::optional<std::uint8_t>{2});
    EXPECT_FALSE(funnel.role.has_value());
    EXPECT_FALSE(funnel.loadout_confirmed);
    EXPECT_FALSE(funnel.has_body);
    EXPECT_FALSE(funnel.watching);
    EXPECT_FALSE(funnel.auto_pending);
}

TEST(ResetFunnelForModeTest, AKeptTeamLandsOnTheLoadoutStepWithoutRoles) {
    JoinFunnel funnel = playingOn(1);
    funnel.roles = false;
    resetFunnelForMode(&funnel, 2, true);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
}

TEST(ResetFunnelForModeTest, AKeptTeamLandsOnTheRoleStepWithRoles) {
    JoinFunnel funnel = playingOn(1);
    funnel.roles = true;
    funnel.role = PlayerRole::k_defense;
    resetFunnelForMode(&funnel, 2, true);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_role);
}

TEST(ResetFunnelForModeTest, ADroppedTeamIsUnset) {
    JoinFunnel funnel = playingOn(1);
    resetFunnelForMode(&funnel, 2, false);
    EXPECT_FALSE(funnel.team.has_value());
    EXPECT_EQ(funnel.team_count, 2);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team);
}

// --- restartFunnelForMap ---

TEST(RestartFunnelForMapTest, EveryFunnelStepReturnsToTheTeamStep) {
    JoinFunnel playing = playingOn(1);
    JoinFunnel spawn = playingOn(1);
    spawn.has_body = false;
    JoinFunnel loadout = spawn;
    loadout.loadout_confirmed = false;
    JoinFunnel role = loadout;
    role.roles = true;
    for (JoinFunnel funnel : {playing, spawn, loadout, role}) {
        JoinStage const before = joinStage(funnel);
        bool const roles = funnel.roles;
        restartFunnelForMap(&funnel);
        EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team) << static_cast<int>(before);
        EXPECT_EQ(funnel.team_count, 2);
        EXPECT_EQ(funnel.roles, roles);
        EXPECT_FALSE(funnel.team.has_value());
        EXPECT_FALSE(funnel.role.has_value());
    }
    EXPECT_EQ(joinStage(role), JoinStage::k_pick_role);  // the fixtures cover each stage
    EXPECT_EQ(joinStage(loadout), JoinStage::k_pick_loadout);
    EXPECT_EQ(joinStage(spawn), JoinStage::k_pick_spawn);
}

TEST(RestartFunnelForMapTest, ADeliberateSpectatorKeepsWatching) {
    JoinFunnel funnel = playingOn(1);
    pickWatch(&funnel);
    ASSERT_EQ(joinStage(funnel), JoinStage::k_watching);
    restartFunnelForMap(&funnel);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_watching);
    EXPECT_TRUE(funnel.watching);
    EXPECT_EQ(funnel.team_count, 2);
}

TEST(RestartFunnelForMapTest, ClearsAutoPending) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    requestAutoTeam(&funnel);
    restartFunnelForMap(&funnel);
    EXPECT_FALSE(funnel.auto_pending);
}

// -- isLocalDuelist / spectateActionWord / teamOutOfLives -------------------------------------

MatchViewState duelView(std::vector<std::uint64_t> queue, std::uint64_t local) {
    MatchViewState m;
    m.mode = ModeKind::k_duel;
    m.round_based = true;
    m.team_count = 2;
    m.queue = std::move(queue);
    m.local_agent_id = local;
    return m;
}

TEST(JoinFlowTest, TheLocalPlayerInADuelistSlotIsADuelistAndForfeits) {
    for (std::uint64_t const local : {std::uint64_t{4}, std::uint64_t{6}}) {
        MatchViewState const m = duelView({4, 6, 8}, local);
        EXPECT_TRUE(isLocalDuelist(m));
        EXPECT_EQ(spectateActionWord(m), "forfeit");
    }
}

TEST(JoinFlowTest, AWaitingOrAbsentLocalPlayerIsNoDuelistAndSpectates) {
    for (std::uint64_t const local : {std::uint64_t{8}, std::uint64_t{99}}) {
        MatchViewState const m = duelView({4, 6, 8}, local);
        EXPECT_FALSE(isLocalDuelist(m));
        EXPECT_EQ(spectateActionWord(m), "spectate");
    }
}

TEST(JoinFlowTest, NobodyIsADuelistInAModeThatIsNotRoundBased) {
    MatchViewState m = duelView({4, 6}, 4);
    m.round_based = false;
    m.mode = ModeKind::k_tdm;
    EXPECT_FALSE(isLocalDuelist(m));
    EXPECT_EQ(spectateActionWord(m), "spectate");
}

TEST(JoinFlowTest, NobodyIsADuelistInShootoutAndTheButtonSpectates) {
    MatchViewState m = duelView({4, 6, 8}, 4);
    m.mode = ModeKind::k_shootout;
    for (std::uint64_t const local : {std::uint64_t{4}, std::uint64_t{6}, std::uint64_t{8}}) {
        m.local_agent_id = local;
        EXPECT_FALSE(isLocalDuelist(m)) << local;
        EXPECT_EQ(spectateActionWord(m), "spectate") << local;
    }
}

TEST(JoinFlowTest, TheSecondOfTwoSliceWarsEntrantsIsADuelist) {
    MatchViewState m = duelView({4, 6}, 6);
    m.mode = ModeKind::k_slice_wars;
    EXPECT_TRUE(isLocalDuelist(m));
}

TEST(JoinFlowTest, AShortLadderStillSlotsItsEntrants) {
    MatchViewState const m = duelView({4}, 4);
    EXPECT_TRUE(isLocalDuelist(m));
}

// A mode whose preset scores k_lives, in `phase`: team 1 out of lives, team 2 with one left.
MatchViewState livesView(MatchPhase phase) {
    MatchViewState m;
    m.mode = ModeKind::k_tdm;
    m.phase = phase;
    m.team_count = 2;
    m.team_scores[1] = 0;
    m.team_scores[2] = 1;
    return m;
}

TEST(JoinFlowTest, ATeamIsOutOfLivesAtZeroInALiveKLivesMatch) {
    ASSERT_EQ(rulesFor(ModeKind::k_tdm).scoring, ScoringKind::k_lives);
    MatchViewState const m = livesView(MatchPhase::k_live);
    EXPECT_TRUE(teamOutOfLives(m, 1));
    EXPECT_FALSE(teamOutOfLives(m, 2)) << "lives left";
}

TEST(JoinFlowTest, NoTeamIsOutOfLivesOutsideLive) {
    for (MatchPhase const phase : {MatchPhase::k_warmup, MatchPhase::k_intermission}) {
        EXPECT_FALSE(teamOutOfLives(livesView(phase), 1));
    }
}

TEST(JoinFlowTest, NoTeamIsOutOfLivesUnderAnotherScoringKind) {
    for (ModeKind const kind : k_all_mode_kinds) {
        if (rulesFor(kind).scoring == ScoringKind::k_lives) continue;
        MatchViewState m = livesView(MatchPhase::k_live);
        m.mode = kind;
        EXPECT_FALSE(teamOutOfLives(m, 1)) << static_cast<int>(kind);
    }
}

TEST(JoinFlowTest, OnlyNumberedTeamsCanBeOutOfLives) {
    MatchViewState m = livesView(MatchPhase::k_live);
    m.team_scores[0] = 0;
    m.team_scores[3] = 0;
    EXPECT_FALSE(teamOutOfLives(m, 0));
    EXPECT_FALSE(teamOutOfLives(m, 3));
    EXPECT_FALSE(teamOutOfLives(m, k_spectator_team));
}

PlayerState bodyOn(std::uint8_t team, suit::SuitType s) {
    PlayerState p;
    p.spawn.team_id = team;
    p.spawn.suit_type = s;
    return p;
}

TEST(BodiesInSuitTest, CountsOnlyThatTeamInThatSuit) {
    std::vector<PlayerState> const bodies{
        bodyOn(1, suit::SuitType::k_heavy), bodyOn(1, suit::SuitType::k_heavy),
        bodyOn(1, suit::SuitType::k_light), bodyOn(2, suit::SuitType::k_heavy)};
    EXPECT_EQ(bodiesInSuit(bodies, 1, suit::SuitType::k_heavy), 2U);
    EXPECT_EQ(bodiesInSuit(bodies, 1, suit::SuitType::k_light), 1U);
    EXPECT_EQ(bodiesInSuit(bodies, 1, suit::SuitType::k_medium), 0U);
    EXPECT_EQ(bodiesInSuit(bodies, 2, suit::SuitType::k_heavy), 1U);
    EXPECT_EQ(bodiesInSuit({}, 1, suit::SuitType::k_heavy), 0U);
}

MatchViewState heavyCappedAtOneThird(std::uint8_t population_of_team_1) {
    MatchViewState m;
    m.suit_cap_thirds = {3, 2, 1};
    m.team_count = 2;
    m.team_population[1] = population_of_team_1;
    return m;
}

TEST(SuitAllowedForTeamTest, ALocalPlayerOnTheTeamIsAlreadyInThePopulation) {
    // population 3 with the local player's body in it: n = 3.
    MatchViewState m = heavyCappedAtOneThird(3);
    m.local_team = 1;
    std::size_t const cap = suitCap(1, 3);
    EXPECT_TRUE(suitAllowedForTeam(m, std::uint8_t{1}, 1, suit::SuitType::k_heavy, cap - 1));
    EXPECT_FALSE(suitAllowedForTeam(m, std::uint8_t{1}, 1, suit::SuitType::k_heavy, cap));
}

TEST(SuitAllowedForTeamTest, APlayerNotOnTheTeamCountsOneMore) {
    // population 3 without the local player: n = 4.
    MatchViewState m = heavyCappedAtOneThird(3);
    m.local_team = 2;
    std::size_t const cap = suitCap(1, 4);
    ASSERT_GT(cap, suitCap(1, 3)) << "test setup: the extra player must change the cap";
    EXPECT_TRUE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_heavy, cap - 1));
    EXPECT_FALSE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_heavy, cap));
}

TEST(SuitAllowedForTeamTest, AnUncappedSuitIsAllowedHoweverFull) {
    MatchViewState const m = heavyCappedAtOneThird(2);
    EXPECT_TRUE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_light, 50));
}

TEST(SuitAllowedForTeamTest, AClosedSuitIsNeverAllowed) {
    MatchViewState m;
    m.suit_cap_thirds = {0, 3, 0};
    m.team_count = 2;
    m.team_population[1] = 1;
    EXPECT_FALSE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_light, 0));
    EXPECT_FALSE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_heavy, 0));
    EXPECT_TRUE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_medium, 0));
}

// A bodiless ladder entrant on the team is already in the announced population, as the server
// counts it: n = 3 -> suitCap(1, 3).
TEST(SuitAllowedForTeamTest, ABodilessLadderEntrantOnTheTeamIsNotCountedTwice) {
    MatchViewState m = heavyCappedAtOneThird(3);
    m.local_agent_id = 42;
    m.queue = {7, 42};
    m.local_team = 1;
    std::size_t const cap = suitCap(1, 3);
    ASSERT_LT(cap, suitCap(1, 4)) << "test setup: double counting must change the cap";
    EXPECT_TRUE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_heavy, cap - 1));
    EXPECT_FALSE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_heavy, cap));
}

// After an auto-join the id-less joiner has a team but is in no population yet: n = 3 + 1. Its
// id is not on the ladder (the unspawned id never is; ui may not name net's constant).
TEST(SuitAllowedForTeamTest, AnIdlessJoinerWithATeamCountsOneMore) {
    MatchViewState m = heavyCappedAtOneThird(3);
    m.local_agent_id = 99;
    m.queue = {7, 8};
    m.local_team = 1;
    std::size_t const cap = suitCap(1, 4);
    EXPECT_TRUE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_heavy, cap - 1));
    EXPECT_FALSE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_heavy, cap));
}

// A body on another team, or a ladder entrant recorded on another team, counts one more.
TEST(SuitAllowedForTeamTest, APlayerOfAnotherTeamCountsOneMoreBodyOrNot) {
    MatchViewState m = heavyCappedAtOneThird(3);
    m.local_agent_id = 42;
    m.queue = {42};
    m.local_team = 2;
    std::size_t const cap = suitCap(1, 4);
    EXPECT_TRUE(suitAllowedForTeam(m, std::nullopt, 1, suit::SuitType::k_heavy, cap - 1));
    EXPECT_TRUE(suitAllowedForTeam(m, std::uint8_t{2}, 1, suit::SuitType::k_heavy, cap - 1));
    EXPECT_FALSE(suitAllowedForTeam(m, std::uint8_t{2}, 1, suit::SuitType::k_heavy, cap));
}

TEST(LocalBodyTeamTest, IsTheBodysTeamOnlyWithABody) {
    PlayerState p;
    p.spawn.team_id = 2;
    EXPECT_EQ(localBodyTeam(true, p), std::optional<std::uint8_t>{2});
    EXPECT_EQ(localBodyTeam(false, p), std::nullopt);
}

// Teams a duel does not play (team 0, spectators) are never capped, as on the server.
TEST(SuitAllowedForTeamTest, AnUnplayedTeamAllowsEveryClosedSuit) {
    MatchViewState m;
    m.suit_cap_thirds = {0, 3, 0};
    m.team_count = 2;
    for (std::uint8_t const team : {std::uint8_t{0}, k_spectator_team}) {
        EXPECT_TRUE(suitAllowedForTeam(m, std::nullopt, team, suit::SuitType::k_light, 0));
        EXPECT_TRUE(suitAllowedForTeam(m, std::nullopt, team, suit::SuitType::k_heavy, 0));
    }
}

// --- the role step ---

// Team 1 picked in a mode with roles, no role yet.
JoinFunnel roleFunnel() {
    JoinFunnel funnel;
    funnel.team_count = 2;
    syncModeRoles(&funnel, true);
    EXPECT_TRUE(pickTeam(&funnel, 1));
    return funnel;
}

PlayerRole const k_all_roles[] = {PlayerRole::k_flex, PlayerRole::k_capper, PlayerRole::k_offense,
                                  PlayerRole::k_defense, PlayerRole::k_on_flag};

TEST(JoinFlowRoleTest, EveryStageIsReachableAndTheRoleStepOnlyWithRoles) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team);
    funnel.roles = true;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team);
    funnel.team = 1;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_role);
    EXPECT_FALSE(canRequestSpawn(funnel));
    funnel.role = PlayerRole::k_defense;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
    funnel.loadout_confirmed = true;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_spawn);
    funnel.has_body = true;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_playing);
    funnel.watching = true;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_watching);
}

TEST(JoinFlowRoleTest, WithoutRolesATeamWithNoRoleIsAtTheLoadoutStep) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    funnel.team = 1;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
}

TEST(JoinFlowRoleTest, WatchingAndHasBodyOutrankTheRoleStep) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    funnel.roles = true;
    funnel.team = 1;
    funnel.has_body = true;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_playing);
    funnel.watching = true;
    EXPECT_EQ(joinStage(funnel), JoinStage::k_watching);
}

TEST(JoinFlowRoleTest, PickRoleAcceptsEveryRoleAndAdvances) {
    for (PlayerRole const role : k_all_roles) {
        SCOPED_TRACE(static_cast<int>(role));
        JoinFunnel funnel = roleFunnel();
        ASSERT_EQ(joinStage(funnel), JoinStage::k_pick_role);
        EXPECT_TRUE(pickRole(&funnel, role));
        EXPECT_EQ(funnel.role, std::optional<PlayerRole>{role});
        EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
    }
}

TEST(JoinFlowRoleTest, PickRoleWithAConfirmedLoadoutReachesTheSpawnStep) {
    JoinFunnel funnel = roleFunnel();
    confirmLoadout(&funnel);
    ASSERT_TRUE(pickRole(&funnel, PlayerRole::k_capper));
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_spawn);
    EXPECT_TRUE(canRequestSpawn(funnel));
}

void expectRefusedUnchanged(JoinFunnel funnel) {
    JoinFunnel const before = funnel;
    EXPECT_FALSE(pickRole(&funnel, PlayerRole::k_defense));
    EXPECT_EQ(funnel.role, before.role);
    EXPECT_EQ(funnel.team, before.team);
    EXPECT_EQ(funnel.watching, before.watching);
    EXPECT_EQ(funnel.auto_pending, before.auto_pending);
    EXPECT_EQ(funnel.roles, before.roles);
    EXPECT_EQ(joinStage(funnel), joinStage(before));
}

TEST(JoinFlowRoleTest, PickRoleIsRefusedWithoutRoles) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    ASSERT_TRUE(pickTeam(&funnel, 1));
    expectRefusedUnchanged(funnel);
}

TEST(JoinFlowRoleTest, PickRoleIsRefusedWithoutATeam) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    syncModeRoles(&funnel, true);
    expectRefusedUnchanged(funnel);
}

TEST(JoinFlowRoleTest, PickRoleIsRefusedWhileWatching) {
    JoinFunnel funnel = roleFunnel();
    pickWatch(&funnel);
    expectRefusedUnchanged(funnel);
}

TEST(JoinFlowRoleTest, PickRoleIsRefusedWhileAutoPending) {
    JoinFunnel funnel = roleFunnel();
    requestAutoTeam(&funnel);
    expectRefusedUnchanged(funnel);
}

// A funnel with roles, team 1 and a picked role.
JoinFunnel rolePicked() {
    JoinFunnel funnel = roleFunnel();
    EXPECT_TRUE(pickRole(&funnel, PlayerRole::k_offense));
    return funnel;
}

TEST(JoinFlowRoleTest, PickingTheSameTeamAgainUnsetsTheRole) {
    JoinFunnel funnel = rolePicked();
    ASSERT_TRUE(pickTeam(&funnel, 1));
    EXPECT_FALSE(funnel.role.has_value());
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_role);
}

TEST(JoinFlowRoleTest, PickingAnotherTeamUnsetsTheRole) {
    JoinFunnel funnel = rolePicked();
    ASSERT_TRUE(pickTeam(&funnel, 2));
    EXPECT_FALSE(funnel.role.has_value());
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_role);
}

TEST(JoinFlowRoleTest, ARefusedTeamPickKeepsTheRole) {
    JoinFunnel funnel = rolePicked();
    ASSERT_FALSE(pickTeam(&funnel, 3));
    EXPECT_EQ(funnel.role, std::optional<PlayerRole>{PlayerRole::k_offense});
}

TEST(JoinFlowRoleTest, AForcedMoveOntoAnotherTeamUnsetsTheRole) {
    JoinFunnel funnel = rolePicked();
    EXPECT_TRUE(adoptForcedTeam(&funnel, 2));
    EXPECT_FALSE(funnel.role.has_value());
}

TEST(JoinFlowRoleTest, AForcedMoveToSpectatorsUnsetsTheRole) {
    JoinFunnel funnel = rolePicked();
    EXPECT_TRUE(adoptForcedTeam(&funnel, k_spectator_team));
    EXPECT_FALSE(funnel.role.has_value());
}

TEST(JoinFlowRoleTest, AForcedMoveOntoTheSameTeamKeepsTheRole) {
    JoinFunnel funnel = rolePicked();
    (void)adoptForcedTeam(&funnel, 1);
    EXPECT_EQ(funnel.role, std::optional<PlayerRole>{PlayerRole::k_offense});
}

TEST(JoinFlowRoleTest, PickWatchUnsetsTheRole) {
    JoinFunnel funnel = rolePicked();
    pickWatch(&funnel);
    EXPECT_FALSE(funnel.role.has_value());
}

TEST(JoinFlowRoleTest, AModeResetUnsetsTheRoleAndLeavesRolesAlone) {
    JoinFunnel funnel = rolePicked();
    resetFunnelForMode(&funnel, 2, false);
    EXPECT_FALSE(funnel.role.has_value());
    EXPECT_TRUE(funnel.roles);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team);
}

TEST(JoinFlowRoleTest, ATeamCountThatDropsTheTeamUnsetsTheRole) {
    JoinFunnel funnel = roleFunnel();
    ASSERT_TRUE(pickTeam(&funnel, 2));
    ASSERT_TRUE(pickRole(&funnel, PlayerRole::k_on_flag));
    syncTeamCount(&funnel, 1);
    EXPECT_FALSE(funnel.team.has_value());
    EXPECT_FALSE(funnel.role.has_value());
}

TEST(JoinFlowRoleTest, ATeamCountThatKeepsTheTeamKeepsTheRole) {
    JoinFunnel funnel = rolePicked();
    syncTeamCount(&funnel, 4);
    EXPECT_EQ(funnel.team, std::optional<std::uint8_t>{1});
    EXPECT_EQ(funnel.role, std::optional<PlayerRole>{PlayerRole::k_offense});
}

TEST(JoinFlowRoleTest, SyncModeRolesFalseClearsRolesAndTheRole) {
    JoinFunnel funnel = rolePicked();
    syncModeRoles(&funnel, false);
    EXPECT_FALSE(funnel.roles);
    EXPECT_FALSE(funnel.role.has_value());
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_loadout);
}

TEST(JoinFlowRoleTest, SyncModeRolesTrueWhenAlreadyTrueKeepsTheRole) {
    JoinFunnel funnel = rolePicked();
    syncModeRoles(&funnel, true);
    EXPECT_TRUE(funnel.roles);
    EXPECT_EQ(funnel.role, std::optional<PlayerRole>{PlayerRole::k_offense});
}

TEST(JoinFlowRoleTest, TheRoleSurvivesADeath) {
    JoinFunnel funnel = rolePicked();
    funnel.has_body = true;
    funnel.has_body = false;
    EXPECT_EQ(funnel.role, std::optional<PlayerRole>{PlayerRole::k_offense});
    EXPECT_NE(joinStage(funnel), JoinStage::k_pick_role);
}

TEST(JoinFlowRoleTest, ConfirmLoadoutKeepsTheRole) {
    JoinFunnel funnel = rolePicked();
    confirmLoadout(&funnel);
    EXPECT_EQ(funnel.role, std::optional<PlayerRole>{PlayerRole::k_offense});
}

TEST(JoinFlowRoleTest, AnAutoJoinAnswerLeavesTheRoleOwed) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    syncModeRoles(&funnel, true);
    requestAutoTeam(&funnel);
    ASSERT_TRUE(adoptServerTeam(&funnel, 2));
    EXPECT_FALSE(funnel.role.has_value());
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_role);
}

}  // namespace
}  // namespace unbound::ui
