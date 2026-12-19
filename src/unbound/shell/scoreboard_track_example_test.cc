/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The shipped scoreboard example track parses and holds the scoreboard open inside its on stretch.
#include <gtest/gtest.h>

#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>

#include "src/unbound/shell/camera_track.hpp"

namespace unbound::shell {
namespace {

constexpr char const* k_track_path = "tools/capture/examples/scoreboard.track.ubd";
constexpr std::int64_t k_ms = 1'000'000;

TEST(ScoreboardTrackExampleTest, TheExampleParsesAndShowsTheBoardAtOneSecond) {
    std::ifstream in(k_track_path, std::ios::binary);
    ASSERT_TRUE(in.good()) << k_track_path;
    std::string const text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    CameraTrackParse const p = parseCameraTrack(text);
    ASSERT_TRUE(p.track.has_value()) << p.line << ": " << p.error;
    EXPECT_FALSE(p.track->scoreboard_keys.empty());
    EXPECT_TRUE(trackScoreboardShown(*p.track, 1000 * k_ms));
}

}  // namespace
}  // namespace unbound::shell
