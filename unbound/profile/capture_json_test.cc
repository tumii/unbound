/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/profile/capture_json.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace unbound::profile {
namespace {

std::string readFile(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

ThreadCapture budgetedCapture() {
    return ThreadCapture{
        .thread_name = "sim",
        .budget_ns = 1000,
        .frames = {
            FrameRecord{.start_ns = 1000,
                        .duration_ns = 2000,
                        .scopes = {{"a", 1000, 600, 0}, {"b", 1100, 200, 1}}},
            FrameRecord{.start_ns = 4000, .duration_ns = 4000, .scopes = {{"a", 4000, 1000, 0}}},
        }};
}

TEST(JsonEscapedTest, PlainTextUnchanged) {
    EXPECT_EQ(jsonEscaped("sim.step_world 1"), "sim.step_world 1");
}

TEST(JsonEscapedTest, QuoteBackslashAndControlBytesEscaped) {
    EXPECT_EQ(jsonEscaped("a\"b"), "a\\\"b");
    EXPECT_EQ(jsonEscaped("a\\b"), "a\\\\b");
    EXPECT_EQ(jsonEscaped("a\nb"), "a\\u000ab");
    EXPECT_EQ(jsonEscaped(std::string_view("a\x01"
                                           "b")),
              "a\\u0001b");
}

TEST(JsonEscapedTest, Utf8BytesUnchanged) {
    EXPECT_EQ(jsonEscaped("caf\xc3\xa9 \xe2\x82\xac"), "caf\xc3\xa9 \xe2\x82\xac");
}

TEST(SummaryJsonTest, ExactStringWithBudget) {
    std::vector<ThreadCapture> const t = {budgetedCapture()};
    EXPECT_EQ(summaryJson("src", t),
              R"({"source":"src","threads":[{"name":"sim","frames":2,"budget_us":1.0,)"
              R"("over_budget":2,"slow_frames":0,)"
              R"("frame_us":{"mean":3.0,"p50":2.0,"p95":4.0,"p99":4.0,"max":4.0},"scopes":[)"
              R"({"name":"a","depth":0,"calls":2,"frames_with":2,"total_us":1.6,"share":0.2667,)"
              R"("per_frame_us":{"mean":0.8,"p50":0.6,"p95":1.0,"p99":1.0,"max":1.0}},)"
              R"({"name":"b","depth":1,"calls":1,"frames_with":1,"total_us":0.2,"share":0.0333,)"
              R"("per_frame_us":{"mean":0.2,"p50":0.2,"p95":0.2,"p99":0.2,"max":0.2}}]}]})"
              "\n");
}

TEST(SummaryJsonTest, ExactStringWithoutBudget) {
    std::vector<ThreadCapture> const t = {
        ThreadCapture{.thread_name = "main",
                      .budget_ns = std::nullopt,
                      .frames = {FrameRecord{.start_ns = 0, .duration_ns = 1000, .scopes = {}}}}};
    EXPECT_EQ(summaryJson("src", t),
              R"({"source":"src","threads":[{"name":"main","frames":1,"budget_us":null,)"
              R"("over_budget":0,"slow_frames":0,)"
              R"("frame_us":{"mean":1.0,"p50":1.0,"p95":1.0,"p99":1.0,"max":1.0},"scopes":[]}]})"
              "\n");
}

TEST(SummaryJsonTest, NoCapturesAndEscapedSource) {
    EXPECT_EQ(summaryJson("a\"b", {}), "{\"source\":\"a\\\"b\",\"threads\":[]}\n");
}

TEST(TraceEventJsonTest, ExactStringForTwoCaptures) {
    std::vector<ThreadCapture> const t = {
        ThreadCapture{.thread_name = "sim",
                      .budget_ns = 1000,
                      .frames = {FrameRecord{
                          .start_ns = 5000, .duration_ns = 1234, .scopes = {{"a", 5500, 250, 0}}}}},
        ThreadCapture{.thread_name = "main",
                      .budget_ns = std::nullopt,
                      .frames = {FrameRecord{.start_ns = 2000, .duration_ns = 1000, .scopes = {}}}},
    };
    EXPECT_EQ(traceEventJson(t),
              R"({"displayTimeUnit":"ms","traceEvents":[)"
              R"({"name":"thread_name","ph":"M","pid":1,"tid":1,"args":{"name":"sim"}},)"
              R"({"name":"frame","ph":"X","pid":1,"tid":1,"ts":3.000,"dur":1.234},)"
              R"({"name":"a","ph":"X","pid":1,"tid":1,"ts":3.500,"dur":0.250},)"
              R"({"name":"thread_name","ph":"M","pid":1,"tid":2,"args":{"name":"main"}},)"
              R"({"name":"frame","ph":"X","pid":1,"tid":2,"ts":0.000,"dur":1.000}]})"
              "\n");
}

TEST(TraceEventJsonTest, CaptureWithoutFramesGivesOnlyMetadata) {
    std::vector<ThreadCapture> const t = {
        ThreadCapture{.thread_name = "idle", .budget_ns = std::nullopt, .frames = {}}};
    EXPECT_EQ(traceEventJson(t),
              R"({"displayTimeUnit":"ms","traceEvents":[)"
              R"({"name":"thread_name","ph":"M","pid":1,"tid":1,"args":{"name":"idle"}}]})"
              "\n");
}

TEST(TraceEventJsonTest, NoCaptures) {
    EXPECT_EQ(traceEventJson({}), "{\"displayTimeUnit\":\"ms\",\"traceEvents\":[]}\n");
}

TEST(WriteCaptureTest, FreshNestedDirGetsBothFiles) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "write_capture_fresh" / "a" / "b";
    std::filesystem::remove_all(dir);
    std::vector<ThreadCapture> const t = {budgetedCapture()};
    ASSERT_TRUE(writeCapture(dir, "src", t));
    EXPECT_EQ(readFile(dir / "trace.json"), traceEventJson(t));
    EXPECT_EQ(readFile(dir / "summary.json"), summaryJson("src", t));
}

TEST(WriteCaptureTest, ParentIsRegularFileFails) {
    std::filesystem::path const base =
        std::filesystem::path(::testing::TempDir()) / "write_capture_file";
    std::filesystem::create_directories(base);
    std::filesystem::path const file = base / "plain";
    {
        std::ofstream(file) << "x";
    }
    std::vector<ThreadCapture> const t = {budgetedCapture()};
    EXPECT_FALSE(writeCapture(file / "out", "src", t));
}

}  // namespace
}  // namespace unbound::profile
