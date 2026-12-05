/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/platform/process.hpp"

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <optional>
#include <thread>
#include <utility>

// platform/process.hpp's runAndWait on POSIX: the child's exit code, nullopt for a timeout (the
// child killed and reaped) or for a child that cannot be started.
namespace unbound::platform {
namespace {

using std::chrono::milliseconds;

TEST(RunAndWaitTest, ReturnsTheChildsExitCode) {
    EXPECT_EQ(runAndWait("/bin/sh", {"-c", "exit 3"}, milliseconds{5000}), std::optional<int>{3});
    EXPECT_EQ(runAndWait("/bin/sh", {"-c", "exit 0"}, milliseconds{5000}), std::optional<int>{0});
}

TEST(RunAndWaitTest, ATimedOutChildIsKilledAndReaped) {
    auto const start = std::chrono::steady_clock::now();
    std::optional<int> const code = runAndWait("/bin/sh", {"-c", "sleep 5"}, milliseconds{200});
    auto const elapsed = std::chrono::steady_clock::now() - start;
    EXPECT_FALSE(code.has_value());
    EXPECT_LT(elapsed, std::chrono::seconds{2});
    errno = 0;
    EXPECT_EQ(::waitpid(-1, nullptr, WNOHANG), -1);
    EXPECT_EQ(errno, ECHILD);
}

TEST(RunAndWaitTest, AMissingExecutableIsNullopt) {
    EXPECT_FALSE(runAndWait("/nonexistent/unbound-no-such-binary", {}, milliseconds{2000}));
}

// spawnTracked / TrackedChild on POSIX: a child this process owns, polled with running() and
// stopped with terminate() or kill(). Every test reaps what it starts, so the reap check above
// sees no leftover child whatever the test order.

// Polls `child.running()` until it is false or `bound` passes; returns whether it turned false.
bool stopsWithin(TrackedChild& child, milliseconds bound) {
    auto const deadline = std::chrono::steady_clock::now() + bound;
    while (std::chrono::steady_clock::now() < deadline) {
        if (!child.running()) return true;
        std::this_thread::sleep_for(milliseconds{5});
    }
    return !child.running();
}

TEST(SpawnTrackedTest, AMissingExecutableIsNullopt) {
    EXPECT_FALSE(spawnTracked("/nonexistent/unbound-no-such-binary", {}).has_value());
}

TEST(SpawnTrackedTest, PidIsPositive) {
    std::optional<TrackedChild> child = spawnTracked("/bin/true", {});
    ASSERT_TRUE(child.has_value());
    EXPECT_GT(child->pid(), 0u);
    EXPECT_TRUE(stopsWithin(*child, milliseconds{5000}));
}

TEST(SpawnTrackedTest, AShortChildStopsRunningAndStaysStopped) {
    std::optional<TrackedChild> child = spawnTracked("/bin/true", {});
    ASSERT_TRUE(child.has_value());
    EXPECT_TRUE(stopsWithin(*child, milliseconds{5000}));
    EXPECT_FALSE(child->running());
    EXPECT_FALSE(child->running());
}

TEST(SpawnTrackedTest, TerminateStopsALongChild) {
    std::optional<TrackedChild> child = spawnTracked("/bin/sleep", {"30"});
    ASSERT_TRUE(child.has_value());
    EXPECT_TRUE(child->running());
    child->terminate();
    EXPECT_TRUE(stopsWithin(*child, milliseconds{5000}));
    child->kill();  // a no-op once stopped; reaps for certain if terminate did not
}

TEST(SpawnTrackedTest, KillStopsAChildThatIgnoresTerminateAtOnce) {
    std::optional<TrackedChild> child = spawnTracked("/bin/sh", {"-c", "trap '' TERM; sleep 30"});
    ASSERT_TRUE(child.has_value());
    std::this_thread::sleep_for(milliseconds{200});  // let the shell install its trap
    child->terminate();
    std::this_thread::sleep_for(milliseconds{200});
    EXPECT_TRUE(child->running());
    child->kill();
    EXPECT_FALSE(child->running());
}

TEST(SpawnTrackedTest, TerminateAndKillOnAnExitedChildDoNothing) {
    std::optional<TrackedChild> child = spawnTracked("/bin/true", {});
    ASSERT_TRUE(child.has_value());
    ASSERT_TRUE(stopsWithin(*child, milliseconds{5000}));
    child->terminate();
    child->kill();
    EXPECT_FALSE(child->running());
}

TEST(SpawnTrackedTest, AMovedFromObjectTracksNothingAndTheMovedToOneTracksTheChild) {
    std::optional<TrackedChild> child = spawnTracked("/bin/sleep", {"30"});
    ASSERT_TRUE(child.has_value());
    std::uint64_t const pid = child->pid();
    TrackedChild moved = std::move(*child);
    // NOLINTNEXTLINE(bugprone-use-after-move): the moved-from state is documented
    EXPECT_FALSE(child->running());
    EXPECT_EQ(moved.pid(), pid);
    EXPECT_TRUE(moved.running());
    child->kill();  // stops nothing
    EXPECT_TRUE(moved.running());
    moved.kill();
    EXPECT_FALSE(moved.running());
}

}  // namespace
}  // namespace unbound::platform
