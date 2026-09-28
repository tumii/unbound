#include "src/unbound/ui/join_flow.hpp"

#include <gtest/gtest.h>

#include "src/unbound/world/game_mode.hpp"
#include "unbound/common/suit/suit_type.hpp"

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
    EXPECT_TRUE(pickTeam(&teamless, 0)) << "F1 = play, on the no-team team";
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

// bind_respawn's "die and re-pick": the body is gone, but the team and loadout
// already chosen stand, so the funnel lands back on the SPAWN step -- not at
// the top of the funnel, and not parked as a watcher.
TEST(JoinFlowTest, ForfeitingTheBodyLandsOnTheSpawnStep) {
    JoinFunnel funnel;
    funnel.team_count = 2;
    ASSERT_TRUE(pickTeam(&funnel, 1));
    confirmLoadout(&funnel);
    funnel.has_body = true;
    ASSERT_EQ(joinStage(funnel), JoinStage::k_playing);

    forfeitBody(&funnel);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_spawn);
    EXPECT_TRUE(canRequestSpawn(funnel));
    EXPECT_EQ(funnel.team, std::uint8_t{1});
    EXPECT_TRUE(funnel.loadout_confirmed);
    EXPECT_FALSE(funnel.watching);
}

// The per-team loadout seam exists and answers for every suit today.
TEST(JoinFlowTest, EverySuitIsAllowedForEveryTeamToday) {
    for (std::uint8_t team = 0; team <= k_max_teams; ++team) {
        EXPECT_TRUE(suitAllowedForTeam(suit::SuitType::k_light, team));
        EXPECT_TRUE(suitAllowedForTeam(suit::SuitType::k_medium, team));
        EXPECT_TRUE(suitAllowedForTeam(suit::SuitType::k_heavy, team));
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

// The funnel's own input (team/suit keys, F8) must answer while a watcher
// looks at ITS OWN screen, not just the map screen -- the funnel's prompt
// promises "F1-F4 to join in whenever you want" and that promise must hold
// even though the app's render mode reads "playing" for the spectator
// cameras' unrelated sake (the exact collision that left F1-F4 dead: main.cpp
// used to gate the keys on the render mode alone).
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

// bind_respawn (K) always discards whatever body it finds and never offers to
// preserve one -- "die and re-pick" has no non-destructive form. Bodiless, it
// simply reopens with nothing to discard.
TEST(JoinFlowTest, TheRespawnKeyAlwaysDiscardsAndNeverPreserves) {
    FunnelReopen const alive = respawnKeyReopen(/*has_body=*/true);
    EXPECT_TRUE(alive.discard_body);
    EXPECT_FALSE(alive.preserve_body);

    FunnelReopen const bodiless = respawnKeyReopen(/*has_body=*/false);
    EXPECT_FALSE(bodiless.discard_body);
    EXPECT_FALSE(bodiless.preserve_body);
}

// bind_map (M) never discards; it preserves the body it finds, EXACTLY when
// there is one to preserve. Bodiless (watching, a step still owed, or a
// countdown not yet landed) has nothing an edit could protect, so M collapses
// to the same plain reopen K would do -- this is the fact that used to get
// mis-derived as "app_mode == k_playing", which is also true while watching.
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
// this is the single fact that used to be flattened into one is_spectator
// bool (see session.hpp's LocalPlayerView / ui/bodiless_kind.hpp).
TEST(JoinFlowTest, SpectatorCamerasBelongToADeliberateWatchAlone) {
    EXPECT_TRUE(usesSpectatorCameras(/*has_body=*/false, BodilessKind::k_watching));
    EXPECT_FALSE(usesSpectatorCameras(/*has_body=*/false, BodilessKind::k_owed));
    EXPECT_FALSE(usesSpectatorCameras(/*has_body=*/true, BodilessKind::k_watching))
        << "a body makes the question moot";
}

// --- PLAN-server-commands: adoptForcedTeam / resetFunnelForMode ------------------------------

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
    resetFunnelForMode(&funnel, 0);
    EXPECT_EQ(funnel.team_count, 0);
    EXPECT_FALSE(funnel.team.has_value());
    EXPECT_FALSE(funnel.loadout_confirmed);
    EXPECT_FALSE(funnel.has_body);
    EXPECT_FALSE(funnel.watching);
    EXPECT_FALSE(funnel.auto_pending);
    EXPECT_EQ(joinStage(funnel), JoinStage::k_pick_team);
}

}  // namespace
}  // namespace unbound::ui
