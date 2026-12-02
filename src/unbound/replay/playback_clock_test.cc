/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/playback_clock.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/common/playback_speed.hpp"
#include "unbound/common/units.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// playback_clock.hpp: PlaybackClock's speed steps, pause, advance and jumps.
namespace unbound::replay {
namespace {

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

constexpr std::int64_t k_start = 1'000'000'000;
constexpr std::int64_t k_end = 11'000'000'000;

PlaybackClock makeClock() { return PlaybackClock(at(k_start), at(k_end)); }

// Presses faster/slower until the speed is `percent` (a reachable value).
void setPercent(PlaybackClock* clock, int percent) {
    while (clock->percent() < percent) clock->faster();
    while (clock->percent() > percent) clock->slower();
}

TEST(PlaybackClockTest, ANewClockIsAtStartFullSpeedPlayingWithoutJumps) {
    PlaybackClock const clock = makeClock();
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());
    EXPECT_QUANTITY_EQ(at(k_start), clock.start());
    EXPECT_QUANTITY_EQ(at(k_end), clock.end());
    EXPECT_EQ(clock.percent(), 100);
    EXPECT_FALSE(clock.paused());
    EXPECT_EQ(clock.jumps(), 0u);
}

TEST(PlaybackClockTest, FasterAndSlowerStepBySpeedStep) {
    PlaybackClock clock = makeClock();
    clock.faster();
    EXPECT_EQ(clock.percent(), 100 + k_speed_step_percent);
    clock.slower();
    clock.slower();
    EXPECT_EQ(clock.percent(), 100 - k_speed_step_percent);
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());
    EXPECT_FALSE(clock.paused());
}

TEST(PlaybackClockTest, SpeedSkipsZeroInBothDirections) {
    PlaybackClock clock = makeClock();
    setPercent(&clock, k_speed_step_percent);
    clock.slower();
    EXPECT_EQ(clock.percent(), -k_speed_step_percent);
    clock.faster();
    EXPECT_EQ(clock.percent(), k_speed_step_percent);
}

TEST(PlaybackClockTest, SpeedClampsAtPlusAndMinusMax) {
    PlaybackClock clock = makeClock();
    for (int i = 0; i < 4 * k_speed_max_percent / k_speed_step_percent; ++i) clock.faster();
    EXPECT_EQ(clock.percent(), k_speed_max_percent);
    for (int i = 0; i < 4 * k_speed_max_percent / k_speed_step_percent; ++i) {
        clock.slower();
        EXPECT_NE(clock.percent(), 0);
    }
    EXPECT_EQ(clock.percent(), -k_speed_max_percent);
}

TEST(PlaybackClockTest, SpeedKeysKeepThePauseState) {
    PlaybackClock clock = makeClock();
    clock.togglePause();
    clock.faster();
    EXPECT_TRUE(clock.paused());
    clock.slower();
    EXPECT_TRUE(clock.paused());
}

TEST(PlaybackClockTest, ResetRestoresFullSpeedAndUnpausesWithoutMoving) {
    PlaybackClock clock = makeClock();
    clock.advance(at(2'000'000'000));
    NanosecondI64 const where = clock.position();
    setPercent(&clock, -3 * k_speed_step_percent);
    clock.togglePause();
    clock.reset();
    EXPECT_EQ(clock.percent(), 100);
    EXPECT_FALSE(clock.paused());
    EXPECT_QUANTITY_EQ(where, clock.position());
}

TEST(PlaybackClockTest, AdvanceAtFullSpeedMovesByTheWallTime) {
    PlaybackClock clock = makeClock();
    clock.advance(at(3'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_start + 3'000'000'000), clock.position());
}

TEST(PlaybackClockTest, AdvanceScalesByThePercent) {
    PlaybackClock clock = makeClock();
    setPercent(&clock, 2 * k_speed_step_percent);
    clock.advance(at(1'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_start + (std::int64_t{1'000'000'000} * 2 * k_speed_step_percent / 100)),
                       clock.position());
}

TEST(PlaybackClockTest, AdvanceWithANegativeSpeedMovesBackward) {
    PlaybackClock clock = makeClock();
    clock.jumpTo(at(6'000'000'000));
    setPercent(&clock, -100);
    clock.advance(at(2'000'000'000));
    EXPECT_QUANTITY_EQ(at(4'000'000'000), clock.position());
    EXPECT_FALSE(clock.paused());
}

TEST(PlaybackClockTest, AdvanceRoundsHalvesAwayFromZero) {
    static_assert(50 % k_speed_step_percent == 0, "a half ns must be reachable at the step speed");
    // At k_speed_step_percent, this much wall time is half a ns of recording time.
    constexpr std::int64_t k_half_ns_wall = 50 / k_speed_step_percent;
    PlaybackClock clock = makeClock();
    clock.jumpTo(at(6'000'000'000));
    setPercent(&clock, k_speed_step_percent);
    clock.advance(at(k_half_ns_wall));
    EXPECT_QUANTITY_EQ(at(6'000'000'001), clock.position());
    setPercent(&clock, -k_speed_step_percent);
    clock.advance(at(k_half_ns_wall));
    EXPECT_QUANTITY_EQ(at(6'000'000'000), clock.position());
}

TEST(PlaybackClockTest, AdvanceWhilePausedChangesNothing) {
    PlaybackClock clock = makeClock();
    clock.togglePause();
    clock.advance(at(3'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());
    EXPECT_TRUE(clock.paused());
}

TEST(PlaybackClockTest, ForwardPlayClampsAtEndAndPauses) {
    PlaybackClock clock = makeClock();
    clock.advance(at(100'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_end), clock.position());
    EXPECT_TRUE(clock.paused());
}

TEST(PlaybackClockTest, BackwardPlayClampsAtStartAndPauses) {
    PlaybackClock clock = makeClock();
    clock.jumpTo(at(3'000'000'000));
    setPercent(&clock, -100);
    clock.advance(at(100'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());
    EXPECT_TRUE(clock.paused());
}

TEST(PlaybackClockTest, AdvancingWhileAtTheEndOfTravelPausesWithoutMoving) {
    PlaybackClock clock = makeClock();
    setPercent(&clock, -100);
    clock.advance(at(0));
    EXPECT_TRUE(clock.paused());
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());

    PlaybackClock forward = makeClock();
    forward.jumpTo(at(k_end));
    forward.advance(at(1'000'000'000));
    EXPECT_TRUE(forward.paused());
    EXPECT_QUANTITY_EQ(at(k_end), forward.position());
}

TEST(PlaybackClockTest, AtAnEndPlayingAwayFromItDoesNotPause) {
    PlaybackClock clock = makeClock();
    clock.jumpTo(at(k_end));
    setPercent(&clock, -100);
    clock.advance(at(1'000'000'000));
    EXPECT_FALSE(clock.paused());
    EXPECT_QUANTITY_EQ(at(k_end - 1'000'000'000), clock.position());
}

TEST(PlaybackClockTest, TogglePauseFlipsAndKeepsThePositionMidway) {
    PlaybackClock clock = makeClock();
    clock.advance(at(1'000'000'000));
    std::uint64_t const jumps = clock.jumps();
    NanosecondI64 const where = clock.position();
    clock.togglePause();
    EXPECT_TRUE(clock.paused());
    clock.togglePause();
    EXPECT_FALSE(clock.paused());
    EXPECT_QUANTITY_EQ(where, clock.position());
    EXPECT_EQ(clock.jumps(), jumps);
}

TEST(PlaybackClockTest, UnpausingAtEndForwardRestartsFromStartAndCountsAJump) {
    PlaybackClock clock = makeClock();
    clock.advance(at(100'000'000'000));
    ASSERT_TRUE(clock.paused());
    std::uint64_t const jumps = clock.jumps();
    clock.togglePause();
    EXPECT_FALSE(clock.paused());
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());
    EXPECT_EQ(clock.jumps(), jumps + 1);
}

TEST(PlaybackClockTest, UnpausingAtStartBackwardRestartsFromEndAndCountsAJump) {
    PlaybackClock clock = makeClock();
    setPercent(&clock, -100);
    clock.advance(at(0));
    ASSERT_TRUE(clock.paused());
    std::uint64_t const jumps = clock.jumps();
    clock.togglePause();
    EXPECT_FALSE(clock.paused());
    EXPECT_QUANTITY_EQ(at(k_end), clock.position());
    EXPECT_EQ(clock.jumps(), jumps + 1);
}

TEST(PlaybackClockTest, UnpausingAtAnEndPlayingAwayFromItDoesNotJump) {
    PlaybackClock clock = makeClock();
    clock.togglePause();
    // At start, forward.
    clock.togglePause();
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());
    EXPECT_EQ(clock.jumps(), 0u);
}

TEST(PlaybackClockTest, AZeroLengthRangeStillCountsAJumpOnUnpause) {
    PlaybackClock clock(at(k_start), at(k_start));
    clock.togglePause();
    clock.togglePause();
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());
    EXPECT_EQ(clock.jumps(), 1u);
}

TEST(PlaybackClockTest, JumpByMovesClampsAndKeepsSpeedAndPause) {
    PlaybackClock clock = makeClock();
    clock.togglePause();
    setPercent(&clock, -2 * k_speed_step_percent);
    clock.jumpBy(at(4'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_start + 4'000'000'000), clock.position());
    EXPECT_TRUE(clock.paused());
    EXPECT_EQ(clock.percent(), -2 * k_speed_step_percent);
    clock.jumpBy(at(100'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_end), clock.position());
    clock.jumpBy(at(-100'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());
    EXPECT_TRUE(clock.paused());
    EXPECT_EQ(clock.jumps(), 3u);
}

TEST(PlaybackClockTest, AJumpClampedInPlaceStillCounts) {
    PlaybackClock clock = makeClock();
    clock.jumpBy(at(-1'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());
    EXPECT_EQ(clock.jumps(), 1u);
}

TEST(PlaybackClockTest, JumpToSetsClampsAndCounts) {
    PlaybackClock clock = makeClock();
    clock.jumpTo(at(5'000'000'000));
    EXPECT_QUANTITY_EQ(at(5'000'000'000), clock.position());
    EXPECT_FALSE(clock.paused());
    clock.jumpTo(at(0));
    EXPECT_QUANTITY_EQ(at(k_start), clock.position());
    clock.jumpTo(at(k_end + 1));
    EXPECT_QUANTITY_EQ(at(k_end), clock.position());
    EXPECT_EQ(clock.jumps(), 3u);
    EXPECT_EQ(clock.percent(), 100);
}

TEST(PlaybackClockTest, SpeedKeysAndAdvanceDoNotCountJumps) {
    PlaybackClock clock = makeClock();
    clock.faster();
    clock.slower();
    clock.reset();
    clock.advance(at(1'000'000'000));
    EXPECT_EQ(clock.jumps(), 0u);
}

// --- setEnd ----------------------------------------------------------------

TEST(PlaybackClockSetEndTest, GrowingTheEndKeepsPositionSpeedPauseAndJumps) {
    PlaybackClock clock = makeClock();
    clock.jumpTo(at(5'000'000'000));
    clock.slower();
    clock.togglePause();
    std::uint64_t const jumps = clock.jumps();
    clock.setEnd(at(k_end + 5'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_end + 5'000'000'000), clock.end());
    EXPECT_QUANTITY_EQ(at(5'000'000'000), clock.position());
    EXPECT_QUANTITY_EQ(at(k_start), clock.start());
    EXPECT_EQ(clock.percent(), 100 - k_speed_step_percent);
    EXPECT_TRUE(clock.paused());
    EXPECT_EQ(clock.jumps(), jumps);
}

TEST(PlaybackClockSetEndTest, ShrinkingBelowThePositionClampsItWithoutAJump) {
    PlaybackClock clock = makeClock();
    clock.jumpTo(at(9'000'000'000));
    std::uint64_t const jumps = clock.jumps();
    clock.setEnd(at(4'000'000'000));
    EXPECT_QUANTITY_EQ(at(4'000'000'000), clock.position());
    EXPECT_QUANTITY_EQ(at(4'000'000'000), clock.end());
    EXPECT_FALSE(clock.paused());
    EXPECT_EQ(clock.jumps(), jumps);
}

TEST(PlaybackClockSetEndTest, AdvanceStopsAtTheNewEnd) {
    PlaybackClock clock = makeClock();
    clock.setEnd(at(k_end + 10'000'000'000));
    clock.advance(at(k_end));  // beyond the old end, short of the new one
    EXPECT_QUANTITY_EQ(at(k_start + k_end), clock.position());
    EXPECT_FALSE(clock.paused());
    clock.advance(at(100'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_end + 10'000'000'000), clock.position());
    EXPECT_TRUE(clock.paused());
}

TEST(PlaybackClockSetEndTest, JumpsClampToTheNewEnd) {
    PlaybackClock clock = makeClock();
    clock.setEnd(at(6'000'000'000));
    clock.jumpTo(at(k_end));
    EXPECT_QUANTITY_EQ(at(6'000'000'000), clock.position());
    clock.setEnd(at(k_end + 1'000'000'000));
    clock.jumpBy(at(100'000'000'000));
    EXPECT_QUANTITY_EQ(at(k_end + 1'000'000'000), clock.position());
}

// -- setSpeed ------------------------------------------------------------------------------

TEST(PlaybackClockSetSpeedTest, SetsTheSnappedSpeed) {
    for (int const p : {-k_speed_max_percent, -3 * k_speed_step_percent, k_speed_step_percent, 250,
                        k_speed_max_percent, 0, 1, -1, 101, 10'000, -10'000}) {
        PlaybackClock clock = makeClock();
        clock.setSpeed(p);
        EXPECT_EQ(clock.percent(), snappedPlaybackPercent(p)) << p;
    }
}

TEST(PlaybackClockSetSpeedTest, KeepsPositionPauseAndJumps) {
    PlaybackClock clock = makeClock();
    clock.jumpTo(at(k_start + 3'000'000'000));
    clock.togglePause();
    NanosecondI64 const position = clock.position();
    std::uint64_t const jumps = clock.jumps();
    clock.setSpeed(-200);
    EXPECT_QUANTITY_EQ(position, clock.position());
    EXPECT_TRUE(clock.paused());
    EXPECT_EQ(clock.jumps(), jumps);
    clock.togglePause();
    clock.setSpeed(150);
    EXPECT_FALSE(clock.paused());
}

TEST(PlaybackClockSetSpeedTest, AdvanceRunsAtTheSetSpeed) {
    PlaybackClock clock = makeClock();
    clock.jumpTo(at(k_start + 5'000'000'000));
    NanosecondI64 const from = clock.position();
    clock.setSpeed(-200);
    clock.advance(at(1'000'000'000));
    EXPECT_QUANTITY_EQ(from - at(2'000'000'000), clock.position());
}

}  // namespace
}  // namespace unbound::replay
