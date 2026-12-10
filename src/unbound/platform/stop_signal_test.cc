/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/platform/stop_signal.hpp"

#include <gtest/gtest.h>

#include <csignal>

namespace unbound::platform {
namespace {

// The flag is process-wide and never cleared, so both checks live in one test: a second test
// could not start from an unset flag.
TEST(StopSignalTest, SigtermAfterInstallRequestsAStopInsteadOfEndingTheProcess) {
    EXPECT_FALSE(stopRequested());
    installStopHandlers();
    ASSERT_EQ(std::raise(SIGTERM), 0);
    EXPECT_TRUE(stopRequested());
    requestStop();
    EXPECT_TRUE(stopRequested());
}

}  // namespace
}  // namespace unbound::platform
