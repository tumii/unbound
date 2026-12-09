/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/replay_label.hpp"

#include <gtest/gtest.h>

#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/status.hpp"

// replay_label.hpp: the REC/SAVED label text.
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

}  // namespace
}  // namespace unbound::app
