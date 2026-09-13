#include "src/unbound/ui/join_prompt.hpp"

#include <gtest/gtest.h>

#include <string>

namespace unbound::ui {
namespace {

// Every unfinished step names itself in plain language, in the funnel's order.
TEST(JoinPromptTest, EveryFunnelStepNamesItselfInOrder) {
    JoinPrompt const team = joinPromptFor(JoinStage::k_pick_team, true);
    EXPECT_TRUE(team.show);
    EXPECT_EQ(team.step, 1);
    EXPECT_STREQ(team.title, "CHOOSE YOUR TEAM");
    EXPECT_EQ(team.tone, JoinPromptTone::k_step);

    JoinPrompt const loadout = joinPromptFor(JoinStage::k_pick_loadout, true);
    EXPECT_TRUE(loadout.show);
    EXPECT_EQ(loadout.step, 2);
    EXPECT_STREQ(loadout.title, "CHOOSE YOUR LOADOUT");
    EXPECT_EQ(loadout.tone, JoinPromptTone::k_step);

    JoinPrompt const spawn = joinPromptFor(JoinStage::k_pick_spawn, true);
    EXPECT_TRUE(spawn.show);
    EXPECT_EQ(spawn.step, 3);
    EXPECT_STREQ(spawn.title, "CHOOSE YOUR SPAWN POINT");
    EXPECT_EQ(spawn.tone, JoinPromptTone::k_step);
}

// A complete funnel says nothing at all: the prompt is gone the moment a body
// exists, in either mode shape.
TEST(JoinPromptTest, PlayingShowsNoPrompt) {
    for (bool has_teams : {false, true}) {
        JoinPrompt const prompt = joinPromptFor(JoinStage::k_playing, has_teams);
        EXPECT_FALSE(prompt.show);
        EXPECT_EQ(prompt.step, 0);
        EXPECT_STREQ(prompt.title, "");
    }
}

// Spectating is a resting state, not an unfinished step: it is shown, but with
// no step number and the calmer tone, and it still offers the way back in.
TEST(JoinPromptTest, WatchingShowsTheSpectatingForm) {
    JoinPrompt const prompt = joinPromptFor(JoinStage::k_watching, true);
    EXPECT_TRUE(prompt.show);
    EXPECT_EQ(prompt.step, 0);
    EXPECT_STREQ(prompt.title, "SPECTATING");
    EXPECT_EQ(prompt.tone, JoinPromptTone::k_resting);
    EXPECT_STREQ(prompt.keys, k_team_keys_hint);
}

// The keys quoted are the picker's own, never a second list: the team step
// follows the mode's shape (F1-F4 with teams, F1 alone without), the loadout
// step the nine loadout keys, the spawn step the confirm key.
TEST(JoinPromptTest, KeyHintsComeFromTheOneKeyList) {
    EXPECT_STREQ(joinPromptFor(JoinStage::k_pick_team, true).keys, k_team_keys_hint);
    EXPECT_STREQ(joinPromptFor(JoinStage::k_pick_team, false).keys, k_play_key_hint);
    EXPECT_STREQ(joinPromptFor(JoinStage::k_pick_loadout, true).keys, k_loadout_keys_hint);
    EXPECT_STREQ(joinPromptFor(JoinStage::k_pick_loadout, true).aside_keys,
                 k_loadout_screen_key_hint);
    EXPECT_STREQ(joinPromptFor(JoinStage::k_pick_spawn, true).keys, k_spawn_confirm_key_hint);
    EXPECT_STREQ(joinPromptFor(JoinStage::k_watching, false).keys, k_play_key_hint);

    // F5 auto-join is named on the team step's action line, from the same
    // constant the picker's own "Auto (F5)" button reads.
    EXPECT_NE(
        std::string(joinPromptFor(JoinStage::k_pick_team, true).action).find(k_auto_team_key_hint),
        std::string::npos);
}

// F5 only makes sense where there is more than one team to land on: the
// team-step prompt names it in team modes, and says nothing about it in a
// teamless one, where F1 is play.
TEST(JoinPromptTest, TeamStepNamesF5AutoJoinOnlyInTeamModes) {
    EXPECT_NE(
        std::string(joinPromptFor(JoinStage::k_pick_team, true).action).find(k_auto_team_key_hint),
        std::string::npos);
    EXPECT_EQ(
        std::string(joinPromptFor(JoinStage::k_pick_team, false).action).find(k_auto_team_key_hint),
        std::string::npos);
}

// The team step offers a second way out (spectate) and the loadout step offers the full editor
// (N); the spawn step and the resting/watching prompt offer neither, so the draw site's optional
// line stays empty there.
TEST(JoinPromptTest, OnlyTeamAndLoadoutStepsOfferAnAside) {
    EXPECT_STREQ(joinPromptFor(JoinStage::k_pick_team, true).aside_keys, k_spectate_key_hint);
    EXPECT_STREQ(joinPromptFor(JoinStage::k_pick_loadout, true).aside_keys,
                 k_loadout_screen_key_hint);
    EXPECT_STREQ(joinPromptFor(JoinStage::k_pick_spawn, true).aside_keys, "");
    EXPECT_STREQ(joinPromptFor(JoinStage::k_watching, true).aside_keys, "");
}

// Every prompt shown carries an action line, and no step number ever exceeds
// the count the "step N of M" line advertises.
TEST(JoinPromptTest, ShownPromptsAreComplete) {
    for (JoinStage stage : {JoinStage::k_pick_team, JoinStage::k_pick_loadout,
                            JoinStage::k_pick_spawn, JoinStage::k_watching}) {
        for (bool has_teams : {false, true}) {
            JoinPrompt const prompt = joinPromptFor(stage, has_teams);
            EXPECT_TRUE(prompt.show);
            EXPECT_FALSE(std::string(prompt.title).empty());
            EXPECT_FALSE(std::string(prompt.keys).empty());
            EXPECT_FALSE(std::string(prompt.action).empty());
            EXPECT_LE(prompt.step, k_join_prompt_step_count);
        }
    }
}

// The mapping is a pure compile-time function of the stage -- usable in a
// constexpr context, so it can never grow a hidden dependency on frame state.
TEST(JoinPromptTest, TheMappingIsConstexpr) {
    static constexpr JoinPrompt k_prompt = joinPromptFor(JoinStage::k_pick_loadout, true);
    static_assert(k_prompt.show);
    static_assert(k_prompt.step == 2);
    EXPECT_STREQ(k_prompt.title, "CHOOSE YOUR LOADOUT");
}

// The out-of-zone refusal replaces the step prompt for exactly the refused
// pick, and outranks even a complete funnel's silence (a live player re-picking
// its next spawn must be told why nothing happened).
TEST(JoinPromptTest, RefusedPickShowsTheOutOfZonePrompt) {
    for (JoinStage stage : {JoinStage::k_pick_spawn, JoinStage::k_playing}) {
        JoinPrompt const refused =
            spawnPickPromptFor(stage, true, SpawnPickRefusal::k_outside_zone);
        EXPECT_TRUE(refused.show);
        EXPECT_STREQ(refused.action, k_spawn_zone_refusal_text);
        EXPECT_EQ(refused.step, k_join_prompt_step_count);  // still the spawn step
        EXPECT_EQ(refused.tone, JoinPromptTone::k_step);
    }
}

// The too-close-to-a-teammate refusal is a distinct prompt from the out-of-zone one.
TEST(JoinPromptTest, RefusedPickShowsTheReservedNearbyPrompt) {
    for (JoinStage stage : {JoinStage::k_pick_spawn, JoinStage::k_playing}) {
        JoinPrompt const refused =
            spawnPickPromptFor(stage, true, SpawnPickRefusal::k_reserved_nearby);
        EXPECT_TRUE(refused.show);
        EXPECT_STREQ(refused.action, k_spawn_reserved_refusal_text);
        EXPECT_EQ(refused.step, k_join_prompt_step_count);
        EXPECT_EQ(refused.tone, JoinPromptTone::k_step);
    }
}

// The outside-the-play-area refusal is a distinct prompt from either zone/reservation refusal.
TEST(JoinPromptTest, RefusedPickShowsTheOutsideBoundsPrompt) {
    for (JoinStage stage : {JoinStage::k_pick_spawn, JoinStage::k_playing}) {
        JoinPrompt const refused =
            spawnPickPromptFor(stage, true, SpawnPickRefusal::k_outside_bounds);
        EXPECT_TRUE(refused.show);
        EXPECT_STREQ(refused.title, "OUTSIDE THE PLAY AREA");
        EXPECT_STREQ(refused.action, k_spawn_bounds_refusal_text);
        EXPECT_EQ(refused.step, k_join_prompt_step_count);
        EXPECT_EQ(refused.tone, JoinPromptTone::k_step);
    }
}

// Nothing refused: the funnel's own prompt stands, unchanged, at every stage.
TEST(JoinPromptTest, AcceptedPickLeavesTheFunnelPromptAlone) {
    for (JoinStage stage : {JoinStage::k_pick_team, JoinStage::k_pick_loadout,
                            JoinStage::k_pick_spawn, JoinStage::k_watching, JoinStage::k_playing}) {
        for (bool has_teams : {false, true}) {
            JoinPrompt const prompt =
                spawnPickPromptFor(stage, has_teams, SpawnPickRefusal::k_none);
            JoinPrompt const plain = joinPromptFor(stage, has_teams);
            EXPECT_EQ(prompt.show, plain.show);
            EXPECT_STREQ(prompt.title, plain.title);
            EXPECT_STRNE(prompt.action, k_spawn_zone_refusal_text);
        }
    }
}

// --- joinPromptPlacement ---------------------------------------------------

TEST(JoinPromptPlacementTest, TeamAndLoadoutStepsDrawCentred) {
    EXPECT_EQ(joinPromptPlacement(joinPromptFor(JoinStage::k_pick_team, true)),
              JoinPromptPlacement::k_centre);
    EXPECT_EQ(joinPromptPlacement(joinPromptFor(JoinStage::k_pick_loadout, true)),
              JoinPromptPlacement::k_centre);
}

TEST(JoinPromptPlacementTest, SpawnStepEachRefusalWatchingAndHiddenDrawInTheColumn) {
    EXPECT_EQ(joinPromptPlacement(joinPromptFor(JoinStage::k_pick_spawn, true)),
              JoinPromptPlacement::k_column);
    EXPECT_EQ(joinPromptPlacement(joinPromptFor(JoinStage::k_watching, true)),
              JoinPromptPlacement::k_column);
    EXPECT_EQ(joinPromptPlacement(spawnPickPromptFor(JoinStage::k_pick_spawn, true,
                                                     SpawnPickRefusal::k_outside_zone)),
              JoinPromptPlacement::k_column);
    EXPECT_EQ(joinPromptPlacement(spawnPickPromptFor(JoinStage::k_pick_spawn, true,
                                                     SpawnPickRefusal::k_reserved_nearby)),
              JoinPromptPlacement::k_column);
    EXPECT_EQ(joinPromptPlacement(spawnPickPromptFor(JoinStage::k_pick_spawn, true,
                                                     SpawnPickRefusal::k_outside_bounds)),
              JoinPromptPlacement::k_column);
    EXPECT_EQ(joinPromptPlacement(JoinPrompt{}), JoinPromptPlacement::k_column);
}

}  // namespace
}  // namespace unbound::ui
