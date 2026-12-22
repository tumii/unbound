/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/replay_label.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/status.hpp"
#include "src/unbound/shell/session_datums.hpp"

// replay_label.hpp: the REC/SAVED label text, the playback label and the delayed viewer's label.
namespace unbound::app {
namespace {

TEST(ReplayLabelTest, IdleWithoutASaveShowsNothing) {
    EXPECT_EQ(replayLabel(replay::Status{}, false), "");
}

TEST(ReplayLabelTest, RecordingShowsRecAndTheFidelity) {
    replay::Status status;
    status.recording = replay::Fidelity::k_low;
    EXPECT_EQ(replayLabel(status, false), "REC low");
    status.recording = replay::Fidelity::k_high;
    EXPECT_EQ(replayLabel(status, false), "REC high");
}

TEST(ReplayLabelTest, SavedWinsOverRec) {
    replay::Status status;
    status.recording = replay::Fidelity::k_high;
    status.saves = 1;
    status.last_saved = "19700101-000000-cave-server-high.replay.ubd";
    EXPECT_EQ(replayLabel(status, true), "SAVED 19700101-000000-cave-server-high.replay.ubd");
    status.recording.reset();
    EXPECT_EQ(replayLabel(status, true), "SAVED 19700101-000000-cave-server-high.replay.ubd");
}

// --- playbackLabel -------------------------------------------------------

constexpr std::int64_t k_s = 1'000'000'000;

PlaybackView activeView(std::int64_t position_s, std::int64_t end_s) {
    PlaybackView view;
    view.active = true;
    // A ring file: times do not start at 0.
    view.start_ns = 50 * k_s;
    view.position_ns = view.start_ns + (position_s * k_s);
    view.end_ns = view.start_ns + (end_s * k_s);
    return view;
}

TEST(PlaybackLabelTest, InactiveShowsNothing) {
    PlaybackView view = activeView(5, 10);
    view.active = false;
    EXPECT_EQ(playbackLabel(view), "");
}

TEST(PlaybackLabelTest, ShowsPositionEndAndPercentFromTheStart) {
    EXPECT_EQ(playbackLabel(activeView(5, 59)), "REPLAY 0:05 / 0:59  100 %");
}

TEST(PlaybackLabelTest, MinutesRollOverAtSixtySecondsAndStayUnpaddedPastTen) {
    EXPECT_EQ(playbackLabel(activeView(60, 600)), "REPLAY 1:00 / 10:00  100 %");
    EXPECT_EQ(playbackLabel(activeView(65, 725)), "REPLAY 1:05 / 12:05  100 %");
}

TEST(PlaybackLabelTest, PartialSecondsRoundDown) {
    PlaybackView view = activeView(5, 10);
    view.position_ns += k_s - 1;
    EXPECT_EQ(playbackLabel(view), "REPLAY 0:05 / 0:10  100 %");
}

TEST(PlaybackLabelTest, ANegativeDurationShowsAsZero) {
    PlaybackView view = activeView(0, 10);
    view.position_ns = view.start_ns - (3 * k_s);
    EXPECT_EQ(playbackLabel(view), "REPLAY 0:00 / 0:10  100 %");
}

TEST(PlaybackLabelTest, NegativePercentAndPaused) {
    PlaybackView view = activeView(65, 720);
    view.percent = -25;
    view.paused = true;
    EXPECT_EQ(playbackLabel(view), "REPLAY 1:05 / 12:00  -25 %  PAUSED");
}

// --- playbackLabel over a live buffer --------------------------------------

PlaybackView liveView(std::int64_t behind_ns) {
    PlaybackView view = activeView(0, 300);
    view.live = true;
    view.position_ns = view.end_ns - behind_ns;
    view.at_live = behind_ns == 0;
    return view;
}

TEST(PlaybackLabelTest, AtLiveShowsLiveAlone) { EXPECT_EQ(playbackLabel(liveView(0)), "LIVE"); }

TEST(PlaybackLabelTest, AtLiveIgnoresPercentAndPause) {
    PlaybackView view = liveView(0);
    view.percent = 95;
    view.paused = true;
    EXPECT_EQ(playbackLabel(view), "LIVE");
}

TEST(PlaybackLabelTest, BehindLiveShowsTheDelayAndPercent) {
    PlaybackView view = liveView(7 * k_s);
    view.percent = 95;
    EXPECT_EQ(playbackLabel(view), "LIVE -0:07  95 %");
    EXPECT_EQ(playbackLabel(liveView((65 * k_s) + k_s - 1)), "LIVE -1:05  100 %");
}

TEST(PlaybackLabelTest, BehindLivePausedAppendsPaused) {
    PlaybackView view = liveView(7 * k_s);
    view.percent = 95;
    view.paused = true;
    EXPECT_EQ(playbackLabel(view), "LIVE -0:07  95 %  PAUSED");
}

TEST(PlaybackLabelTest, BehindLiveKeepsTheMinusUnderASecond) {
    EXPECT_EQ(playbackLabel(liveView(k_s / 2)), "LIVE -0:00  100 %");
}

TEST(PlaybackLabelTest, AnInactiveLiveViewShowsNothing) {
    PlaybackView view = liveView(0);
    view.active = false;
    EXPECT_EQ(playbackLabel(view), "");
}

// --- delayLabel ------------------------------------------------------------

constexpr std::int64_t k_now = 700 * k_s;

DelayView delayedBy(int delay_s, std::optional<std::int64_t> starts_in_ns = std::nullopt) {
    DelayView delay{.delayed = true, .delay_s = delay_s};
    if (starts_in_ns) delay.starts_at_ns = k_now + *starts_in_ns;
    return delay;
}

TEST(DelayLabelTest, NotDelayedShowsNothing) {
    DelayView delay = delayedBy(60, 5 * k_s);
    delay.delayed = false;
    EXPECT_EQ(delayLabel(delay, liveView(7 * k_s), k_now), "");
    EXPECT_EQ(delayLabel(DelayView{}, PlaybackView{}, k_now), "");
}

TEST(DelayLabelTest, WithoutAPictureItCountsWholeSecondsRoundedUpToZero) {
    PlaybackView const none;
    EXPECT_EQ(delayLabel(delayedBy(60, 42 * k_s), none, k_now), "match starts in 42 s");
    EXPECT_EQ(delayLabel(delayedBy(60, (41 * k_s) + 1), none, k_now), "match starts in 42 s");
    EXPECT_EQ(delayLabel(delayedBy(60, k_s), none, k_now), "match starts in 1 s");
    EXPECT_EQ(delayLabel(delayedBy(60, k_s / 10), none, k_now), "match starts in 1 s");
    EXPECT_EQ(delayLabel(delayedBy(60, 0), none, k_now), "match starts in 0 s");
    EXPECT_EQ(delayLabel(delayedBy(60, -3 * k_s), none, k_now), "match starts in 0 s");
}

TEST(DelayLabelTest, TheCountdownWinsOverARunningPlayback) {
    EXPECT_EQ(delayLabel(delayedBy(60, 5 * k_s), liveView(7 * k_s), k_now), "match starts in 5 s");
}

TEST(DelayLabelTest, AtTheHeadOrWithoutAPlaybackItNamesTheDelayAlone) {
    EXPECT_EQ(delayLabel(delayedBy(60), liveView(0), k_now), "DELAYED 60 s");
    EXPECT_EQ(delayLabel(delayedBy(15), PlaybackView{}, k_now), "DELAYED 15 s");
    PlaybackView at_head = liveView(0);
    at_head.percent = 95;
    at_head.paused = true;
    EXPECT_EQ(delayLabel(delayedBy(60), at_head, k_now), "DELAYED 60 s");
}

TEST(DelayLabelTest, RewoundItAddsTheTimeBehindTheSpeedAndThePause) {
    PlaybackView view = liveView(7 * k_s);
    view.percent = 95;
    EXPECT_EQ(delayLabel(delayedBy(60), view, k_now), "DELAYED 60 s  -0:07  95 %");
    view.paused = true;
    EXPECT_EQ(delayLabel(delayedBy(60), view, k_now), "DELAYED 60 s  -0:07  95 %  PAUSED");
    EXPECT_EQ(delayLabel(delayedBy(60), liveView((65 * k_s) + k_s - 1), k_now),
              "DELAYED 60 s  -1:05  100 %");
}

}  // namespace
}  // namespace unbound::app
