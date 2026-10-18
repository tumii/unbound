#include "src/unbound/platform/process.hpp"

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <cerrno>
#include <chrono>
#include <optional>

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
    // Reaped before return: this process has no child left to wait for.
    errno = 0;
    EXPECT_EQ(::waitpid(-1, nullptr, WNOHANG), -1);
    EXPECT_EQ(errno, ECHILD);
}

TEST(RunAndWaitTest, AMissingExecutableIsNullopt) {
    EXPECT_FALSE(runAndWait("/nonexistent/unbound-no-such-binary", {}, milliseconds{2000}));
}

}  // namespace
}  // namespace unbound::platform
