/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/waiting_follow.hpp"

#include <cstdint>
#include <optional>

#include "gtest/gtest.h"
#include "unbound/game/match_phase.hpp"

namespace unbound::ui {
namespace {

constexpr std::uint64_t k_a = 11;
constexpr std::uint64_t k_b = 22;
constexpr std::uint64_t k_other = 99;

// A frame in which rule 4 engages on `front`, all else being equal.
WaitingFollowInputs engaging(std::uint64_t front) {
    WaitingFollowInputs in;
    in.waiting_turn = true;
    in.camera_busy = false;
    in.phase = MatchPhase::k_live;
    in.team_front = front;
    in.front_has_body = true;
    return in;
}

// A state already waiting and following `id`, not armed.
WaitingFollowState following(std::uint64_t id) {
    WaitingFollowState state;
    state.was_waiting = true;
    state.armed = false;
    state.followed = id;
    return state;
}

TEST(StepWaitingFollowTest, LeavingTheWaitingStateResetsTheState) {
    WaitingFollowState state = following(k_a);
    state.armed = true;
    WaitingFollowInputs in = engaging(k_b);
    in.waiting_turn = false;
    EXPECT_EQ(stepWaitingFollow(state, in), std::nullopt);
    EXPECT_EQ(state, WaitingFollowState{});
}

TEST(StepWaitingFollowTest, TheRisingEdgeArmsAndRemembersWaiting) {
    WaitingFollowState state;
    WaitingFollowInputs in = engaging(k_a);
    in.camera_busy = true;  // keep rule 4 from consuming the arm
    EXPECT_EQ(stepWaitingFollow(state, in), std::nullopt);
    EXPECT_TRUE(state.armed);
    EXPECT_TRUE(state.was_waiting);
    EXPECT_EQ(state.followed, std::nullopt);
}

TEST(StepWaitingFollowTest, TheRisingEdgeFliesToTheFrontWhenItCanBeShown) {
    WaitingFollowState state;
    EXPECT_EQ(stepWaitingFollow(state, engaging(k_a)), k_a);
    EXPECT_FALSE(state.armed);
    EXPECT_EQ(state.followed, k_a);
}

TEST(StepWaitingFollowTest, ACameraTargetOtherThanTheFollowedClearsFollowedAndGivesNothing) {
    WaitingFollowState state = following(k_a);
    WaitingFollowInputs in = engaging(k_b);
    in.camera_target = k_other;
    EXPECT_EQ(stepWaitingFollow(state, in), std::nullopt);
    EXPECT_EQ(state.followed, std::nullopt);
    EXPECT_FALSE(state.armed) << "armed stays as it was";
}

TEST(StepWaitingFollowTest, ACameraTargetChangeKeepsAnExistingArm) {
    WaitingFollowState state = following(k_a);
    state.armed = true;
    WaitingFollowInputs in = engaging(k_a);
    in.camera_busy = true;
    in.camera_target = k_other;
    EXPECT_EQ(stepWaitingFollow(state, in), std::nullopt);
    EXPECT_EQ(state.followed, std::nullopt);
    EXPECT_TRUE(state.armed);
}

TEST(StepWaitingFollowTest, TheFollowedFighterAwaitedReArms) {
    WaitingFollowState state = following(k_a);
    WaitingFollowInputs in = engaging(k_a);
    in.camera_busy = true;  // keep rule 4 from consuming the arm
    in.camera_target = k_a;
    in.camera_awaiting = true;
    EXPECT_EQ(stepWaitingFollow(state, in), std::nullopt);
    EXPECT_TRUE(state.armed);
    EXPECT_EQ(state.followed, k_a);
}

TEST(StepWaitingFollowTest, EngagesWhenEveryConditionHolds) {
    WaitingFollowState state = following(k_a);
    state.armed = true;
    WaitingFollowInputs in = engaging(k_b);
    in.camera_target = k_a;
    EXPECT_EQ(stepWaitingFollow(state, in), k_b);
    EXPECT_FALSE(state.armed);
    EXPECT_EQ(state.followed, k_b);
}

// Each condition of rule 4 failing alone: nothing flies and the arm is kept.
void expectHeld(WaitingFollowInputs const& in, char const* what) {
    WaitingFollowState state;
    state.was_waiting = true;
    state.armed = true;
    EXPECT_EQ(stepWaitingFollow(state, in), std::nullopt) << what;
    EXPECT_TRUE(state.armed) << what;
}

TEST(StepWaitingFollowTest, EachFailingEngageConditionAloneGivesNothingAndKeepsTheArm) {
    WaitingFollowInputs busy = engaging(k_a);
    busy.camera_busy = true;
    expectHeld(busy, "camera busy");

    for (MatchPhase const phase : {MatchPhase::k_warmup, MatchPhase::k_intermission}) {
        WaitingFollowInputs not_live = engaging(k_a);
        not_live.phase = phase;
        expectHeld(not_live, "phase not live");
    }

    WaitingFollowInputs no_front = engaging(k_a);
    no_front.team_front = std::nullopt;
    expectHeld(no_front, "no front");

    WaitingFollowInputs bodiless_front = engaging(k_a);
    bodiless_front.front_has_body = false;
    expectHeld(bodiless_front, "front without a body");
}

TEST(StepWaitingFollowTest, AFrontEqualToFollowedDoesNotEngageAndKeepsTheArm) {
    WaitingFollowState state = following(k_a);
    state.armed = true;
    WaitingFollowInputs in = engaging(k_a);
    in.camera_target = k_a;
    EXPECT_EQ(stepWaitingFollow(state, in), std::nullopt);
    EXPECT_TRUE(state.armed);
    EXPECT_EQ(state.followed, k_a);
}

TEST(StepWaitingFollowTest, ASecondFrameOnTheFrontGivesNothing) {
    WaitingFollowState state;
    ASSERT_EQ(stepWaitingFollow(state, engaging(k_a)), k_a);
    WaitingFollowInputs in = engaging(k_a);
    in.camera_target = k_a;
    EXPECT_EQ(stepWaitingFollow(state, in), std::nullopt);
    EXPECT_EQ(state.followed, k_a);
}

TEST(StepWaitingFollowTest, TheNextFighterIsFlownToOnlyOnceItHasABody) {
    WaitingFollowState state;
    ASSERT_EQ(stepWaitingFollow(state, engaging(k_a)), k_a);

    WaitingFollowInputs dies = engaging(k_a);  // A died: the camera awaits it
    dies.camera_target = k_a;
    dies.camera_awaiting = true;
    EXPECT_EQ(stepWaitingFollow(state, dies), std::nullopt);

    WaitingFollowInputs b_bodiless = engaging(k_b);
    b_bodiless.camera_target = k_a;
    b_bodiless.camera_awaiting = true;
    b_bodiless.front_has_body = false;
    EXPECT_EQ(stepWaitingFollow(state, b_bodiless), std::nullopt);

    WaitingFollowInputs b_spawned = engaging(k_b);
    b_spawned.camera_target = k_a;
    b_spawned.camera_awaiting = true;
    EXPECT_EQ(stepWaitingFollow(state, b_spawned), k_b);
}

TEST(StepWaitingFollowTest, AFreeFlyingPlayerIsNotPulledBackWhenTheFighterDies) {
    WaitingFollowState state;
    ASSERT_EQ(stepWaitingFollow(state, engaging(k_a)), k_a);

    WaitingFollowInputs free_fly = engaging(k_a);
    free_fly.camera_target = std::nullopt;
    EXPECT_EQ(stepWaitingFollow(state, free_fly), std::nullopt);

    WaitingFollowInputs next = engaging(k_b);  // A died, B is up with a body
    next.camera_target = std::nullopt;
    EXPECT_EQ(stepWaitingFollow(state, next), std::nullopt);
    EXPECT_EQ(stepWaitingFollow(state, next), std::nullopt);
}

TEST(StepWaitingFollowTest, WaitingBeginningAgainReArmsAfterFreeFlying) {
    WaitingFollowState state;
    ASSERT_EQ(stepWaitingFollow(state, engaging(k_a)), k_a);
    WaitingFollowInputs free_fly = engaging(k_a);
    EXPECT_EQ(stepWaitingFollow(state, free_fly), std::nullopt);

    WaitingFollowInputs off = engaging(k_a);
    off.waiting_turn = false;
    EXPECT_EQ(stepWaitingFollow(state, off), std::nullopt);
    EXPECT_EQ(stepWaitingFollow(state, engaging(k_b)), k_b);
}

}  // namespace
}  // namespace unbound::ui
