/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/profile_rows.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace unbound::render {
namespace {

profile::ThreadSummary summaryWithScopes() {
    profile::ThreadSummary s;
    s.thread_name = "main";
    s.frames = 4;
    s.scopes.push_back(profile::ScopeSummary{
        .name = "outer",
        .depth = 0,
        .calls = 4,
        .frames_with = 4,
        .total_ns = 0,
        .share = 0.0,
        .per_frame = {
            .mean_us = 1500.0, .p50_us = 0.0, .p95_us = 0.0, .p99_us = 2500.0, .max_us = 3000.0}});
    s.scopes.push_back(profile::ScopeSummary{.name = "inner",
                                             .depth = 2,
                                             .calls = 1,
                                             .frames_with = 1,
                                             .total_ns = 0,
                                             .share = 0.0,
                                             .per_frame = {}});
    return s;
}

TEST(ProfileRowsTest, OneRowPerScopeIndentedByDepth) {
    std::vector<ProfileRow> const rows = profileRows(summaryWithScopes());
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].label, "outer");
    EXPECT_EQ(rows[1].label, "    inner");
}

TEST(ProfileRowsTest, MicrosecondsBecomeMilliseconds) {
    std::vector<ProfileRow> const rows = profileRows(summaryWithScopes());
    ASSERT_FALSE(rows.empty());
    EXPECT_DOUBLE_EQ(rows[0].mean_ms, 1.5);
    EXPECT_DOUBLE_EQ(rows[0].p99_ms, 2.5);
    EXPECT_DOUBLE_EQ(rows[0].max_ms, 3.0);
}

TEST(ProfileRowsTest, InPercentIsShareOfFramesWithTheScope) {
    std::vector<ProfileRow> const rows = profileRows(summaryWithScopes());
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_DOUBLE_EQ(rows[0].in_percent, 100.0);
    EXPECT_DOUBLE_EQ(rows[1].in_percent, 25.0);
}

TEST(ProfileRowsTest, InPercentIsZeroWithoutFrames) {
    profile::ThreadSummary s = summaryWithScopes();
    s.frames = 0;
    for (ProfileRow const& row : profileRows(s)) {
        EXPECT_EQ(row.in_percent, 0.0);
    }
}

TEST(ProfileHeaderTest, ExactString) {
    profile::ThreadSummary s;
    s.thread_name = "main";
    s.frame = {.mean_us = 1500.0, .p50_us = 0.0, .p95_us = 0.0, .p99_us = 2500.0, .max_us = 3004.0};
    s.slow_frames = 2;
    s.over_budget = 1;
    EXPECT_EQ(profileHeader(s),
              "main: mean 1.50 ms, p99 2.50 ms, max 3.00 ms, slow 2, over budget 1");
}

// Standard screens anchor the window to the right edge: the same width and the same right margin.
TEST(ProfileWindowRectTest, StandardScreensKeepTheSameWidthAndRightMargin) {
    ProfileWindowRect const small = profileWindowRect(1280, 720);
    ProfileWindowRect const large = profileWindowRect(1920, 1080);
    EXPECT_FLOAT_EQ(small.w, large.w);
    EXPECT_FLOAT_EQ(1280.0f - (small.x + small.w), 1920.0f - (large.x + large.w));
}

// A screen narrower and shorter than the window clamps x to 0 and shrinks the height to fit.
TEST(ProfileWindowRectTest, ATinyScreenClampsXAndHeight) {
    ProfileWindowRect const r = profileWindowRect(400, 50);
    EXPECT_FLOAT_EQ(r.x, 0.0f);
    EXPECT_GE(r.h, 0.0f);
    EXPECT_LE(r.y + r.h, 50.0f);
}

TEST(ProfileWindowRectTest, StandardRectsLieOnScreenRightOfThePlayerDebugPanel) {
    for (auto const [w, h] : {std::pair{1280, 720}, std::pair{1920, 1080}}) {
        ProfileWindowRect const r = profileWindowRect(w, h);
        EXPECT_GE(r.x, 0.0f);
        EXPECT_GE(r.y, 0.0f);
        EXPECT_LE(r.x + r.w, static_cast<float>(w));
        EXPECT_LE(r.y + r.h, static_cast<float>(h));
        EXPECT_GT(r.x, 480.0f);
    }
}

}  // namespace
}  // namespace unbound::render
