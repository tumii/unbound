#include "src/unbound/app/launch.hpp"

#include <gtest/gtest.h>

// app/launch.hpp's launchGameProcess: PLAN-tutorial-map's StartAction::Mode::k_tutorial maps to
// the --tutorial flag (per the plan's "app/launch.cpp -> --tutorial"; launch.hpp's own \detail
// predates k_tutorial and does not spell out its flags, but it does document the return format
// this test reads them from: "launched <flags...> (pid <pid>)").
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

}  // namespace
}  // namespace unbound::app
