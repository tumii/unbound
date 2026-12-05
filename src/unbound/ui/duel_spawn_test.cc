/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/duel_spawn.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/round_roster.hpp"

namespace unbound::ui {
namespace {

// A promoted duelist in the warmup that promoted it: teamed, bodiless, and
// already having walked the funnel once this session (the ordinary re-
// promotion case -- see NeverAutoSpawnedWithoutAConfirmedSpawn for the
// first-ever-promotion case, which must NOT auto-spawn).
DuelSpawnState promoted() {
    return DuelSpawnState{/*round_based=*/true, /*team_id=*/1,
                          /*has_body=*/false,   MatchPhase::k_warmup,
                          /*round_index=*/0,    /*has_confirmed_spawn=*/true};
}

TEST(DuelSpawnTest, PromotedAndBodilessWantsASpawn) {
    EXPECT_TRUE(wantsPromotionSpawn(promoted()));
}

TEST(DuelSpawnTest, ABodiedDuelistWantsNothing) {
    DuelSpawnState state = promoted();
    state.has_body = true;
    EXPECT_FALSE(wantsPromotionSpawn(state));
}

TEST(DuelSpawnTest, ASpectatorOrUntemedPlayerWantsNothing) {
    DuelSpawnState spectator = promoted();
    spectator.team_id = k_spectator_team;
    EXPECT_FALSE(wantsPromotionSpawn(spectator));
    DuelSpawnState no_team = promoted();
    no_team.team_id = 0;
    EXPECT_FALSE(wantsPromotionSpawn(no_team));
}

TEST(DuelSpawnTest, AModeWithoutRoundsIsNeverAutoSpawned) {
    DuelSpawnState state = promoted();
    state.round_based = false;
    EXPECT_FALSE(wantsPromotionSpawn(state))
        << "roam/tdm keep the ordinary picker flow -- nothing spawns behind the player's back";
}

TEST(DuelSpawnTest, AnEliminatedDuelistIsNotSpawnedMidRound) {
    DuelSpawnState state = promoted();
    state.phase = MatchPhase::k_live;
    EXPECT_FALSE(wantsPromotionSpawn(state))
        << "elimination is bodiless by design; the server refuses a body until the round ends";
}

// THE join-funnel-bypass regression: a team can land on the
// server (the ladder's own queue bookkeeping, independent of any click --
// see GameHost's construction-time joinQueue) before the player has ever
// walked the funnel. Without has_confirmed_spawn, this reads as an ordinary
// promotion and auto-spawns at whatever placeholder state the caller holds,
// skipping loadout and spawn-point entirely.
TEST(DuelSpawnTest, NeverAutoSpawnedWithoutAConfirmedSpawn) {
    DuelSpawnState state = promoted();
    state.has_confirmed_spawn = false;
    EXPECT_FALSE(wantsPromotionSpawn(state))
        << "a team landing on the server is not the same as the funnel confirming a spawn";
}

// Every state the rule asks a spawn for: warmup and intermission, each numbered team.
std::vector<DuelSpawnState> askingStates() {
    std::vector<DuelSpawnState> out;
    for (MatchPhase const phase : {MatchPhase::k_warmup, MatchPhase::k_intermission}) {
        for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
            DuelSpawnState s = promoted();
            s.phase = phase;
            s.team_id = team;
            out.push_back(s);
        }
    }
    return out;
}

TEST(DuelSpawnTest, ARunningShootoutRoundSilencesEveryAsk) {
    for (DuelSpawnState state : askingStates()) {
        ASSERT_FALSE(state.shootout_round_running);
        EXPECT_TRUE(wantsPromotionSpawn(state));
        state.shootout_round_running = true;
        EXPECT_FALSE(wantsPromotionSpawn(state))
            << "phase " << int(state.phase) << " team " << int(state.team_id);
    }
}

TEST(DuelSpawnTest, ShootoutWarmupStillAsks) {
    DuelSpawnState state = promoted();
    state.shootout_round_running = shootoutRoundRunning(ModeKind::k_shootout, MatchPhase::k_warmup);
    EXPECT_TRUE(wantsPromotionSpawn(state));
}

TEST(DuelSpawnTest, ExactlyOneIntentPerPromotion) {
    DuelSpawnIntent intent;
    DuelSpawnState const state = promoted();
    EXPECT_TRUE(intent.poll(state, 0));
    for (int i = 1; i < 100; ++i) {
        EXPECT_FALSE(intent.poll(state, i)) << "a promotion must not spam a request per frame";
    }
}

TEST(DuelSpawnTest, NoIntentWhenAlreadyBodiedOrNotPromoted) {
    DuelSpawnIntent bodied;
    DuelSpawnState state = promoted();
    state.has_body = true;
    for (int i = 0; i < 100; ++i) EXPECT_FALSE(bodied.poll(state, i));

    DuelSpawnIntent spectating;
    state = promoted();
    state.team_id = k_spectator_team;
    for (int i = 0; i < 100; ++i) EXPECT_FALSE(spectating.poll(state, i));
}

TEST(DuelSpawnTest, TheNextRoundsIntermissionRearmsTheIntent) {
    DuelSpawnIntent intent;
    DuelSpawnState state = promoted();
    EXPECT_TRUE(intent.poll(state, 0));
    // The round ran and ended: intermission is the respawn window, and this
    // duelist is bodiless again.
    state.phase = MatchPhase::k_intermission;
    state.round_index = 1;
    EXPECT_TRUE(intent.poll(state, 1));
    EXPECT_FALSE(intent.poll(state, 2));
}

TEST(DuelSpawnTest, AMatchRestartBackToWarmupRearmsTheIntent) {
    DuelSpawnIntent intent;
    DuelSpawnState state = promoted();
    EXPECT_TRUE(intent.poll(state, 0));
    // The match ended: the ladder rotated, round_index reset, phase back to
    // warmup -- the same (phase, round) pair the first promotion had.
    state.phase = MatchPhase::k_intermission;
    state.round_index = 3;
    EXPECT_TRUE(intent.poll(state, 1));
    state.phase = MatchPhase::k_warmup;
    state.round_index = 0;
    EXPECT_TRUE(intent.poll(state, 2)) << "a reset round index must not look like the old epoch";
}

TEST(DuelSpawnTest, AnUnansweredIntentRetriesAfterTheInterval) {
    DuelSpawnIntent intent;
    DuelSpawnState const state = promoted();
    EXPECT_TRUE(intent.poll(state, 0));
    EXPECT_FALSE(intent.poll(state, k_duel_spawn_retry_ns - 1));
    EXPECT_TRUE(intent.poll(state, k_duel_spawn_retry_ns))
        << "a lost spawn request would otherwise strand the whole ladder";
}

}  // namespace
}  // namespace unbound::ui
