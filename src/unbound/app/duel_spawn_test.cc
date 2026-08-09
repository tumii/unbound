#include "src/unbound/app/duel_spawn.hpp"

#include <gtest/gtest.h>

#include "src/unbound/world/game_mode.hpp"

namespace unbound::app {
namespace {

// A promoted duelist in the warmup that promoted it: teamed, bodiless.
DuelSpawnState promoted() {
    return DuelSpawnState{/*round_based=*/true, /*team_id=*/1, /*has_body=*/false,
                          MatchPhase::k_warmup, /*round_index=*/0};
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
}  // namespace unbound::app
