/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/platform/logged_child.hpp"

#include <fcntl.h>
#include <gtest/gtest.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

// platform/logged_child.hpp on POSIX: a polled child whose output lands in a file and whose exit
// code is kept. Every test reaps what it starts, so the checks that no child exists hold in any
// test order.
namespace unbound::platform {
namespace {

constexpr std::chrono::seconds k_give_up_after{10};
constexpr std::chrono::milliseconds k_poll_interval{5};
constexpr int k_signal_exit_base = 128;

// A script that prints `finished` and exits 4 only once the test has created the `go` file.
constexpr char const* k_wait_for_go =
    "while [ ! -e \"$1\" ]; do sleep 0.01; done; echo finished; exit 4";

/// \brief Polls `condition` until it holds or the give-up bound passes; returns whether it held.
template <typename Condition>
bool becomesTrue(Condition condition) {
    auto const deadline = std::chrono::steady_clock::now() + k_give_up_after;
    while (std::chrono::steady_clock::now() < deadline) {
        if (condition()) return true;
        std::this_thread::sleep_for(k_poll_interval);
    }
    return condition();
}

/// \brief Polls `child` until it has exited; false when it still runs at the give-up bound.
bool exits(LoggedChild& child) {
    return becomesTrue([&child] { return !child.running(); });
}

/// \brief The whole content of the file at `path`; empty when it cannot be read.
std::string readFile(std::string const& path) {
    std::ifstream file{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

/// \brief Creates or replaces the file at `path` with `text`.
void writeFile(std::string const& path, std::string const& text) {
    std::ofstream{path, std::ios::binary} << text;
}

/// \brief True when this process has no child, neither running nor waiting to be reaped.
bool hasNoChild() {
    errno = 0;
    return ::waitpid(-1, nullptr, WNOHANG) == -1 && errno == ECHILD;
}

/// \brief Closes this process's stdin for a scope and restores it at the end.
/// \detail While it lives, the next file the process opens becomes its stdin.
class ClosedStdin {
   public:
    ClosedStdin() : m_saved(::dup(STDIN_FILENO)) { ::close(STDIN_FILENO); }
    ClosedStdin(ClosedStdin const&) = delete;
    ClosedStdin& operator=(ClosedStdin const&) = delete;
    ~ClosedStdin() {
        ::close(STDIN_FILENO);
        if (m_saved < 0) return;
        ::dup2(m_saved, STDIN_FILENO);
        ::close(m_saved);
    }

   private:
    int m_saved;
};

/// \brief True when a descriptor of this process refers to the file at `path`.
bool holdsOpen(std::string const& path) {
    for (auto const& entry : std::filesystem::directory_iterator{"/proc/self/fd"}) {
        std::error_code error;
        if (std::filesystem::equivalent(entry.path(), path, error)) return true;
    }
    return false;
}

/// \brief An empty directory per test, holding the log and any file the child and the test share.
class LoggedChildTest : public ::testing::Test {
   protected:
    void SetUp() override {
        std::filesystem::remove_all(m_dir);
        ASSERT_TRUE(std::filesystem::create_directories(m_dir));
    }
    void TearDown() override { std::filesystem::remove_all(m_dir); }

    [[nodiscard]] std::string path(std::string const& name) const { return m_dir + "/" + name; }
    [[nodiscard]] std::string log() const { return path("child.log"); }

    /// \brief Starts a shell running `script`, with the path of the `go` file as its $1.
    [[nodiscard]] std::optional<LoggedChild> spawnScript(std::string const& script) const {
        return spawnLogged("/bin/sh", {"-c", script, "script", path("go")}, log());
    }

   private:
    std::string m_dir = ::testing::TempDir() + "/logged_child_" +
                        ::testing::UnitTest::GetInstance()->current_test_info()->name();
};

TEST_F(LoggedChildTest, StdoutAndStderrBothLandInTheLog) {
    std::optional<LoggedChild> child = spawnScript("echo out; echo err 1>&2");
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    EXPECT_EQ(readFile(log()), "out\nerr\n");
}

TEST_F(LoggedChildTest, ArgumentsReachTheChildUnsplitAndInOrder) {
    std::optional<LoggedChild> child = spawnLogged(
        "/bin/sh", {"-c", "printf '[%s]' \"$@\"", "script", "two words", "", "*"}, log());
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    EXPECT_EQ(readFile(log()), "[two words][][*]");
}

TEST_F(LoggedChildTest, AnExistingLogIsTruncated) {
    writeFile(log(), "output of an earlier run\n");
    std::optional<LoggedChild> child = spawnLogged("/bin/true", {}, log());
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    EXPECT_TRUE(std::filesystem::exists(log()));
    EXPECT_EQ(readFile(log()), "");
}

TEST_F(LoggedChildTest, ABareNameIsLookedUpInPath) {
    std::optional<LoggedChild> child = spawnLogged("sh", {"-c", "exit 0"}, log());
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    EXPECT_EQ(child->exitCode(), std::optional<int>{0});
}

TEST_F(LoggedChildTest, ANameWithASeparatorIsNotLookedUpInPath) {
    EXPECT_FALSE(
        spawnLogged("./unbound-no-such-directory/sh", {"-c", "exit 0"}, log()).has_value());
    EXPECT_TRUE(hasNoChild());
}

TEST_F(LoggedChildTest, AProgramThatCannotBeStartedIsNullopt) {
    std::string const not_executable = path("not_executable");
    writeFile(not_executable, "#!/bin/sh\nexit 0\n");
    EXPECT_FALSE(spawnLogged("unbound-no-such-binary-xyz", {}, log()).has_value());
    EXPECT_FALSE(spawnLogged("/nonexistent/unbound-no-such-binary", {}, log()).has_value());
    EXPECT_FALSE(spawnLogged(not_executable, {}, log()).has_value());
    EXPECT_TRUE(hasNoChild());
}

TEST_F(LoggedChildTest, ALogThatCannotBeOpenedStartsNoChild) {
    std::string const marker = path("marker");
    EXPECT_FALSE(spawnLogged("/bin/sh", {"-c", "echo ran > \"$1\"", "script", marker},
                             path("no_such_directory/child.log"))
                     .has_value());
    EXPECT_TRUE(hasNoChild());
    EXPECT_FALSE(std::filesystem::exists(marker));
}

TEST_F(LoggedChildTest, TheLogIsReadableWhileTheChildRuns) {
    std::optional<LoggedChild> child = spawnScript("echo early; exec sleep 30");
    ASSERT_TRUE(child.has_value());
    EXPECT_TRUE(becomesTrue([this] { return readFile(log()) == "early\n"; }));
    EXPECT_TRUE(child->running());
    child->kill();
}

TEST_F(LoggedChildTest, ExitCodeIsNulloptWhileTheChildRuns) {
    std::optional<LoggedChild> child = spawnScript(k_wait_for_go);
    ASSERT_TRUE(child.has_value());
    EXPECT_TRUE(child->running());
    EXPECT_FALSE(child->exitCode().has_value());
    writeFile(path("go"), "");
    ASSERT_TRUE(exits(*child));
    EXPECT_EQ(child->exitCode(), std::optional<int>{4});
}

TEST_F(LoggedChildTest, ExitCodesAreReportedExactly) {
    for (int const code : {0, 1, 255}) {
        SCOPED_TRACE(code);
        std::optional<LoggedChild> child = spawnScript("exit " + std::to_string(code));
        ASSERT_TRUE(child.has_value());
        ASSERT_TRUE(exits(*child));
        EXPECT_EQ(child->exitCode(), std::optional<int>{code});
    }
}

TEST_F(LoggedChildTest, AnExitedChildIsReapedAndKeepsItsExitCode) {
    std::optional<LoggedChild> child = spawnScript("exit 7");
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    EXPECT_TRUE(hasNoChild());
    EXPECT_EQ(child->exitCode(), std::optional<int>{7});
    EXPECT_FALSE(child->running());
    EXPECT_FALSE(child->running());
    EXPECT_EQ(child->exitCode(), std::optional<int>{7});
}

TEST_F(LoggedChildTest, AChildEndedByASignalReportsTheSignal) {
    std::optional<LoggedChild> child = spawnScript("kill -TERM $$");
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    EXPECT_EQ(child->exitCode(), std::optional<int>{k_signal_exit_base + SIGTERM});
}

TEST_F(LoggedChildTest, AnExitStatusTakenElsewhereLeavesTheExitCodeUnknown) {
    std::optional<LoggedChild> child = spawnScript("exit 0");
    ASSERT_TRUE(child.has_value());
    ASSERT_GT(::waitpid(-1, nullptr, 0), 0);
    EXPECT_FALSE(child->running());
    EXPECT_FALSE(child->exitCode().has_value());
}

TEST_F(LoggedChildTest, KillStopsAndReapsALongChild) {
    std::optional<LoggedChild> child = spawnLogged("/bin/sleep", {"30"}, log());
    ASSERT_TRUE(child.has_value());
    EXPECT_TRUE(child->running());
    child->kill();
    EXPECT_TRUE(hasNoChild());
    EXPECT_FALSE(child->running());
    EXPECT_EQ(child->exitCode(), std::optional<int>{k_signal_exit_base + SIGKILL});
}

TEST_F(LoggedChildTest, KillOnAnExitedChildChangesNothing) {
    std::optional<LoggedChild> child = spawnScript("exit 5");
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    child->kill();
    EXPECT_FALSE(child->running());
    EXPECT_EQ(child->exitCode(), std::optional<int>{5});
}

TEST_F(LoggedChildTest, MovingHandsTheChildOverAndLeavesNothingBehind) {
    std::optional<LoggedChild> child = spawnScript(k_wait_for_go);
    ASSERT_TRUE(child.has_value());
    LoggedChild moved = std::move(*child);
    // NOLINTNEXTLINE(bugprone-use-after-move): the moved-from state is documented
    EXPECT_FALSE(child->running());
    EXPECT_FALSE(child->exitCode().has_value());
    child->kill();
    EXPECT_FALSE(child->exitCode().has_value());
    EXPECT_TRUE(moved.running());
    writeFile(path("go"), "");
    ASSERT_TRUE(exits(moved));
    EXPECT_EQ(moved.exitCode(), std::optional<int>{4});
}

TEST_F(LoggedChildTest, MovingAnExitedChildHandsOverItsExitCode) {
    std::optional<LoggedChild> child = spawnScript("exit 6");
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    LoggedChild const moved = std::move(*child);
    EXPECT_EQ(moved.exitCode(), std::optional<int>{6});
    // NOLINTNEXTLINE(bugprone-use-after-move): the moved-from state is documented
    EXPECT_FALSE(child->exitCode().has_value());
}

TEST_F(LoggedChildTest, MoveAssignmentReleasesTheOldChildAndTracksTheNewOne) {
    std::optional<LoggedChild> target = spawnScript(k_wait_for_go);
    ASSERT_TRUE(target.has_value());
    std::optional<LoggedChild> source =
        spawnLogged("/bin/sh", {"-c", "exit 6"}, path("source.log"));
    ASSERT_TRUE(source.has_value());
    *target = std::move(*source);
    // NOLINTNEXTLINE(bugprone-use-after-move): the moved-from state is documented
    EXPECT_FALSE(source->running());
    EXPECT_FALSE(source->exitCode().has_value());
    ASSERT_TRUE(exits(*target));
    EXPECT_EQ(target->exitCode(), std::optional<int>{6});
    writeFile(path("go"), "");
    EXPECT_TRUE(becomesTrue([this] { return readFile(log()) == "finished\n"; }));
    EXPECT_GT(::waitpid(-1, nullptr, 0), 0);
}

TEST_F(LoggedChildTest, DestroyingARunningChildNeitherStopsNorWaitsForIt) {
    std::optional<LoggedChild> child = spawnScript(k_wait_for_go);
    ASSERT_TRUE(child.has_value());
    child.reset();
    writeFile(path("go"), "");
    EXPECT_TRUE(becomesTrue([this] { return readFile(log()) == "finished\n"; }));
    EXPECT_GT(::waitpid(-1, nullptr, 0), 0);
}

// The map bake's use: a bare program name, polled to a failing exit, its output read afterwards.
TEST_F(LoggedChildTest, AFailingJobReportsItsExitCodeAndItsOutput) {
    std::optional<LoggedChild> child = spawnLogged("sh", {"-c", "echo baking; exit 3"}, log());
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    EXPECT_EQ(child->exitCode(), std::optional<int>{3});
    EXPECT_TRUE(readFile(log()).ends_with("baking\n"));
}

TEST_F(LoggedChildTest, TheChildInheritsNoOtherOpenDescriptor) {
    std::array<int, 2> pipe_ends{};
    ASSERT_EQ(::pipe(pipe_ends.data()), 0);
    std::optional<LoggedChild> child =
        spawnLogged("/bin/sh",
                    {"-c", "if [ -e /proc/$$/fd/$1 ]; then echo inherited; else echo closed; fi",
                     "script", std::to_string(pipe_ends[1])},
                    log());
    ::close(pipe_ends[0]);
    ::close(pipe_ends[1]);
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    EXPECT_EQ(readFile(log()), "closed\n");
}

TEST_F(LoggedChildTest, TheChildsStdinIsEmptyWhateverTheParentsHolds) {
    std::string const input = path("parent_input");
    writeFile(input, "meant for the parent\n");
    ClosedStdin const closed_stdin;
    ASSERT_EQ(::open(input.c_str(), O_RDONLY), STDIN_FILENO);
    std::optional<LoggedChild> child =
        spawnScript("if read -r line; then echo \"read $line\"; else echo end of file; fi");
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    EXPECT_EQ(readFile(log()), "end of file\n");
}

TEST_F(LoggedChildTest, AParentWithoutStdinStillGetsTheOutputAndGivesAnEmptyInput) {
    ClosedStdin const closed_stdin;
    std::optional<LoggedChild> child = spawnScript(
        "echo out; echo err 1>&2; if read -r line; then echo \"read $line\"; else echo end of "
        "file; fi");
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(exits(*child));
    EXPECT_EQ(readFile(log()), "out\nerr\nend of file\n");
}

TEST_F(LoggedChildTest, TheParentKeepsNoDescriptorOnTheLog) {
    std::optional<LoggedChild> child = spawnScript(k_wait_for_go);
    ASSERT_TRUE(child.has_value());
    EXPECT_FALSE(holdsOpen(log()));
    {
        std::ifstream const reader{log()};
        EXPECT_TRUE(holdsOpen(log()));
    }
    writeFile(path("go"), "");
    EXPECT_TRUE(exits(*child));
}

}  // namespace
}  // namespace unbound::platform
