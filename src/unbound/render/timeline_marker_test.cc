/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/timeline_marker.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace unbound {
namespace {

// A bar from x 100 of width 1000 over 0..1000 ns: a marker at t ns sits at x 100 + t.
constexpr std::int64_t k_start = 0;
constexpr std::int64_t k_end = 1000;
constexpr float k_bar_x = 100.0F;
constexpr float k_bar_w = 1000.0F;

TimelineMarker at(std::int64_t time_ns) {
    TimelineMarker m;
    m.time_ns = time_ns;
    m.start_ns = time_ns;
    return m;
}

std::optional<std::size_t> hit(std::vector<TimelineMarker> const& markers, float cursor_x) {
    return markerUnderCursor(markers, k_start, k_end, k_bar_x, k_bar_w, cursor_x);
}

TEST(MarkerUnderCursor, EmptyListHitsNothing) { EXPECT_EQ(hit({}, 300.0F), std::nullopt); }

TEST(MarkerUnderCursor, CursorExactlyOnMarkerHitsIt) {
    EXPECT_EQ(hit({at(100), at(500)}, 600.0F), std::optional<std::size_t>{1});
}

TEST(MarkerUnderCursor, HitRadiusIsInclusive) {
    std::vector<TimelineMarker> const markers{at(400)};
    EXPECT_EQ(hit(markers, 500.0F + k_marker_hit_px), std::optional<std::size_t>{0});
    EXPECT_EQ(hit(markers, 500.0F - k_marker_hit_px), std::optional<std::size_t>{0});
}

TEST(MarkerUnderCursor, JustBeyondHitRadiusHitsNothing) {
    std::vector<TimelineMarker> const markers{at(400)};
    EXPECT_EQ(hit(markers, 500.0F + k_marker_hit_px + 0.01F), std::nullopt);
    EXPECT_EQ(hit(markers, 500.0F - k_marker_hit_px - 0.01F), std::nullopt);
}

TEST(MarkerUnderCursor, NearerOfTwoInReachWins) {
    std::vector<TimelineMarker> const markers{at(400), at(404)};  // x 500 and 504
    EXPECT_EQ(hit(markers, 503.0F), std::optional<std::size_t>{1});
    EXPECT_EQ(hit(markers, 501.0F), std::optional<std::size_t>{0});
}

TEST(MarkerUnderCursor, EquidistantTieGoesToLowerIndex) {
    EXPECT_EQ(hit({at(400), at(404)}, 502.0F), std::optional<std::size_t>{0});
    EXPECT_EQ(hit({at(404), at(400)}, 502.0F), std::optional<std::size_t>{0});
    EXPECT_EQ(hit({at(400), at(400)}, 500.0F), std::optional<std::size_t>{0});
}

TEST(MarkerUnderCursor, MarkersOutsideRangeClampToBarEnds) {
    std::vector<TimelineMarker> const markers{at(-5000), at(9000)};
    EXPECT_EQ(hit(markers, k_bar_x), std::optional<std::size_t>{0});
    EXPECT_EQ(hit(markers, k_bar_x + k_bar_w), std::optional<std::size_t>{1});
}

TEST(MarkerUnderCursor, EmptyOrReversedRangeHitsNothing) {
    std::vector<TimelineMarker> const markers{at(500)};
    EXPECT_EQ(markerUnderCursor(markers, 500, 500, k_bar_x, k_bar_w, k_bar_x), std::nullopt);
    EXPECT_EQ(markerUnderCursor(markers, 1000, 0, k_bar_x, k_bar_w, k_bar_x), std::nullopt);
    EXPECT_EQ(markerUnderCursor(markers, 1000, 0, k_bar_x, k_bar_w, 600.0F), std::nullopt);
}

TEST(MarkerUnderCursor, ZeroWidthBarPutsEveryMarkerAtBarX) {
    std::vector<TimelineMarker> const markers{at(900), at(100)};
    EXPECT_EQ(markerUnderCursor(markers, k_start, k_end, k_bar_x, 0.0F, k_bar_x),
              std::optional<std::size_t>{0});
    EXPECT_EQ(markerUnderCursor(markers, k_start, k_end, k_bar_x, 0.0F, 1000.0F), std::nullopt);
}

}  // namespace
}  // namespace unbound
