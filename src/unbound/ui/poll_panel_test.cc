/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/poll_panel.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/world/team_palette.hpp"
#include "unbound/game/poll_state.hpp"

namespace unbound::ui {
namespace {

constexpr std::int64_t k_ms_ns = 1'000'000;

PollState voteState(std::uint8_t yes, std::uint8_t no, std::uint8_t eligible, std::uint8_t needed,
                    PollBallot own = PollBallot::k_none, std::uint32_t idle_ms = 21'000) {
    PollState state;
    state.vote = VotePoll{"map drop (ctf)", yes, no, eligible, needed, own, idle_ms};
    return state;
}

PollState readyState(std::vector<ReadyPollRow> rows, bool own_ready, bool own_counts) {
    PollState state;
    state.ready = ReadyPoll{std::move(rows), own_ready, own_counts};
    return state;
}

PollPanelView view(PollState const& state, std::int64_t age_ns = 0, bool reachable = true,
                   std::string_view key = "V") {
    std::optional<PollPanelView> const v = pollPanelView(state, age_ns, reachable, key, "W");
    EXPECT_TRUE(v.has_value());
    return v.value_or(PollPanelView{});
}

TEST(PollPanelViewTest, AnEmptyStateHasNoPanel) {
    EXPECT_FALSE(pollPanelView(PollState{}, 0, true, "V", "W").has_value());
    EXPECT_FALSE(pollPanelView(PollState{}, 0, false, "V", "W").has_value());
}

TEST(PollPanelViewTest, AVoteShowsTitleQuestionAndOneBar) {
    PollPanelView const v = view(voteState(2, 2, 9, 5));
    EXPECT_EQ(v.title, "VOTE");
    EXPECT_EQ(v.question, "map drop (ctf)");
    ASSERT_EQ(v.bars.size(), 1U);
    EXPECT_EQ(v.bars[0], (PollBar{"", 9, 2, 2, 5}));
    EXPECT_EQ(v.counts, "2 yes  2 no  5 open");
}

TEST(PollPanelViewTest, OnlyTheCallersBallotLeavesTheRestOpen) {
    PollPanelView const v = view(voteState(1, 0, 6, 4, PollBallot::k_yes));
    EXPECT_EQ(v.bars[0], (PollBar{"", 6, 1, 0, 4}));
    EXPECT_EQ(v.counts, "1 yes  0 no  5 open");
}

TEST(PollPanelViewTest, AllVotedLeavesNothingOpen) {
    PollPanelView const v = view(voteState(3, 2, 5, 3));
    EXPECT_EQ(v.bars[0], (PollBar{"", 5, 3, 2, 3}));
    EXPECT_EQ(v.counts, "3 yes  2 no  0 open");
}

TEST(PollPanelViewTest, BallotsAboveEligibleAfterALeaverAreClamped) {
    PollPanelView const v = view(voteState(4, 3, 5, 6));
    EXPECT_EQ(v.bars[0], (PollBar{"", 5, 4, 1, 5}));
    EXPECT_EQ(v.counts, "4 yes  1 no  0 open");
    PollPanelView const yes_over = view(voteState(7, 2, 5, 3));
    EXPECT_EQ(yes_over.bars[0], (PollBar{"", 5, 5, 0, 3}));
    EXPECT_EQ(yes_over.counts, "5 yes  0 no  0 open");
}

TEST(PollPanelViewTest, NoEligibleVotersGiveAnEmptyBar) {
    PollPanelView const v = view(voteState(1, 1, 0, 1));
    EXPECT_EQ(v.bars[0], (PollBar{"", 0, 0, 0, 0}));
    EXPECT_EQ(v.counts, "0 yes  0 no  0 open");
}

TEST(PollPanelViewTest, TimeIsTheRemainingWholeSecondsRoundedUp) {
    PollState const state = voteState(1, 0, 4, 3, PollBallot::k_none, 21'000);
    EXPECT_EQ(view(state, 0).time, "21 s");
    EXPECT_EQ(view(state, 999 * k_ms_ns).time, "21 s");
    EXPECT_EQ(view(state, 1'000 * k_ms_ns).time, "20 s");
    EXPECT_EQ(view(state, 1'001 * k_ms_ns).time, "20 s");
    EXPECT_EQ(view(state, 20'999 * k_ms_ns).time, "1 s");
    EXPECT_EQ(view(state, 21'000 * k_ms_ns).time, "0 s");
}

TEST(PollPanelViewTest, TimeBeyondTheRemainingIsZero) {
    PollState const state = voteState(1, 0, 4, 3, PollBallot::k_none, 2'000);
    EXPECT_EQ(view(state, 60'000 * k_ms_ns).time, "0 s");
}

TEST(PollPanelViewTest, OwnShowsTheViewersBallot) {
    EXPECT_EQ(view(voteState(1, 0, 4, 3, PollBallot::k_yes)).own, "you: yes");
    EXPECT_EQ(view(voteState(0, 1, 4, 3, PollBallot::k_no)).own, "you: no");
    EXPECT_EQ(view(voteState(1, 0, 4, 3, PollBallot::k_none)).own, "");
}

TEST(PollPanelViewTest, TheVoteHintNamesTheKeyOrTheChatCommands) {
    PollState const state = voteState(1, 0, 4, 3);
    EXPECT_EQ(view(state, 0, true, "Mouse 4").hint, "Mouse 4 Y yes   Mouse 4 N no");
    EXPECT_EQ(view(state, 0, true, "V").hint, "V Y yes   V N no");
    EXPECT_EQ(view(state, 0, false, "Mouse 4").hint, "/y yes   /n no");
}

TEST(PollPanelViewTest, AnEmptyMenuKeyNameGivesTheChatCommandHints) {
    EXPECT_EQ(view(voteState(1, 0, 4, 3), 0, true, "").hint, "/y yes   /n no");
    std::vector<ReadyPollRow> const rows{{1, 2, 1}};
    EXPECT_EQ(view(readyState(rows, false, true), 0, true, "").hint, "/ready");
    EXPECT_EQ(view(readyState(rows, true, true), 0, true, "").hint, "/ready");
    EXPECT_EQ(view(readyState(rows, true, false), 0, true, "").hint, "");
}

TEST(PollPanelViewTest, OneReadyRowGivesOneLabelledBar) {
    PollPanelView const v = view(readyState({{1, 3, 1}}, false, true));
    EXPECT_EQ(v.title, "READY");
    EXPECT_TRUE(v.question.empty());
    EXPECT_TRUE(v.counts.empty());
    EXPECT_TRUE(v.time.empty());
    ASSERT_EQ(v.bars.size(), 1U);
    EXPECT_EQ(v.bars[0], (PollBar{teamDisplayName(1), 3, 1, 0, 3 / 2 + 1}));
}

TEST(PollPanelViewTest, SeveralReadyRowsKeepTheirOrderAndMarkTheStrictMajority) {
    std::vector<ReadyPollRow> const rows{{1, 3, 1}, {2, 2, 2}, {3, 4, 0}, {4, 5, 3}};
    PollPanelView const v = view(readyState(rows, false, true));
    ASSERT_EQ(v.bars.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        EXPECT_EQ(v.bars[i].label, teamDisplayName(rows[i].team_id)) << i;
        EXPECT_EQ(v.bars[i].cells, rows[i].humans) << i;
        EXPECT_EQ(v.bars[i].left, rows[i].ready) << i;
        EXPECT_EQ(v.bars[i].right, 0) << i;
        EXPECT_EQ(v.bars[i].marker, rows[i].humans / 2 + 1) << i;
    }
}

TEST(PollPanelViewTest, ReadyClampsTheFillAndTheMarkerToTheHumans) {
    PollPanelView const v = view(readyState({{1, 1, 3}, {2, 0, 0}}, false, true));
    ASSERT_EQ(v.bars.size(), 2U);
    EXPECT_EQ(v.bars[0], (PollBar{teamDisplayName(1), 1, 1, 0, 1}));
    EXPECT_EQ(v.bars[1], (PollBar{teamDisplayName(2), 0, 0, 0, 0}));
}

TEST(PollPanelViewTest, ReadyOwnAndHintByOwnCountsAndOwnReady) {
    std::vector<ReadyPollRow> const rows{{1, 2, 1}};
    PollPanelView const not_ready = view(readyState(rows, false, true), 0, true, "Mouse 4");
    EXPECT_EQ(not_ready.own, "you: not ready");
    EXPECT_EQ(not_ready.hint, "Mouse 4 W ready");
    PollPanelView const ready = view(readyState(rows, true, true), 0, true, "Mouse 4");
    EXPECT_EQ(ready.own, "you: ready");
    EXPECT_EQ(ready.hint, "Mouse 4 W unready");
    for (bool const own_ready : {false, true}) {
        PollPanelView const outside = view(readyState(rows, own_ready, false), 0, true, "V");
        EXPECT_EQ(outside.own, "") << own_ready;
        EXPECT_EQ(outside.hint, "") << own_ready;
    }
}

TEST(PollPanelViewTest, ReadyHintIsTheChatCommandWhenTheMenuCannotOpen) {
    std::vector<ReadyPollRow> const rows{{1, 2, 1}};
    EXPECT_EQ(view(readyState(rows, false, true), 0, false, "V").hint, "/ready");
    EXPECT_EQ(view(readyState(rows, true, true), 0, false, "V").hint, "/ready");
    EXPECT_EQ(view(readyState(rows, true, false), 0, false, "V").hint, "");
}

TEST(PollPanelViewTest, ReadyHintNamesTheReadyKeyVerbatim) {
    std::vector<ReadyPollRow> const rows{{1, 2, 1}};
    for (std::string_view const ready_key : {"K", "Mouse 5"}) {
        std::string const k{ready_key};
        EXPECT_EQ(pollPanelView(readyState(rows, false, true), 0, true, "V", ready_key)->hint,
                  "V " + k + " ready");
        EXPECT_EQ(pollPanelView(readyState(rows, true, true), 0, true, "V", ready_key)->hint,
                  "V " + k + " unready");
        EXPECT_EQ(pollPanelView(readyState(rows, true, true), 0, false, "V", ready_key)->hint,
                  "/ready");
    }
}

TEST(PollPanelViewTest, TheVoteHintIgnoresTheReadyKey) {
    PollState const state = voteState(2, 2, 9, 5);
    for (bool const reachable : {false, true}) {
        EXPECT_EQ(pollPanelView(state, 0, reachable, "V", "W"),
                  pollPanelView(state, 0, reachable, "V", "K"))
            << reachable;
    }
}

TEST(PollPanelViewTest, AVoteWinsOverAReadyStanding) {
    PollState state = voteState(2, 2, 9, 5);
    state.ready = ReadyPoll{{{1, 3, 1}}, true, true};
    PollPanelView const v = view(state);
    EXPECT_EQ(v, view(voteState(2, 2, 9, 5)));
}

PollState switchState(std::uint32_t remaining_ms) {
    PollState state;
    state.map_switch = MapSwitchPoll{"cave", "ctf", remaining_ms};
    return state;
}

TEST(PollPanelViewTest, AMapSwitchShowsTheMapChangePanel) {
    PollPanelView const v = view(switchState(5'000), 0, true, "V");
    EXPECT_EQ(v.title, "MAP CHANGE");
    EXPECT_EQ(v.question, "switching map to cave (ctf)");
    EXPECT_TRUE(v.bars.empty());
    EXPECT_TRUE(v.counts.empty());
    EXPECT_TRUE(v.own.empty());
    EXPECT_TRUE(v.hint.empty());
    EXPECT_EQ(view(switchState(5'000), 0, false, "Mouse 4"), v);
}

TEST(PollPanelViewTest, MapSwitchTimeIsTheRemainingWholeSecondsRoundedUp) {
    PollState const state = switchState(5'000);
    EXPECT_EQ(view(state, 0).time, "5 s");
    EXPECT_EQ(view(state, 999 * k_ms_ns).time, "5 s");
    EXPECT_EQ(view(state, 1'000 * k_ms_ns).time, "4 s");
    EXPECT_EQ(view(state, 1'001 * k_ms_ns).time, "4 s");
    EXPECT_EQ(view(state, 4'999 * k_ms_ns).time, "1 s");
    EXPECT_EQ(view(state, 5'000 * k_ms_ns).time, "0 s");
    EXPECT_EQ(view(switchState(4'001), 0).time, "5 s");
}

TEST(PollPanelViewTest, MapSwitchTimeBeyondTheRemainingIsZero) {
    EXPECT_EQ(view(switchState(2'000), 60'000 * k_ms_ns).time, "0 s");
    EXPECT_EQ(view(switchState(0), 0).time, "0 s");
}

TEST(PollPanelViewTest, AMapSwitchWinsOverAVoteAndAReadyStanding) {
    PollPanelView const alone = view(switchState(3'000));
    PollState with_vote = voteState(2, 2, 9, 5);
    with_vote.map_switch = switchState(3'000).map_switch;
    EXPECT_EQ(view(with_vote), alone);
    PollState with_ready = readyState({{1, 3, 1}}, true, true);
    with_ready.map_switch = switchState(3'000).map_switch;
    EXPECT_EQ(view(with_ready), alone);
    with_vote.ready = with_ready.ready;
    EXPECT_EQ(view(with_vote), alone);
}

}  // namespace
}  // namespace unbound::ui
