/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/build_stamp.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string_view>

// The stamped values' shape in the default test configuration. Never compared with the live git
// hash: producing that is the workspace status command's job, not this library's.

namespace unbound::app {
namespace {

TEST(BuildStampTest, CommitIsUnknownOrEightLowercaseHexDigits) {
    std::string_view const commit = buildCommit();
    if (commit == "unknown") return;
    ASSERT_EQ(commit.size(), 8u) << commit;
    EXPECT_TRUE(std::ranges::all_of(commit, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    })) << commit;
}

TEST(BuildStampTest, CommitIsConstantForTheProcess) { EXPECT_EQ(buildCommit(), buildCommit()); }

// The note is whatever the build was configured with (a playtest build may set one in
// .bazelrc.local), so only its stability is checked.
TEST(BuildStampTest, NoteIsConstantForTheProcess) {
    EXPECT_EQ(buildNote(), buildNote());
    EXPECT_EQ(buildNote().data(), buildNote().data());
}

#ifndef _WIN32
TEST(BuildStampTest, OsTagIsLnxOnLinux) {
    static_assert(buildOsTag() == "lnx");
    EXPECT_EQ(buildOsTag(), "lnx");
}
#endif

}  // namespace
}  // namespace unbound::app
