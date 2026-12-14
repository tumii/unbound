/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/voice_timers.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_rules.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_s = 1'000'000'000;
constexpr std::int64_t k_step_ns = static_cast<std::int64_t>(k_voice_time_step_s) * k_s;

VoiceCall route(std::uint8_t step, VoiceDirection to = VoiceDirection::k_front,
                VoiceDirection from = VoiceDirection::k_back) {
    return VoiceCall{
        VoiceLineId::k_grab_route, VoiceAudience::k_team, VoicePlacement::k_radio, to, from, step};
}

VoiceCall exitCall(std::uint8_t step, VoiceDirection dir = VoiceDirection::k_west) {
    return VoiceCall{VoiceLineId::k_grab_exit, VoiceAudience::k_team,
                     VoicePlacement::k_radio,  dir,
                     VoiceDirection::k_none,   step};
}

VoiceCall grabTime(std::uint8_t step) {
    return VoiceCall{VoiceLineId::k_grab_time, VoiceAudience::k_team,  VoicePlacement::k_radio,
                     VoiceDirection::k_none,   VoiceDirection::k_none, step};
}

VoiceCall capper(std::uint8_t step) {
    return VoiceCall{VoiceLineId::k_capper_incoming, VoiceAudience::k_team,
                     VoicePlacement::k_radio,        VoiceDirection::k_none,
                     VoiceDirection::k_none,         step};
}

ChatLineTag tag(std::uint64_t from, std::int64_t at_ns, std::optional<VoiceCall> call) {
    ChatLineTag t;
    t.from_agent = from;
    t.scope = ChatScope::k_team;
    t.text = "line";
    t.received_at_ns = at_ns;
    t.voice_call = call;
    return t;
}

VoiceTimerState folded(std::vector<ChatLineTag> const& chat) {
    VoiceTimerState state;
    foldVoiceTimers(&state, chat);
    return state;
}

std::vector<std::uint64_t> speakers(std::vector<VoiceTimer> const& timers) {
    std::vector<std::uint64_t> out;
    for (VoiceTimer const& t : timers) out.push_back(t.speaker);
    return out;
}

std::string nameOf(std::uint64_t id) { return "agent" + std::to_string(id); }

VoiceTimerMark markOf(std::uint64_t) { return {}; }

TEST(VoiceTimerSideTest, TimedLinesGiveTheirSidesEveryOtherLineNone) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(VoiceLineId::k_count); ++i) {
        auto const line = static_cast<VoiceLineId>(i);
        std::optional<VoiceTimerSide> expected;
        if (line == VoiceLineId::k_grab_route || line == VoiceLineId::k_grab_exit ||
            line == VoiceLineId::k_grab_time) {
            expected = VoiceTimerSide::k_offense;
        } else if (line == VoiceLineId::k_capper_incoming) {
            expected = VoiceTimerSide::k_defense;
        }
        EXPECT_EQ(voiceTimerSide(line), expected) << i;
    }
}

TEST(FoldVoiceTimersTest, ATimedGrabRouteAdmitsOneOffenseTimerEndingAfterItsSteps) {
    VoiceTimerState const state = folded({tag(7, 100 * k_s, route(4))});
    ASSERT_EQ(state.offense.size(), 1u);
    EXPECT_TRUE(state.defense.empty());
    EXPECT_EQ(state.offense[0].speaker, 7u);
    EXPECT_EQ(state.offense[0].call, route(4));
    EXPECT_EQ(state.offense[0].start_ns, 100 * k_s);
    EXPECT_EQ(state.offense[0].end_ns, 100 * k_s + 4 * k_step_ns);
}

TEST(FoldVoiceTimersTest, ATimedGrabExitAdmitsAnOffenseTimer) {
    VoiceTimerState const state = folded({tag(7, k_s, exitCall(2))});
    ASSERT_EQ(state.offense.size(), 1u);
    EXPECT_TRUE(state.defense.empty());
}

TEST(FoldVoiceTimersTest, ATimedGrabTimeAdmitsAnOffenseTimerOfItsSeconds) {
    VoiceTimerState const state = folded({tag(4, 50 * k_s, grabTime(2))});
    ASSERT_EQ(state.offense.size(), 1u);
    EXPECT_TRUE(state.defense.empty());
    EXPECT_EQ(state.offense[0].speaker, 4u);
    EXPECT_EQ(state.offense[0].end_ns - state.offense[0].start_ns,
              *voiceGrabCallSeconds(grabTime(2)) * k_s);
    EXPECT_EQ(state.offense[0].end_ns - state.offense[0].start_ns, 2 * k_step_ns);
}

TEST(FoldVoiceTimersTest, AnUntimedGrabTimeAdmitsNothing) {
    VoiceTimerState const state = folded({tag(4, 50 * k_s, grabTime(0))});
    EXPECT_TRUE(state.offense.empty());
    EXPECT_TRUE(state.defense.empty());
}

TEST(FoldVoiceTimersTest, ACapperIncomingAdmitsADefenseTimer) {
    VoiceTimerState const state = folded({tag(3, k_s, capper(2))});
    ASSERT_EQ(state.defense.size(), 1u);
    EXPECT_TRUE(state.offense.empty());
    EXPECT_EQ(state.defense[0].end_ns, k_s + 2 * k_step_ns);
}

TEST(FoldVoiceTimersTest, UntimedUnsidedMissingOrMalformedCallsAdmitNothing) {
    VoiceCall malformed = capper(3);
    malformed.direction = VoiceDirection::k_front;  // a k_time line takes no direction
    VoiceCall const untimed_line{VoiceLineId::k_attack_via, VoiceAudience::k_team,
                                 VoicePlacement::k_radio, VoiceDirection::k_left};
    VoiceTimerState const state = folded({
        tag(1, k_s, route(0)),
        tag(2, 2 * k_s, capper(0)),
        tag(3, 3 * k_s, untimed_line),
        tag(4, 4 * k_s, std::nullopt),
        tag(5, 5 * k_s, malformed),
    });
    EXPECT_TRUE(state.offense.empty());
    EXPECT_TRUE(state.defense.empty());
}

TEST(FoldVoiceTimersTest, AnEmptyChatChangesNothing) {
    VoiceTimerState state = folded({tag(7, k_s, route(4))});
    VoiceTimerState const before = state;
    foldVoiceTimers(&state, {});
    EXPECT_EQ(state, before);
}

TEST(FoldVoiceTimersTest, TheSameSpeakerReplacesTheirOwnTimer) {
    VoiceTimerState const state = folded({tag(1, k_s, route(9)), tag(1, 2 * k_s, route(2))});
    ASSERT_EQ(state.offense.size(), 1u);
    EXPECT_EQ(state.offense[0].end_ns, 2 * k_s + 2 * k_step_ns);
}

TEST(FoldVoiceTimersTest, AThirdSpeakerPushesOutTheEarliestStarted) {
    VoiceTimerState const state =
        folded({tag(1, k_s, route(9)), tag(2, 2 * k_s, route(9)), tag(3, 3 * k_s, route(9))});
    ASSERT_EQ(state.offense.size(), k_voice_timer_rows);
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{2, 3}));
}

TEST(FoldVoiceTimersTest, AnEndedTimerLeavesBeforeARunningOne) {
    // B's blink and fade end at 1 s + one step + blink + fade, when C arrives; A still runs.
    std::int64_t const c_at = k_s + k_step_ns + k_voice_timer_blink_ns + k_voice_timer_fade_ns;
    VoiceTimerState const state =
        folded({tag(1, 0, route(9)), tag(2, k_s, route(1)), tag(3, c_at, route(9))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{1, 3}));
}

TEST(FoldVoiceTimersTest, OnAStartTieTheEarlierAdmittedLeaves) {
    VoiceTimerState const state =
        folded({tag(1, k_s, route(9)), tag(2, k_s, route(9)), tag(3, 2 * k_s, route(9))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{2, 3}));
}

TEST(FoldVoiceTimersTest, SidesAreIndependent) {
    VoiceTimerState const state = folded({
        tag(1, k_s, route(9)),
        tag(2, 2 * k_s, capper(9)),
        tag(3, 3 * k_s, exitCall(9)),
        tag(4, 4 * k_s, capper(9)),
    });
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{1, 3}));
    EXPECT_EQ(speakers(state.defense), (std::vector<std::uint64_t>{2, 4}));
}

TEST(FoldVoiceTimersTest, FoldingAGrownRingEqualsFoldingItAtOnce) {
    std::vector<ChatLineTag> ring{tag(1, k_s, route(9)), tag(2, 2 * k_s, route(9))};
    VoiceTimerState state = folded(ring);
    ring.push_back(tag(3, 3 * k_s, route(9)));
    foldVoiceTimers(&state, ring);
    EXPECT_EQ(state, folded(ring));
}

TEST(FoldVoiceTimersTest, FoldingTheSameRingTwiceEqualsOnce) {
    std::vector<ChatLineTag> const ring{tag(1, k_s, route(9)), tag(2, 2 * k_s, capper(3)),
                                        tag(1, 3 * k_s, route(2))};
    VoiceTimerState state = folded(ring);
    foldVoiceTimers(&state, ring);
    EXPECT_EQ(state, folded(ring));
}

TEST(FoldVoiceTimersTest, ASameStampTagAppendedInALaterFoldIsAdmittedOnce) {
    std::vector<ChatLineTag> ring{tag(1, k_s, route(9))};
    VoiceTimerState state = folded(ring);
    ring.push_back(tag(2, k_s, route(9)));
    foldVoiceTimers(&state, ring);
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{1, 2}));
    foldVoiceTimers(&state, ring);
    EXPECT_EQ(state, folded(ring));
}

TEST(FoldVoiceTimersTest, TagsTrimmedOffTheFrontDoNotMatter) {
    ChatLineTag const a = tag(1, k_s, route(9));
    ChatLineTag const b = tag(2, 2 * k_s, capper(9));
    ChatLineTag const c = tag(3, 3 * k_s, route(9));
    VoiceTimerState state = folded({a, b});
    foldVoiceTimers(&state, {b, c});
    EXPECT_EQ(state, folded({a, b, c}));
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{1, 3}));
}

TEST(FoldVoiceTimersTest, ARingOlderThanTheLastFoldedResetsAndFoldsFromScratch) {
    VoiceTimerState state = folded({tag(1, 1000 * k_s, route(9)), tag(2, 1001 * k_s, capper(9))});
    std::vector<ChatLineTag> const fresh{tag(5, k_s, route(3))};
    foldVoiceTimers(&state, fresh);
    EXPECT_EQ(state, folded(fresh));
}

TEST(VoiceTimerRowsTest, RowsAreSortedBySoonestEnd) {
    VoiceTimerState const state = folded({tag(1, k_s, route(9)), tag(2, 2 * k_s, route(2))});
    auto const rows = voiceTimerRows(state, VoiceTimerSide::k_offense, 3 * k_s, nameOf, markOf);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].speaker, 2u);
    EXPECT_EQ(rows[1].speaker, 1u);
}

TEST(VoiceTimerRowsTest, OnAnEndTieAdmissionOrderHolds) {
    VoiceTimerState const state = folded({tag(4, k_s, route(3)), tag(2, k_s, route(3))});
    auto const rows = voiceTimerRows(state, VoiceTimerSide::k_offense, k_s, nameOf, markOf);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].speaker, 4u);
    EXPECT_EQ(rows[1].speaker, 2u);
}

TEST(VoiceTimerRowsTest, WhatNamesTheRouteExitOrIncoming) {
    VoiceTimerState const state = folded({
        tag(1, k_s, route(9, VoiceDirection::k_front, VoiceDirection::k_back)),
        tag(2, k_s, exitCall(9, VoiceDirection::k_west)),
        tag(3, k_s, capper(9)),
    });
    auto const offense = voiceTimerRows(state, VoiceTimerSide::k_offense, k_s, nameOf, markOf);
    ASSERT_EQ(offense.size(), 2u);
    EXPECT_EQ(offense[0].what, std::string(voiceDirectionWord(VoiceDirection::k_back)) + " to " +
                                   std::string(voiceDirectionWord(VoiceDirection::k_front)));
    EXPECT_EQ(offense[0].what, "back to front");
    EXPECT_EQ(offense[1].what, "exit " + std::string(voiceDirectionWord(VoiceDirection::k_west)));
    auto const defense = voiceTimerRows(state, VoiceTimerSide::k_defense, k_s, nameOf, markOf);
    ASSERT_EQ(defense.size(), 1u);
    EXPECT_EQ(defense[0].what, "incoming");
}

TEST(VoiceTimerRowsTest, WhatIsGrabForAGrabTime) {
    VoiceTimerState const state = folded({tag(1, k_s, grabTime(3))});
    auto const offense = voiceTimerRows(state, VoiceTimerSide::k_offense, k_s, nameOf, markOf);
    ASSERT_EQ(offense.size(), 1u);
    EXPECT_EQ(offense[0].what, "grab");
    EXPECT_TRUE(voiceTimerRows(state, VoiceTimerSide::k_defense, k_s, nameOf, markOf).empty());
}

TEST(VoiceTimerRowsTest, TheNameComesFromNameOf) {
    VoiceTimerState const state = folded({tag(7, k_s, route(2))});
    auto const rows = voiceTimerRows(state, VoiceTimerSide::k_offense, k_s, nameOf, markOf);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].speaker_name, nameOf(7));
}

class VoiceTimerRowsTimeTest : public ::testing::Test {
   protected:
    VoiceTimerState m_state = folded({tag(7, k_s, route(2))});
    std::int64_t m_end = k_s + 2 * k_step_ns;

    std::vector<HudVoiceTimer> at(std::int64_t now) const {
        return voiceTimerRows(m_state, VoiceTimerSide::k_offense, now, nameOf, markOf);
    }
};

TEST_F(VoiceTimerRowsTimeTest, JustBeforeTheEndItCountsAtFullAlpha) {
    auto const rows = at(m_end - 1);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].remaining_ns, 1);
    EXPECT_EQ(rows[0].alpha, 1.0f);
}

TEST_F(VoiceTimerRowsTimeTest, AtTheEndRemainingIsZeroAndAlphaStillFull) {
    auto const rows = at(m_end);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].remaining_ns, 0);
    EXPECT_FLOAT_EQ(rows[0].alpha, 1.0f);
}

TEST_F(VoiceTimerRowsTimeTest, MidFadeAlphaIsBetweenZeroAndOne) {
    std::int64_t const fade_start = m_end + k_voice_timer_blink_ns;
    auto const rows = at(fade_start + k_voice_timer_fade_ns / 2);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].remaining_ns, -(k_voice_timer_blink_ns + k_voice_timer_fade_ns / 2));
    EXPECT_GT(rows[0].alpha, 0.0f);
    EXPECT_LT(rows[0].alpha, 1.0f);
}

TEST_F(VoiceTimerRowsTimeTest, TheRowLastsUntilTheFadeEnds) {
    std::int64_t const gone = m_end + k_voice_timer_blink_ns + k_voice_timer_fade_ns;
    EXPECT_EQ(at(gone - 1).size(), 1u);
    EXPECT_TRUE(at(gone).empty());
}

TEST_F(VoiceTimerRowsTimeTest, AlphaFallsThroughTheFade) {
    std::int64_t const fade_start = m_end + k_voice_timer_blink_ns;
    float const early = at(fade_start + k_voice_timer_fade_ns / 4)[0].alpha;
    float const late = at(fade_start + 3 * k_voice_timer_fade_ns / 4)[0].alpha;
    EXPECT_GT(early, late);
}

}  // namespace
}  // namespace unbound::shell
