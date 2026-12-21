/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/voice_timers.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/render/hud.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/spectator_row.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_rules.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"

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

// -- phases: one k_grab_time timer at E, sampled at the documented boundaries ----

class VoiceTimerPhaseTest : public ::testing::Test {
   protected:
    std::int64_t m_start = 100 * k_s;
    VoiceTimerState m_state = folded({tag(7, m_start, grabTime(4))});
    std::int64_t m_end = m_state.offense.at(0).end_ns;

    HudVoiceTimer at(std::int64_t now) const {
        auto const rows = voiceTimerRows(m_state, VoiceTimerSide::k_offense, now, nameOf, markOf);
        EXPECT_EQ(rows.size(), 1u) << now;
        return rows.empty() ? HudVoiceTimer{} : rows[0];
    }
};

TEST_F(VoiceTimerPhaseTest, TheTimerEndsItsCallSecondsAfterItsStart) {
    EXPECT_EQ(m_end, m_start + *voiceGrabCallSeconds(grabTime(4)) * k_s);
}

TEST_F(VoiceTimerPhaseTest, BeforeTheBrightWindowTheRowIsPlainAndFull) {
    HudVoiceTimer const row = at(m_end - k_voice_timer_bright_ns - 1);
    EXPECT_FALSE(row.bright);
    EXPECT_FALSE(row.blink_off);
    EXPECT_EQ(row.alpha, 1.0f);
}

TEST_F(VoiceTimerPhaseTest, BrightStartsExactlyAtTheBrightWindow) {
    EXPECT_TRUE(at(m_end - k_voice_timer_bright_ns).bright);
}

TEST_F(VoiceTimerPhaseTest, BrightHoldsThroughBlinkAndFade) {
    EXPECT_TRUE(at(m_end + k_voice_timer_blink_ns - 1).bright);
    EXPECT_TRUE(at(m_end + k_voice_timer_blink_ns + k_voice_timer_fade_ns / 2).bright);
}

TEST_F(VoiceTimerPhaseTest, BlinkWindowOpensOnAnOnHalf) {
    std::int64_t const open = m_end - k_voice_timer_blink_ns;
    EXPECT_FALSE(at(open - 1).blink_off);
    EXPECT_FALSE(at(open).blink_off);
    EXPECT_FALSE(at(open + k_voice_timer_blink_half_ns - 1).blink_off);
    EXPECT_TRUE(at(open + k_voice_timer_blink_half_ns).blink_off);
    EXPECT_FALSE(at(open + 2 * k_voice_timer_blink_half_ns).blink_off);
}

TEST_F(VoiceTimerPhaseTest, AtTheZeroTheRowIsOnBrightAndFull) {
    HudVoiceTimer const row = at(m_end);
    EXPECT_FALSE(row.blink_off);
    EXPECT_EQ(row.remaining_ns, 0);
    EXPECT_TRUE(row.bright);
    EXPECT_EQ(row.alpha, 1.0f);
}

TEST_F(VoiceTimerPhaseTest, TheLastBlinkHalfIsOffAndTheWindowClosesOn) {
    HudVoiceTimer const last = at(m_end + k_voice_timer_blink_ns - 1);
    EXPECT_TRUE(last.blink_off);
    EXPECT_EQ(last.alpha, 1.0f);
    HudVoiceTimer const closed = at(m_end + k_voice_timer_blink_ns);
    EXPECT_FALSE(closed.blink_off);
    EXPECT_EQ(closed.alpha, 1.0f);
}

TEST_F(VoiceTimerPhaseTest, HalfwayThroughTheFadeAlphaIsHalf) {
    EXPECT_NEAR(at(m_end + k_voice_timer_blink_ns + k_voice_timer_fade_ns / 2).alpha, 0.5f, 1e-6);
}

TEST_F(VoiceTimerPhaseTest, TheLastNanosecondIsAFaintRowAndThenNoRow) {
    std::int64_t const gone = m_end + k_voice_timer_blink_ns + k_voice_timer_fade_ns;
    HudVoiceTimer const row = at(gone - 1);
    EXPECT_GT(row.alpha, 0.0f);
    EXPECT_LT(row.alpha, 0.001f);
    EXPECT_TRUE(voiceTimerRows(m_state, VoiceTimerSide::k_offense, gone, nameOf, markOf).empty());
}

TEST_F(VoiceTimerPhaseTest, OutsideTheBlinkWindowNoHalfIsOff) {
    for (std::int64_t now = m_start; now < m_end - k_voice_timer_blink_ns;
         now += k_voice_timer_blink_half_ns) {
        EXPECT_FALSE(at(now).blink_off) << now;
    }
    for (std::int64_t now = m_end + k_voice_timer_blink_ns;
         now < m_end + k_voice_timer_blink_ns + k_voice_timer_fade_ns;
         now += k_voice_timer_blink_half_ns) {
        EXPECT_FALSE(at(now).blink_off) << now;
    }
}

TEST_F(VoiceTimerPhaseTest, DefenseRowsFollowTheSamePhases) {
    VoiceTimerState const state = folded({tag(3, m_start, capper(2))});
    std::int64_t const end = state.defense.at(0).end_ns;
    auto row = [&](std::int64_t now) {
        return voiceTimerRows(state, VoiceTimerSide::k_defense, now, nameOf, markOf).at(0);
    };
    EXPECT_FALSE(row(end - k_voice_timer_bright_ns - 1).bright);
    EXPECT_TRUE(row(end - k_voice_timer_bright_ns).bright);
    EXPECT_TRUE(row(end - k_voice_timer_blink_ns + k_voice_timer_blink_half_ns).blink_off);
    EXPECT_FALSE(row(end).blink_off);
    EXPECT_TRUE(voiceTimerRows(state, VoiceTimerSide::k_defense,
                               end + k_voice_timer_blink_ns + k_voice_timer_fade_ns, nameOf, markOf)
                    .empty());
}

// -- marks --------------------------------------------------------------------------

TEST(VoiceTimerRowsMarkTest, OffenseRowsCarryMarkOfsStatusAndTeam) {
    VoiceTimerState const state = folded({tag(1, k_s, route(9)), tag(2, k_s, route(9))});
    auto const mark = [](std::uint64_t id) {
        return id == 1 ? VoiceTimerMark{render::SpectatorStatus::k_flag, 3}
                       : VoiceTimerMark{render::SpectatorStatus::k_dead, 0};
    };
    auto const rows = voiceTimerRows(state, VoiceTimerSide::k_offense, k_s, nameOf, mark);
    ASSERT_EQ(rows.size(), 2u);
    for (HudVoiceTimer const& row : rows) {
        VoiceTimerMark const expected = mark(row.speaker);
        EXPECT_EQ(row.mark, expected.status) << row.speaker;
        EXPECT_EQ(row.flag_team, expected.flag_team) << row.speaker;
    }
}

TEST(VoiceTimerRowsMarkTest, MarkOfIsCalledOncePerOffenseRowAndNeverForDefense) {
    VoiceTimerState const state = folded({tag(1, k_s, route(9)), tag(2, k_s, exitCall(9)),
                                          tag(3, k_s, capper(9)), tag(4, k_s, capper(9))});
    std::vector<std::uint64_t> asked;
    auto const counting = [&asked](std::uint64_t id) {
        asked.push_back(id);
        return VoiceTimerMark{render::SpectatorStatus::k_flag, 2};
    };
    auto const offense = voiceTimerRows(state, VoiceTimerSide::k_offense, k_s, nameOf, counting);
    ASSERT_EQ(offense.size(), 2u);
    EXPECT_EQ(asked.size(), 2u);
    EXPECT_EQ(std::count(asked.begin(), asked.end(), 1u), 1);
    EXPECT_EQ(std::count(asked.begin(), asked.end(), 2u), 1);
    asked.clear();
    auto const defense = voiceTimerRows(state, VoiceTimerSide::k_defense, k_s, nameOf, counting);
    ASSERT_EQ(defense.size(), 2u);
    EXPECT_TRUE(asked.empty());
    for (HudVoiceTimer const& row : defense) {
        EXPECT_EQ(row.mark, render::SpectatorStatus::k_none);
        EXPECT_EQ(row.flag_team, 0u);
    }
}

FlagState flagOf(std::uint8_t team, FlagPhase phase, std::uint64_t holder) {
    FlagState f;
    f.spawn.team_id = team;
    f.live.phase = phase;
    f.live.holder = holder;
    return f;
}

TEST(VoiceTimerMarkTest, NoBodyAndNoFlagsIsDead) {
    EXPECT_EQ(voiceTimerMark(false, {}, 7), (VoiceTimerMark{render::SpectatorStatus::k_dead, 0}));
}

TEST(VoiceTimerMarkTest, DeadWinsOverCarrying) {
    std::vector<FlagState> const flags{flagOf(2, FlagPhase::k_carried, 7)};
    EXPECT_EQ(voiceTimerMark(false, flags, 7),
              (VoiceTimerMark{render::SpectatorStatus::k_dead, 0}));
}

TEST(VoiceTimerMarkTest, ABodyAndNoFlagsIsNone) {
    EXPECT_EQ(voiceTimerMark(true, {}, 7), VoiceTimerMark{});
}

TEST(VoiceTimerMarkTest, AFlagCarriedByAnotherIdIsNone) {
    std::vector<FlagState> const flags{flagOf(2, FlagPhase::k_carried, 8)};
    EXPECT_EQ(voiceTimerMark(true, flags, 7), VoiceTimerMark{});
}

TEST(VoiceTimerMarkTest, AFlagNotCarriedNeverMarksWhateverItsHolder) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_flying, FlagPhase::k_dropped}) {
        std::vector<FlagState> const flags{flagOf(2, phase, 7)};
        EXPECT_EQ(voiceTimerMark(true, flags, 7), VoiceTimerMark{}) << static_cast<int>(phase);
    }
}

TEST(VoiceTimerMarkTest, TheCarriedFlagHeldByTheSpeakerGivesItsTeam) {
    std::vector<FlagState> const flags{flagOf(1, FlagPhase::k_carried, 8),
                                       flagOf(3, FlagPhase::k_carried, 7)};
    EXPECT_EQ(voiceTimerMark(true, flags, 7), (VoiceTimerMark{render::SpectatorStatus::k_flag, 3}));
}

TEST(VoiceTimerMarkTest, TheFirstCarriedFlagInOrderWins) {
    std::vector<FlagState> const flags{flagOf(2, FlagPhase::k_carried, 7),
                                       flagOf(3, FlagPhase::k_carried, 7)};
    EXPECT_EQ(voiceTimerMark(true, flags, 7), (VoiceTimerMark{render::SpectatorStatus::k_flag, 2}));
}

TEST(VoiceTimerMarkTest, HolderZeroIsAValidSpeaker) {
    std::vector<FlagState> const flags{flagOf(2, FlagPhase::k_carried, 0)};
    EXPECT_EQ(voiceTimerMark(true, flags, 0), (VoiceTimerMark{render::SpectatorStatus::k_flag, 2}));
}

// -- fold rule (1) at end + blink + fade -----------------------------------------------

TEST(FoldVoiceTimersTest, ARowStillFadingIsNotDroppedByAnotherSpeaker) {
    std::int64_t const a_end = k_s + 2 * k_step_ns;
    std::int64_t const b_at = a_end + k_voice_timer_blink_ns + k_voice_timer_fade_ns - 1;
    VoiceTimerState const state = folded({tag(1, k_s, route(2)), tag(2, b_at, route(9))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{1, 2}));
    EXPECT_EQ(voiceTimerRows(state, VoiceTimerSide::k_offense, b_at, nameOf, markOf).size(), 2u);
}

TEST(FoldVoiceTimersTest, ARowPastItsFadeLeavesOnTheNextAdmission) {
    std::int64_t const a_end = k_s + 2 * k_step_ns;
    std::int64_t const b_at = a_end + k_voice_timer_blink_ns + k_voice_timer_fade_ns;
    VoiceTimerState const state = folded({tag(1, k_s, route(2)), tag(2, b_at, route(9))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{2}));
}

// -- teams ----------------------------------------------------------------------------

// Speaker 11 is team 1's first player, 21 team 2's.
std::uint8_t teamOf(std::uint64_t id) { return static_cast<std::uint8_t>(id / 10); }

VoiceTimerState foldedByTeam(std::vector<ChatLineTag> const& chat) {
    VoiceTimerState state;
    foldVoiceTimers(&state, chat, teamOf);
    return state;
}

std::vector<std::uint8_t> teams(std::vector<VoiceTimer> const& timers) {
    std::vector<std::uint8_t> out;
    for (VoiceTimer const& t : timers) out.push_back(t.team);
    return out;
}

std::vector<std::uint64_t> rowSpeakers(std::vector<HudVoiceTimer> const& rows) {
    std::vector<std::uint64_t> out;
    for (HudVoiceTimer const& row : rows) out.push_back(row.speaker);
    return out;
}

TEST(FoldVoiceTimersTeamTest, WithoutTeamOfEveryTimerIsTeamZeroAndSharesOneLimit) {
    VoiceTimerState const state = folded({tag(11, k_s, route(9)), tag(21, 2 * k_s, route(9)),
                                          tag(12, 3 * k_s, route(9)), tag(22, 4 * k_s, capper(9))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{21, 12}));
    EXPECT_EQ(teams(state.offense), (std::vector<std::uint8_t>{0, 0}));
    EXPECT_EQ(teams(state.defense), (std::vector<std::uint8_t>{0}));
}

TEST(FoldVoiceTimersTeamTest, OneTeamKeepsItsLatestRows) {
    VoiceTimerState const state = foldedByTeam(
        {tag(11, k_s, route(9)), tag(12, 2 * k_s, route(9)), tag(13, 3 * k_s, route(9))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{12, 13}));
    EXPECT_EQ(teams(state.offense), (std::vector<std::uint8_t>{1, 1}));
}

TEST(FoldVoiceTimersTeamTest, TwoTeamsInterleavedKeepTheirOwnRowsInAdmissionOrder) {
    VoiceTimerState const state =
        foldedByTeam({tag(11, k_s, route(9)), tag(21, 2 * k_s, route(9)),
                      tag(12, 3 * k_s, route(9)), tag(22, 4 * k_s, route(9))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{11, 21, 12, 22}));
    EXPECT_EQ(teams(state.offense), (std::vector<std::uint8_t>{1, 2, 1, 2}));
}

TEST(FoldVoiceTimersTeamTest, AFullTeamsNextCallEvictsOnlyItsOwnOldest) {
    // Team 2's 21 started first of all, and still stays.
    VoiceTimerState const state = foldedByTeam(
        {tag(21, k_s, route(9)), tag(11, 2 * k_s, route(9)), tag(12, 3 * k_s, route(9)),
         tag(22, 4 * k_s, route(9)), tag(13, 5 * k_s, route(9))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{21, 12, 22, 13}));
}

TEST(FoldVoiceTimersTeamTest, AFullTeamLosesNothingToAnotherTeamsCall) {
    VoiceTimerState const state = foldedByTeam(
        {tag(11, k_s, route(9)), tag(12, 2 * k_s, route(9)), tag(21, 3 * k_s, route(9))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{11, 12, 21}));
}

TEST(FoldVoiceTimersTeamTest, TheDefenseSideKeepsRowsPerTeamToo) {
    VoiceTimerState const state =
        foldedByTeam({tag(21, k_s, capper(9)), tag(11, 2 * k_s, capper(9)),
                      tag(12, 3 * k_s, capper(9)), tag(13, 4 * k_s, capper(9))});
    EXPECT_EQ(speakers(state.defense), (std::vector<std::uint64_t>{21, 12, 13}));
    EXPECT_EQ(teams(state.defense), (std::vector<std::uint8_t>{2, 1, 1}));
}

TEST(FoldVoiceTimersTeamTest, OnAStartTieTheTeamsEarlierAdmittedLeaves) {
    VoiceTimerState const state =
        foldedByTeam({tag(21, k_s, route(9)), tag(12, k_s, route(9)), tag(11, k_s, route(9)),
                      tag(13, 2 * k_s, route(9))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{21, 11, 13}));
}

TEST(FoldVoiceTimersTeamTest, TheSameSpeakerReplacesTheirTimerWithinATeam) {
    VoiceTimerState const state = foldedByTeam(
        {tag(11, k_s, route(9)), tag(12, 2 * k_s, route(9)), tag(11, 3 * k_s, route(2))});
    EXPECT_EQ(speakers(state.offense), (std::vector<std::uint64_t>{12, 11}));
    EXPECT_EQ(state.offense[1].start_ns, 3 * k_s);
}

TEST(FoldVoiceTimersTeamTest, ACallAfterATeamChangeReplacesTheOldTeamsTimer) {
    std::uint8_t team = 1;
    auto const current = [&team](std::uint64_t) { return team; };
    std::vector<ChatLineTag> ring{tag(7, k_s, route(9))};
    VoiceTimerState state;
    foldVoiceTimers(&state, ring, current);
    team = 2;
    foldVoiceTimers(&state, ring, current);
    ASSERT_EQ(state.offense.size(), 1u);
    EXPECT_EQ(state.offense[0].team, 1u) << "a timer keeps the team it was admitted with";

    ring.push_back(tag(7, 2 * k_s, route(9)));
    foldVoiceTimers(&state, ring, current);
    ASSERT_EQ(state.offense.size(), 1u);
    EXPECT_EQ(state.offense[0].team, 2u);
    EXPECT_EQ(state.offense[0].start_ns, 2 * k_s);
}

TEST(FoldVoiceTimersTeamTest, AFadedTimerLeavesOnAnotherTeamsAdmission) {
    std::int64_t const gone = k_s + k_step_ns + k_voice_timer_blink_ns + k_voice_timer_fade_ns;
    EXPECT_EQ(speakers(foldedByTeam({tag(11, k_s, route(1)), tag(21, gone - 1, route(9))}).offense),
              (std::vector<std::uint64_t>{11, 21}));
    EXPECT_EQ(speakers(foldedByTeam({tag(11, k_s, route(1)), tag(21, gone, route(9))}).offense),
              (std::vector<std::uint64_t>{21}));
}

TEST(FoldVoiceTimersTeamTest, TeamOfIsAskedOncePerAdmittedTimer) {
    std::vector<std::uint64_t> asked;
    auto const counting = [&asked](std::uint64_t id) {
        asked.push_back(id);
        return teamOf(id);
    };
    std::vector<ChatLineTag> const ring{tag(11, k_s, route(9)), tag(12, 2 * k_s, route(0)),
                                        tag(13, 3 * k_s, std::nullopt),
                                        tag(21, 4 * k_s, capper(9))};
    VoiceTimerState state;
    foldVoiceTimers(&state, ring, counting);
    EXPECT_EQ(asked, (std::vector<std::uint64_t>{11, 21}));
    foldVoiceTimers(&state, ring, counting);
    EXPECT_EQ(asked.size(), 2u) << "folding the same ring again admits nothing";
}

// Two offense timers of each of teams 1 and 2, ending in the order 22, 11, 21, 12.
class VoiceTimerRowsTeamTest : public ::testing::Test {
   protected:
    VoiceTimerState m_state = foldedByTeam({tag(11, k_s, route(4)), tag(12, k_s, route(9)),
                                            tag(21, k_s, route(6)), tag(22, k_s, route(2))});

    std::vector<HudVoiceTimer> rows(std::optional<std::uint8_t> team) const {
        return voiceTimerRows(m_state, VoiceTimerSide::k_offense, k_s, nameOf, markOf, team);
    }
};

TEST_F(VoiceTimerRowsTeamTest, ATeamGivesOnlyItsRowsSoonestEndFirst) {
    EXPECT_EQ(rowSpeakers(rows(1)), (std::vector<std::uint64_t>{11, 12}));
    EXPECT_EQ(rowSpeakers(rows(2)), (std::vector<std::uint64_t>{22, 21}));
}

TEST_F(VoiceTimerRowsTeamTest, ATeamWithoutTimersGivesNoRows) {
    EXPECT_TRUE(rows(3).empty());
    EXPECT_TRUE(rows(0).empty()) << "team 0 is a team, not every team";
}

TEST_F(VoiceTimerRowsTeamTest, WithoutATeamTheSoonestEndingOfAllTeamsFillTheBox) {
    auto const all = rows(std::nullopt);
    ASSERT_EQ(all.size(), k_voice_timer_rows);
    EXPECT_EQ(rowSpeakers(all), (std::vector<std::uint64_t>{22, 11}));
    EXPECT_EQ(voiceTimerRows(m_state, VoiceTimerSide::k_offense, k_s, nameOf, markOf), all)
        << "no team is the default";
}

TEST_F(VoiceTimerRowsTeamTest, NamesAndMarksAreAskedOnlyForTheReturnedRows) {
    std::vector<std::uint64_t> named;
    std::vector<std::uint64_t> marked;
    auto const name = [&named](std::uint64_t id) {
        named.push_back(id);
        return nameOf(id);
    };
    auto const mark = [&marked](std::uint64_t id) {
        marked.push_back(id);
        return VoiceTimerMark{};
    };
    for (std::optional<std::uint8_t> const team :
         {std::optional<std::uint8_t>{}, std::optional<std::uint8_t>{1}}) {
        named.clear();
        marked.clear();
        auto returned =
            rowSpeakers(voiceTimerRows(m_state, VoiceTimerSide::k_offense, k_s, name, mark, team));
        std::ranges::sort(returned);
        std::ranges::sort(named);
        std::ranges::sort(marked);
        EXPECT_EQ(marked, returned);
        EXPECT_EQ(named, returned);
    }
}

TEST(VoiceTimerRowsTest, WithoutATeamOneTimerOfEachTeamAllShow) {
    VoiceTimerState const state =
        foldedByTeam({tag(11, k_s, route(9)), tag(21, 2 * k_s, route(2))});
    EXPECT_EQ(
        rowSpeakers(voiceTimerRows(state, VoiceTimerSide::k_offense, 2 * k_s, nameOf, markOf)),
        (std::vector<std::uint64_t>{21, 11}));
}

// -- voiceSpeakerTeam -------------------------------------------------------------------

PlayerScore scoreRow(std::uint64_t id, std::uint8_t team, bool present = true) {
    PlayerScore row;
    row.agent_id = id;
    row.team_id = team;
    row.present = present;
    return row;
}

PlayerState body(std::uint64_t id, std::uint8_t team) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    return agent;
}

TEST(VoiceSpeakerTeamTest, TheStatsRowWinsOverTheBody) {
    std::vector<PlayerScore> const stats{scoreRow(8, 3), scoreRow(7, 1)};
    std::vector<PlayerState> const agents{body(7, 2)};
    EXPECT_EQ(voiceSpeakerTeam(stats, agents, 7), 1u);
}

TEST(VoiceSpeakerTeamTest, ARowNotPresentStillGivesItsTeam) {
    std::vector<PlayerScore> const stats{scoreRow(7, 1, false)};
    std::vector<PlayerState> const agents{body(7, 2)};
    EXPECT_EQ(voiceSpeakerTeam(stats, agents, 7), 1u);
}

TEST(VoiceSpeakerTeamTest, WithoutARowTheBodyGivesTheTeam) {
    std::vector<PlayerScore> const stats{scoreRow(8, 3)};
    std::vector<PlayerState> const agents{body(8, 3), body(7, 2)};
    EXPECT_EQ(voiceSpeakerTeam(stats, agents, 7), 2u);
}

TEST(VoiceSpeakerTeamTest, AnUnknownSpeakerIsTeamZero) {
    std::vector<PlayerScore> const stats{scoreRow(8, 3)};
    std::vector<PlayerState> const agents{body(9, 2)};
    EXPECT_EQ(voiceSpeakerTeam(stats, agents, 7), 0u);
    EXPECT_EQ(voiceSpeakerTeam({}, {}, 7), 0u);
}

TEST(VoiceSpeakerTeamTest, TheFirstOfTwoEntriesWins) {
    std::vector<PlayerScore> const stats{scoreRow(7, 2), scoreRow(7, 1)};
    std::vector<PlayerState> const agents{body(7, 4), body(7, 3)};
    EXPECT_EQ(voiceSpeakerTeam(stats, {}, 7), 2u);
    EXPECT_EQ(voiceSpeakerTeam({}, agents, 7), 4u);
}

// -- smoke: the app's fold-then-rows sequence with voiceTimerMark ----------------------

TEST(VoiceTimersSmokeTest, AGrabTimeCallShowsBrightWithTheCappersMark) {
    std::int64_t const start = 500 * k_s;
    VoiceTimerState state;
    foldVoiceTimers(&state, {tag(7, start, grabTime(1))});
    std::vector<FlagState> flags{flagOf(1, FlagPhase::k_home, 0)};

    auto const rows_at = [&](std::int64_t now, bool has_body) {
        return voiceTimerRows(state, VoiceTimerSide::k_offense, now, nameOf, [&](std::uint64_t id) {
            return voiceTimerMark(has_body, std::span<FlagState const>(flags), id);
        });
    };

    auto const alive = rows_at(start + k_s, true);
    ASSERT_EQ(alive.size(), 1u);
    EXPECT_EQ(alive[0].speaker, 7u);
    EXPECT_EQ(alive[0].what, "grab");
    EXPECT_GT(alive[0].remaining_ns, 0);
    EXPECT_TRUE(alive[0].bright);
    EXPECT_EQ(alive[0].mark, render::SpectatorStatus::k_none);

    auto const dead = rows_at(start + 2 * k_s, false);
    ASSERT_EQ(dead.size(), 1u);
    EXPECT_EQ(dead[0].mark, render::SpectatorStatus::k_dead);

    flags.push_back(flagOf(2, FlagPhase::k_carried, 7));
    auto const carrying = rows_at(start + 2 * k_s, true);
    ASSERT_EQ(carrying.size(), 1u);
    EXPECT_EQ(carrying[0].mark, render::SpectatorStatus::k_flag);
    EXPECT_EQ(carrying[0].flag_team, 2u);
}

// Both teams' calls as a caster receives them: folded by stats team, filled into the HUD state per
// team, and drawn by a team's box while flying free.
TEST(VoiceTimersSmokeTest, ACasterGetsEachTeamsTimersInItsOwnBox) {
    std::vector<PlayerScore> const stats{scoreRow(1, 1), scoreRow(2, 1), scoreRow(3, 2),
                                         scoreRow(4, 2)};
    VoiceTimerState state;
    foldVoiceTimers(&state,
                    {tag(1, k_s, route(9)), tag(3, 2 * k_s, route(4)), tag(2, 3 * k_s, route(2)),
                     tag(4, 4 * k_s, capper(5)), tag(2, 5 * k_s, capper(3))},
                    [&stats](std::uint64_t id) { return voiceSpeakerTeam(stats, {}, id); });

    HudState hud;
    std::int64_t const now = 6 * k_s;
    for (std::uint8_t team = 1; team <= render::k_hud_max_team; ++team) {
        hud.team_offense_timers[team - 1] =
            voiceTimerRows(state, VoiceTimerSide::k_offense, now, nameOf, markOf, team);
        hud.team_defense_timers[team - 1] =
            voiceTimerRows(state, VoiceTimerSide::k_defense, now, nameOf, markOf, team);
    }
    EXPECT_EQ(rowSpeakers(hud.team_offense_timers[0]), (std::vector<std::uint64_t>{2, 1}));
    EXPECT_EQ(rowSpeakers(hud.team_offense_timers[1]), (std::vector<std::uint64_t>{3}));
    EXPECT_EQ(rowSpeakers(hud.team_defense_timers[0]), (std::vector<std::uint64_t>{2}));
    EXPECT_EQ(rowSpeakers(hud.team_defense_timers[1]), (std::vector<std::uint64_t>{4}));
    for (std::size_t i = 2; i < render::k_hud_max_team; ++i) {
        EXPECT_TRUE(hud.team_offense_timers[i].empty()) << i;
        EXPECT_TRUE(hud.team_defense_timers[i].empty()) << i;
    }

    auto const parsed = render::parseHudElement(
        "type=voice_timers name=t2o anchor=top pivot=top offset=0,80 size=220,40 timers=offense "
        "team=2",
        0);
    ASSERT_TRUE(std::holds_alternative<render::HudElement>(parsed));
    auto const& element = std::get<render::HudElement>(parsed);
    EXPECT_EQ(element.team, 2u);
    hud.gameplay_hud = false;
    hud.world_hud = true;
    hud.spectator_layout = true;
    EXPECT_TRUE(hudElementSceneGateOk(hud, element));
}

}  // namespace
}  // namespace unbound::shell
