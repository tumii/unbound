/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/poll_state.hpp"

#include <gtest/gtest.h>

#include <cstdint>

namespace unbound {
namespace {

PollState fullState() {
    PollState s;
    s.vote = VotePoll{.question = "map cave",
                      .yes = 1,
                      .no = 1,
                      .eligible = 3,
                      .needed = 2,
                      .own = PollBallot::k_yes,
                      .idle_remaining_ms = 20'000};
    s.ready = ReadyPoll{.rows = {{1, 2, 1}, {2, 1, 0}}, .own_ready = true, .own_counts = true};
    return s;
}

TEST(SamePollStandingTest, EqualStatesAreTheSame) {
    EXPECT_TRUE(samePollStanding(PollState{}, PollState{}));
    EXPECT_TRUE(samePollStanding(fullState(), fullState()));
}

TEST(SamePollStandingTest, OnlyTheIdleRemainingMsDifferingIsTheSame) {
    PollState b = fullState();
    b.vote->idle_remaining_ms = 0;
    EXPECT_TRUE(samePollStanding(fullState(), b));
    EXPECT_TRUE(samePollStanding(b, fullState()));
}

TEST(SamePollStandingTest, EveryOtherVoteFieldMakesADifference) {
    PollState const a = fullState();
    auto differs = [&](auto mutate) {
        PollState b = a;
        mutate(*b.vote);
        return !samePollStanding(a, b) && !samePollStanding(b, a);
    };
    EXPECT_TRUE(differs([](VotePoll& v) { v.question = "map drop"; }));
    EXPECT_TRUE(differs([](VotePoll& v) { v.yes = 2; }));
    EXPECT_TRUE(differs([](VotePoll& v) { v.no = 0; }));
    EXPECT_TRUE(differs([](VotePoll& v) { v.eligible = 4; }));
    EXPECT_TRUE(differs([](VotePoll& v) { v.needed = 3; }));
    EXPECT_TRUE(differs([](VotePoll& v) { v.own = PollBallot::k_no; }));
    EXPECT_TRUE(differs([](VotePoll& v) { v.own = PollBallot::k_none; }));
}

TEST(SamePollStandingTest, EveryReadyFieldMakesADifference) {
    PollState const a = fullState();
    auto differs = [&](auto mutate) {
        PollState b = a;
        mutate(*b.ready);
        return !samePollStanding(a, b) && !samePollStanding(b, a);
    };
    EXPECT_TRUE(differs([](ReadyPoll& r) { r.rows[0].team_id = 3; }));
    EXPECT_TRUE(differs([](ReadyPoll& r) { r.rows[0].humans = 3; }));
    EXPECT_TRUE(differs([](ReadyPoll& r) { r.rows[1].ready = 1; }));
    EXPECT_TRUE(differs([](ReadyPoll& r) { r.rows.pop_back(); }));
    EXPECT_TRUE(differs([](ReadyPoll& r) { r.own_ready = false; }));
    EXPECT_TRUE(differs([](ReadyPoll& r) { r.own_counts = false; }));
}

TEST(SamePollStandingTest, PresenceMakesADifference) {
    PollState const a = fullState();
    PollState no_vote = a;
    no_vote.vote.reset();
    PollState no_ready = a;
    no_ready.ready.reset();
    for (PollState const& b : {no_vote, no_ready, PollState{}}) {
        EXPECT_FALSE(samePollStanding(a, b));
        EXPECT_FALSE(samePollStanding(b, a));
    }
    EXPECT_FALSE(samePollStanding(no_vote, no_ready));
}

PollState switchState(std::uint32_t remaining_ms = 4'000) {
    PollState s = fullState();
    s.map_switch = MapSwitchPoll{.map = "cave", .mode = "ctf", .remaining_ms = remaining_ms};
    return s;
}

TEST(SamePollStandingTest, EqualStatesWithAMapSwitchAreTheSame) {
    EXPECT_TRUE(samePollStanding(switchState(), switchState()));
    PollState only;
    only.map_switch = MapSwitchPoll{.map = "cave", .mode = "ctf", .remaining_ms = 1};
    EXPECT_TRUE(samePollStanding(only, only));
}

TEST(SamePollStandingTest, OnlyTheMapSwitchRemainingMsDifferingIsTheSame) {
    EXPECT_TRUE(samePollStanding(switchState(4'000), switchState(0)));
    EXPECT_TRUE(samePollStanding(switchState(0), switchState(UINT32_MAX)));
    PollState both = switchState(0);
    both.vote->idle_remaining_ms = 0;
    EXPECT_TRUE(samePollStanding(switchState(4'000), both));
}

TEST(SamePollStandingTest, MapSwitchPresenceMapAndModeMakeADifference) {
    PollState const a = switchState();
    auto differs = [&](PollState const& b) {
        return !samePollStanding(a, b) && !samePollStanding(b, a);
    };
    EXPECT_TRUE(differs(fullState()));
    PollState other_map = a;
    other_map.map_switch->map = "drop";
    EXPECT_TRUE(differs(other_map));
    PollState other_mode = a;
    other_mode.map_switch->mode = "ffa";
    EXPECT_TRUE(differs(other_mode));
    PollState lone;
    lone.map_switch = a.map_switch;
    EXPECT_FALSE(samePollStanding(lone, PollState{}));
    EXPECT_FALSE(samePollStanding(PollState{}, lone));
}

}  // namespace
}  // namespace unbound
