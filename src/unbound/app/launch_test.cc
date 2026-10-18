#include "src/unbound/app/launch.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "src/unbound/serve/model_shot_spec.hpp"
#include "unbound/common/suit/suit_type.hpp"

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
