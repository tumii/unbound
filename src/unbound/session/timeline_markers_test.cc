/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/timeline_markers.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "src/unbound/render/timeline_marker.hpp"
#include "src/unbound/replay/highlights.hpp"
#include "unbound/common/units.hpp"

namespace unbound::session {
namespace {

using replay::Highlight;
using replay::HighlightKind;

std::map<std::uint64_t, std::string> const k_names{{1, "ada"}, {2, "bo"}};

Highlight make(HighlightKind kind, std::uint64_t subject, std::uint64_t other,
               std::int32_t distance_mm, std::int32_t count = 1) {
    Highlight h;
    h.kind = kind;
    h.subject = subject;
    h.other = other;
    h.distance_mm = distance_mm;
    h.count = count;
    h.exact = kind != HighlightKind::k_midair_candidate;
    return h;
}

constexpr std::int64_t k_208_s = 208'000'000'000;  // 3:28

TEST(TimelineMarkerLabel, MidairKill) {
    EXPECT_EQ(
        timelineMarkerLabel(make(HighlightKind::k_midair_kill, 1, 2, 90'000), k_names, k_208_s),
        "midair kill  ada -> bo  90 m  @3:28");
}

TEST(TimelineMarkerLabel, MidairCandidate) {
    EXPECT_EQ(timelineMarkerLabel(make(HighlightKind::k_midair_candidate, 2, 1, 42'000), k_names,
                                  k_208_s),
              "midair?  bo -> ada  42 m  @3:28");
}

TEST(TimelineMarkerLabel, Capture) {
    EXPECT_EQ(timelineMarkerLabel(make(HighlightKind::k_capture, 1, 0, 0), k_names, k_208_s),
              "capture  ada  @3:28");
}

TEST(TimelineMarkerLabel, MultiKill) {
    EXPECT_EQ(timelineMarkerLabel(make(HighlightKind::k_multi_kill, 2, 0, 0, 3), k_names, k_208_s),
              "3x kill  bo  @3:28");
}

TEST(TimelineMarkerLabel, LongPass) {
    EXPECT_EQ(timelineMarkerLabel(make(HighlightKind::k_long_pass, 1, 0, 25'000), k_names, k_208_s),
              "pass  ada  25 m  @3:28");
}

TEST(TimelineMarkerLabel, MissingIdPrintsHashId) {
    EXPECT_EQ(timelineMarkerLabel(make(HighlightKind::k_midair_kill, 7, 2, 10'000), k_names, 0),
              "midair kill  #7 -> bo  10 m  @0:00");
    EXPECT_EQ(timelineMarkerLabel(make(HighlightKind::k_capture, 42, 0, 0), {}, 0),
              "capture  #42  @0:00");
}

Highlight denial(HighlightKind kind, std::uint64_t subject, std::uint64_t other,
                 std::int32_t margin_ms) {
    Highlight h = make(kind, subject, other, 0);
    h.margin_ms = margin_ms;
    return h;
}

TEST(TimelineMarkerLabel, FlagDenial) {
    EXPECT_EQ(
        timelineMarkerLabel(denial(HighlightKind::k_flag_denial, 1, 2, 120), k_names, k_208_s),
        "denied  ada -> bo  120 ms  @3:28");
}

TEST(TimelineMarkerLabel, ClutchReturn) {
    EXPECT_EQ(
        timelineMarkerLabel(denial(HighlightKind::k_clutch_return, 2, 1, 45), k_names, k_208_s),
        "clutch return  bo -> ada  45 ms  @3:28");
}

TEST(TimelineMarkerLabel, DenialKindsPrintMissingIdsAsHashId) {
    EXPECT_EQ(timelineMarkerLabel(denial(HighlightKind::k_flag_denial, 9, 2, 5), k_names, 0),
              "denied  #9 -> bo  5 ms  @0:00");
    EXPECT_EQ(timelineMarkerLabel(denial(HighlightKind::k_clutch_return, 1, 11, 5), k_names, 0),
              "clutch return  ada -> #11  5 ms  @0:00");
}

TEST(TimelineMarkerLabel, DistanceRoundsHalfUp) {
    EXPECT_EQ(timelineMarkerLabel(make(HighlightKind::k_long_pass, 1, 0, 1499), k_names, 0),
              "pass  ada  1 m  @0:00");
    EXPECT_EQ(timelineMarkerLabel(make(HighlightKind::k_long_pass, 1, 0, 1500), k_names, 0),
              "pass  ada  2 m  @0:00");
}

TEST(TimelineMarkerLabel, ClockIsTruncatedMinutesAndTwoDigitSeconds) {
    Highlight const h = make(HighlightKind::k_capture, 1, 0, 0);
    EXPECT_EQ(timelineMarkerLabel(h, k_names, 0), "capture  ada  @0:00");
    EXPECT_EQ(timelineMarkerLabel(h, k_names, 59'999'000'000), "capture  ada  @0:59");
    EXPECT_EQ(timelineMarkerLabel(h, k_names, 61'999'000'000), "capture  ada  @1:01");
}

TEST(TimelineMarkerLabel, NegativeOffsetPrintsZeroClock) {
    EXPECT_EQ(timelineMarkerLabel(make(HighlightKind::k_capture, 1, 0, 0), k_names, -5'000'000'000),
              "capture  ada  @0:00");
}

TEST(TimelineMarkersFor, EmptyHighlightsGiveNoMarkers) {
    EXPECT_TRUE(timelineMarkersFor({}, k_names, 0).empty());
}

TEST(TimelineMarkersFor, OneMarkerPerHighlightInOrderWithKindTimesAndLabel) {
    constexpr std::int64_t k_rec_start = 1'000'000'000;
    std::vector<Highlight> hs{
        make(HighlightKind::k_long_pass, 1, 0, 30'000),
        make(HighlightKind::k_midair_candidate, 2, 1, 5'000),
        make(HighlightKind::k_capture, 1, 0, 0),
        make(HighlightKind::k_midair_kill, 1, 2, 60'000),
        make(HighlightKind::k_multi_kill, 2, 0, 0, 2),
    };
    for (std::size_t i = 0; i < hs.size(); ++i) {
        auto const base = static_cast<std::int64_t>(i + 2) * 10'000'000'000;
        hs[i].start = fromNanos(base);
        hs[i].time = fromNanos(base + 1'500'000'000);
    }
    std::vector<TimelineMarkerKind> const kinds{
        TimelineMarkerKind::k_long_pass, TimelineMarkerKind::k_midair,
        TimelineMarkerKind::k_capture, TimelineMarkerKind::k_midair,
        TimelineMarkerKind::k_multi_kill};

    auto const markers = timelineMarkersFor(hs, k_names, k_rec_start);
    ASSERT_EQ(markers.size(), hs.size());
    for (std::size_t i = 0; i < hs.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(markers[i].kind, kinds[i]);
        EXPECT_EQ(markers[i].time_ns, toNanos(hs[i].time));
        EXPECT_EQ(markers[i].start_ns, toNanos(hs[i].start));
        EXPECT_EQ(markers[i].exact, hs[i].exact);
        EXPECT_EQ(markers[i].label,
                  timelineMarkerLabel(hs[i], k_names, toNanos(hs[i].start) - k_rec_start));
    }
}

TEST(TimelineMarkersFor, ExactComesFromTheHighlightNotTheKind) {
    std::vector<Highlight> hs{make(HighlightKind::k_midair_kill, 1, 2, 1000),
                              make(HighlightKind::k_midair_candidate, 1, 2, 1000)};
    hs[0].exact = false;
    hs[1].exact = true;
    auto const markers = timelineMarkersFor(hs, k_names, 0);
    ASSERT_EQ(markers.size(), 2U);
    EXPECT_FALSE(markers[0].exact);
    EXPECT_TRUE(markers[1].exact);
    EXPECT_EQ(markers[0].kind, TimelineMarkerKind::k_midair);
    EXPECT_EQ(markers[1].kind, TimelineMarkerKind::k_midair);
}

TEST(TimelineMarkersFor, BothFlagDenialKindsMapToTheFlagDenialMarker) {
    constexpr std::int64_t k_rec_start = 1'000'000'000;
    std::vector<Highlight> hs{denial(HighlightKind::k_flag_denial, 1, 2, 120),
                              denial(HighlightKind::k_clutch_return, 2, 1, 45)};
    hs[0].start = fromNanos(3'000'000'000);
    hs[0].time = fromNanos(5'000'000'000);
    hs[1].start = fromNanos(6'000'000'000);
    hs[1].time = fromNanos(8'000'000'000);
    auto const markers = timelineMarkersFor(hs, k_names, k_rec_start);
    ASSERT_EQ(markers.size(), 2U);
    for (std::size_t i = 0; i < hs.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(markers[i].kind, TimelineMarkerKind::k_flag_denial);
        EXPECT_EQ(markers[i].time_ns, toNanos(hs[i].time));
        EXPECT_EQ(markers[i].start_ns, toNanos(hs[i].start));
        EXPECT_TRUE(markers[i].exact);
        EXPECT_EQ(markers[i].label,
                  timelineMarkerLabel(hs[i], k_names, toNanos(hs[i].start) - k_rec_start));
    }
}

}  // namespace
}  // namespace unbound::session
