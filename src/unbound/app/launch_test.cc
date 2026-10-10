#include "src/unbound/app/launch.hpp"

#include <gtest/gtest.h>

// app/launch.hpp's launchGameProcess: StartAction::Mode::k_tutorial maps to
// the --tutorial flag (launch.hpp documents the return format
// this test reads the flags from: "launched <flags...> (pid <pid>)").
namespace unbound::app {
namespace {

TEST(LaunchGameProcessTest, TutorialModeEmitsTheTutorialFlag) {
    StartAction action;
    action.mode = StartAction::Mode::k_tutorial;
    std::string const status = launchGameProcess("/bin/true", action);
    if (status.find("launch failed") != std::string::npos) {
        GTEST_SKIP() << "could not spawn /bin/true here: " << status;
    }
    EXPECT_NE(status.find("--tutorial"), std::string::npos) << status;
}

// The panel's "local" start action must carry --play, so a portable
// launch's marker does not re-open the panel in the spawned child (cli_args.hpp's --play).
TEST(LaunchGameProcessTest, LocalModeEmitsThePlayFlag) {
    StartAction action;
    action.mode = StartAction::Mode::k_local;
    std::string const status = launchGameProcess("/bin/true", action);
    if (status.find("launch failed") != std::string::npos) {
        GTEST_SKIP() << "could not spawn /bin/true here: " << status;
    }
    EXPECT_NE(status.find("--play"), std::string::npos) << status;
}

// A k_replay launch answers "watching <file>", not the generic status.
TEST(LaunchGameProcessTest, ReplayModeAnswersWatchingTheFile) {
    StartAction action;
    action.mode = StartAction::Mode::k_replay;
    action.replay_file = "19700101-000000-cave-server-low.ubreplay";
    std::string const status = launchGameProcess("/bin/true", action);
    if (status.find("launch failed") != std::string::npos) {
        GTEST_SKIP() << "could not spawn /bin/true here: " << status;
    }
    EXPECT_EQ(status, "watching " + action.replay_file);
}

}  // namespace
}  // namespace unbound::app
