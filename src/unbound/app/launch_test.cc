/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/launch.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/serve/config_server.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"
#include "unbound/common/suit/suit_type.hpp"

#ifndef _WIN32
#include <signal.h>

#include <cerrno>
#endif

// app/launch.hpp's launchArgs: StartAction::Mode::k_tutorial maps to the --tutorial flag.
namespace unbound::app {
namespace {

TEST(LaunchArgsTest, TutorialModeEmitsTheTutorialFlag) {
    StartAction action;
    action.mode = StartAction::Mode::k_tutorial;
    EXPECT_EQ(launchArgs(action), std::vector<std::string>{"--tutorial"});
}

// The panel's "local" start action must carry --play, so a portable
// launch's marker does not re-open the panel in the spawned child (cli_args.hpp's --play).
TEST(LaunchArgsTest, LocalModeEmitsThePlayFlag) {
    StartAction action;
    action.mode = StartAction::Mode::k_local;
    EXPECT_EQ(launchArgs(action), std::vector<std::string>{"--play"});
}

// A k_replay launch answers "watching <file>", not the generic status.
TEST(PanelChildrenTest, ReplayModeAnswersWatchingTheFile) {
    StartAction action;
    action.mode = StartAction::Mode::k_replay;
    action.replay_file = "19700101-000000-cave-server-low.replay.ubd";
    PanelChildren children;
    std::string const status = children.launch("/bin/true", action);
    if (status.find("launch failed") != std::string::npos) {
        GTEST_SKIP() << "could not spawn /bin/true here: " << status;
    }
    EXPECT_EQ(status, "watching " + action.replay_file);
    children.stopAll(k_panel_child_stop_grace);
}

StartAction actionOf(StartAction::Mode mode, std::string address = {}) {
    StartAction action;
    action.mode = mode;
    action.address = std::move(address);
    return action;
}

TEST(LaunchArgsTest, HostAndServeModesEmitTheirFlags) {
    EXPECT_EQ(launchArgs(actionOf(StartAction::Mode::k_host)), std::vector<std::string>{"--host"});
    EXPECT_EQ(launchArgs(actionOf(StartAction::Mode::k_serve)),
              std::vector<std::string>{"--serve"});
}

TEST(LaunchArgsTest, ConnectWithoutAPortPassesTheAddressAlone) {
    EXPECT_EQ(launchArgs(actionOf(StartAction::Mode::k_connect, "10.0.0.7")),
              (std::vector<std::string>{"--connect", "10.0.0.7"}));
}

TEST(LaunchArgsTest, ConnectWithAPortSplitsIntoConnectAndPort) {
    EXPECT_EQ(launchArgs(actionOf(StartAction::Mode::k_connect, "10.0.0.7:4000")),
              (std::vector<std::string>{"--connect", "10.0.0.7", "--port", "4000"}));
}

// The split is at the LAST ':', so an IPv6-looking address keeps its inner colons.
TEST(LaunchArgsTest, ConnectSplitsAtTheLastColon) {
    EXPECT_EQ(launchArgs(actionOf(StartAction::Mode::k_connect, "fe80::1:4000")),
              (std::vector<std::string>{"--connect", "fe80::1", "--port", "4000"}));
}

TEST(LaunchArgsTest, ReplayPassesAnAbsolutePathEndingInTheFileName) {
    StartAction action = actionOf(StartAction::Mode::k_replay);
    action.replay_file = "19700101-000000-cave-server-low.replay.ubd";
    std::vector<std::string> const args = launchArgs(action);
    ASSERT_EQ(args.size(), 2u);
    EXPECT_EQ(args[0], "--replay");
    std::string const tail = "/" + action.replay_file;
    ASSERT_GE(args[1].size(), tail.size());
    EXPECT_EQ(args[1].substr(args[1].size() - tail.size()), tail);
    EXPECT_TRUE(std::filesystem::path(args[1]).is_absolute()) << args[1];
}

// renderModelShot's outcome mapping, driven by a fake child: a shell script that ignores its
// argv and exits with a fixed code (or sleeps past the timeout).
std::string tmpDir() {
    char const* tmp = std::getenv("TEST_TMPDIR");
    return tmp != nullptr ? tmp : "/tmp";
}

std::string fakeChild(std::string const& name, std::string const& body) {
    std::string const path = tmpDir() + "/" + name;
    std::ofstream(path) << "#!/bin/sh\n" << body << "\n";
    std::filesystem::permissions(path, std::filesystem::perms::owner_all);
    return path;
}

// PanelChildren against fake children: shell scripts in TEST_TMPDIR as `self_path`.
bool startsWith(std::string const& s, std::string const& prefix) {
    return s.compare(0, prefix.size(), prefix) == 0;
}

bool endsWithPid(std::string const& status) {
    std::size_t const open = status.rfind("(pid ");
    if (open == std::string::npos || status.back() != ')') return false;
    std::string const digits = status.substr(open + 5, status.size() - open - 6);
    return !digits.empty() && digits.find_first_not_of("0123456789") == std::string::npos;
}

TEST(PanelChildrenTest, AMissingSelfPathIsALaunchFailureAndKeepsNothing) {
    PanelChildren children;
    EXPECT_EQ(children.launch("/nonexistent/unbound-client", actionOf(StartAction::Mode::k_local)),
              "launch failed");
    EXPECT_EQ(children.runningCount(), 0u);
}

TEST(PanelChildrenTest, TwoLaunchesAreBothCountedWithTheirStatusLines) {
    std::string const script = fakeChild("panel_sleep.sh", "sleep 30");
    PanelChildren children;
    std::string const play = children.launch(script, actionOf(StartAction::Mode::k_local));
    std::string const serve = children.launch(script, actionOf(StartAction::Mode::k_serve));
    EXPECT_TRUE(startsWith(play, "launched --play")) << play;
    EXPECT_TRUE(endsWithPid(play)) << play;
    EXPECT_TRUE(startsWith(serve, "launched --serve")) << serve;
    EXPECT_TRUE(endsWithPid(serve)) << serve;
    EXPECT_EQ(children.runningCount(), 2u);
    children.stopAll(k_panel_child_stop_grace);
    EXPECT_EQ(children.runningCount(), 0u);
}

TEST(PanelChildrenTest, StopAllEndsChildrenThatExitOnTerminateWithinTheGrace) {
    std::string const script = fakeChild("panel_sleep_term.sh", "sleep 30");
    PanelChildren children;
    (void)children.launch(script, actionOf(StartAction::Mode::k_local));
    (void)children.launch(script, actionOf(StartAction::Mode::k_serve));
    ASSERT_EQ(children.runningCount(), 2u);
    std::chrono::milliseconds const grace{3'000};
    auto const start = std::chrono::steady_clock::now();
    children.stopAll(grace);
    EXPECT_LT(std::chrono::steady_clock::now() - start, grace + std::chrono::seconds{1});
    EXPECT_EQ(children.runningCount(), 0u);
}

TEST(PanelChildrenTest, StopAllKillsAChildThatIgnoresTerminateAfterTheGrace) {
    std::string const script =
        fakeChild("panel_trap_term.sh", "trap '' TERM\nwhile :; do sleep 1; done");
    PanelChildren children;
    (void)children.launch(script, actionOf(StartAction::Mode::k_local));
    ASSERT_EQ(children.runningCount(), 1u);
    std::this_thread::sleep_for(std::chrono::milliseconds{200});  // let the trap install
    std::chrono::milliseconds const grace{300};
    auto const start = std::chrono::steady_clock::now();
    children.stopAll(grace);
    auto const elapsed = std::chrono::steady_clock::now() - start;
    EXPECT_GE(elapsed, grace);
    EXPECT_LT(elapsed, grace + std::chrono::seconds{2});
    EXPECT_EQ(children.runningCount(), 0u);
}

TEST(PanelChildrenTest, StopAllWithNothingRunningReturnsAtOnce) {
    PanelChildren children;
    auto const start = std::chrono::steady_clock::now();
    children.stopAll(std::chrono::seconds{5});
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds{1});
    EXPECT_EQ(children.runningCount(), 0u);
}

TEST(PanelChildrenTest, AChildThatExitsByItselfIsDroppedFromTheCount) {
    std::string const script = fakeChild("panel_exit.sh", "exit 0");
    PanelChildren children;
    (void)children.launch(script, actionOf(StartAction::Mode::k_local));
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (children.runningCount() != 0 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    EXPECT_EQ(children.runningCount(), 0u);
}

#ifndef _WIN32
// runningCount reaps what it drops: the exited child's pid no longer names a (zombie) process.
TEST(PanelChildrenTest, RunningCountReapsAChildThatExitedByItself) {
    std::string const script = fakeChild("panel_exit_reap.sh", "exit 0");
    PanelChildren children;
    std::string const status = children.launch(script, actionOf(StartAction::Mode::k_local));
    ASSERT_TRUE(endsWithPid(status)) << status;
    std::size_t const open = status.rfind("(pid ");
    pid_t const pid = static_cast<pid_t>(std::stol(status.substr(open + 5)));
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (children.runningCount() != 0 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    ASSERT_EQ(children.runningCount(), 0u);
    errno = 0;
    EXPECT_EQ(::kill(pid, 0), -1);
    EXPECT_EQ(errno, ESRCH);
}
#endif

std::string shotOut(std::string const& leaf) { return tmpDir() + "/render_" + leaf + "/shot.png"; }

TEST(RenderModelShotTest, ExitZeroIsOkWithThePngPathAndCreatesItsDirectory) {
    std::string const out = shotOut("ok");
    std::filesystem::remove_all(std::filesystem::path(out).parent_path());
    ModelRenderResult const result =
        renderModelShot(fakeChild("exit0.sh", "exit 0"), "/cfg", ModelShotSpec{}, out);
    EXPECT_TRUE(result.ok) << result.message;
    EXPECT_EQ(result.png_path, out);
    EXPECT_TRUE(std::filesystem::is_directory(std::filesystem::path(out).parent_path()));
}

TEST(RenderModelShotTest, ExitCodesMapToTheirMessages) {
    ModelRenderResult const bad =
        renderModelShot(fakeChild("exit2.sh", "exit 2"), "/cfg", ModelShotSpec{}, shotOut("2"));
    EXPECT_FALSE(bad.ok);
    EXPECT_EQ(bad.message, "invalid model shot");
    ModelRenderResult const no_gpu =
        renderModelShot(fakeChild("exit3.sh", "exit 3"), "/cfg", ModelShotSpec{}, shotOut("3"));
    EXPECT_FALSE(no_gpu.ok);
    EXPECT_EQ(no_gpu.message, "no GPU: the model viewer needs a display");
    ModelRenderResult const other =
        renderModelShot(fakeChild("exit7.sh", "exit 7"), "/cfg", ModelShotSpec{}, shotOut("7"));
    EXPECT_FALSE(other.ok);
    EXPECT_EQ(other.message, "model shot failed (exit 7)");
}

TEST(RenderModelShotTest, AChildThatOutlivesTheTimeoutTimesOut) {
    auto const start = std::chrono::steady_clock::now();
    ModelRenderResult const result =
        renderModelShot(fakeChild("sleep.sh", "sleep 5"), "/cfg", ModelShotSpec{},
                        shotOut("timeout"), std::chrono::milliseconds{200});
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds{2});
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.message, "model shot timed out");
}

TEST(RenderModelShotTest, AMissingExecutableIsALaunchFailure) {
    ModelRenderResult const result =
        renderModelShot("/nonexistent/unbound-client", "/cfg", ModelShotSpec{}, shotOut("missing"));
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.message, "launch failed");
}

// The child's argv: --config-dir <dir> --model-shot <modelShotArgs(spec)...> --out <png>.
TEST(RenderModelShotTest, TheChildGetsTheConfigDirTheSpecFlagsAndTheOutPath) {
    std::string const log = tmpDir() + "/argv.log";
    std::filesystem::remove(log);
    std::string const out = shotOut("argv");
    ModelShotSpec spec;
    spec.suit = suit::SuitType::k_heavy;
    std::string const script = "for a in \"$@\"; do printf '%s\\n' \"$a\" >> '" + log + "'; done";
    ModelRenderResult const result =
        renderModelShot(fakeChild("argv.sh", script), "/my/cfg", spec, out);
    ASSERT_TRUE(result.ok) << result.message;
    std::ifstream in(log);
    std::vector<std::string> got;
    for (std::string line; std::getline(in, line);) got.push_back(line);
    std::vector<std::string> expected = {"--config-dir", "/my/cfg", "--model-shot"};
    for (std::string const& a : modelShotArgs(spec)) expected.push_back(a);
    expected.push_back("--out");
    expected.push_back(out);
    EXPECT_EQ(got, expected);
}

TEST(ModelViewPngPathTest, EndsInGeneratedModelViewPng) {
    std::string const path = modelViewPngPath();
    std::string const tail = "generated/model_view.png";
    ASSERT_GE(path.size(), tail.size());
    EXPECT_EQ(path.substr(path.size() - tail.size()), tail);
}

}  // namespace
}  // namespace unbound::app
