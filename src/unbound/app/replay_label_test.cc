#include "src/unbound/app/replay_label.hpp"

#include <gtest/gtest.h>

#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"

// replay_label.hpp: the REC/SAVED label text (PLAN-replay-recording).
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
    status.last_saved = "19700101-000000-cave-server-high.ubreplay";
    EXPECT_EQ(replayLabel(status, true), "SAVED 19700101-000000-cave-server-high.ubreplay");
    status.recording.reset();
    EXPECT_EQ(replayLabel(status, true), "SAVED 19700101-000000-cave-server-high.ubreplay");
}

}  // namespace
}  // namespace unbound::app
