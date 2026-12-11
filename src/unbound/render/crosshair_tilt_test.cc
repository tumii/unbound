/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/crosshair_tilt.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/hud_layout.hpp"

// Test contract for render/crosshair_tilt.hpp: the tilt marks (link, centre tick or X) and the
// max-range drop of an `extend=max_range` line. The half lengths are engineering choices and are
// only checked as "horizontal through the centre" and "symmetric about the centre".
namespace unbound::render {
namespace {

constexpr double k_pi = std::numbers::pi;
constexpr HudPoint k_centre{640.0f, 360.0f};

bool samePoint(HudPoint a, HudPoint b) { return a.x == b.x && a.y == b.y; }

bool hasLink(std::vector<CrosshairSegment> const& marks) {
    // The link is the only segment that ends on the centre without passing through it.
    return !marks.empty() && samePoint(marks.front().to, k_centre);
}

// The centre marks: everything after the link.
std::vector<CrosshairSegment> centreMarks(std::vector<CrosshairSegment> const& marks) {
    return hasLink(marks) ? std::vector<CrosshairSegment>(marks.begin() + 1, marks.end()) : marks;
}

// --- crosshairTiltMarks ---

TEST(CrosshairTiltMarksTest, LinkIsPresentExactlyWhenTheOffsetIsAtLeastOnePx) {
    struct Case {
        float offset;
        bool link;
    };
    for (Case const c : {Case{0.0f, false}, Case{0.99f, false}, Case{-0.99f, false},
                         Case{1.0f, true}, Case{-1.0f, true}, Case{-250.0f, true}}) {
        for (bool const out_of_reach : {false, true}) {
            std::vector<CrosshairSegment> const marks =
                crosshairTiltMarks(k_centre, c.offset, out_of_reach);
            std::size_t const centre_count = out_of_reach ? 2U : 1U;
            EXPECT_EQ(marks.size(), centre_count + (c.link ? 1U : 0U))
                << c.offset << " " << out_of_reach;
            EXPECT_EQ(hasLink(marks), c.link) << c.offset << " " << out_of_reach;
        }
    }
}

TEST(CrosshairTiltMarksTest, LinkRunsFromTheMovedCrosshairToTheCentre) {
    for (float const offset : {1.0f, -1.0f, -250.0f, 40.0f}) {
        std::vector<CrosshairSegment> const marks = crosshairTiltMarks(k_centre, offset, false);
        ASSERT_FALSE(marks.empty());
        EXPECT_TRUE(samePoint(marks.front().from, HudPoint{k_centre.x, k_centre.y + offset}))
            << offset;
        EXPECT_TRUE(samePoint(marks.front().to, k_centre)) << offset;
    }
}

TEST(CrosshairTiltMarksTest, InReachIsOneHorizontalSegmentCentredOnTheCentre) {
    std::vector<CrosshairSegment> const marks = crosshairTiltMarks(k_centre, 0.0f, false);
    ASSERT_EQ(marks.size(), 1U);
    CrosshairSegment const tick = marks[0];
    EXPECT_FLOAT_EQ(tick.from.y, k_centre.y);
    EXPECT_FLOAT_EQ(tick.to.y, k_centre.y);
    EXPECT_GT(std::abs(tick.to.x - tick.from.x), 0.0f);
    EXPECT_FLOAT_EQ((tick.from.x + tick.to.x) / 2.0f, k_centre.x);
}

TEST(CrosshairTiltMarksTest, OutOfReachIsTwoDiagonalsCrossingAtTheCentre) {
    std::vector<CrosshairSegment> const marks = crosshairTiltMarks(k_centre, 0.0f, true);
    ASSERT_EQ(marks.size(), 2U);
    for (CrosshairSegment const& s : marks) {
        // Each diagonal is centred on the centre and runs at 45 degrees.
        EXPECT_FLOAT_EQ((s.from.x + s.to.x) / 2.0f, k_centre.x);
        EXPECT_FLOAT_EQ((s.from.y + s.to.y) / 2.0f, k_centre.y);
        EXPECT_GT(std::abs(s.to.x - s.from.x), 0.0f);
        EXPECT_FLOAT_EQ(std::abs(s.to.x - s.from.x), std::abs(s.to.y - s.from.y));
    }
    // The two diagonals have opposite slopes: an X, not one line twice.
    float const slope_a = (marks[0].to.y - marks[0].from.y) / (marks[0].to.x - marks[0].from.x);
    float const slope_b = (marks[1].to.y - marks[1].from.y) / (marks[1].to.x - marks[1].from.x);
    EXPECT_FLOAT_EQ(slope_a, -slope_b);
}

TEST(CrosshairTiltMarksTest, CentreMarksDoNotMoveWithTheOffset) {
    for (bool const out_of_reach : {false, true}) {
        std::vector<CrosshairSegment> const still =
            centreMarks(crosshairTiltMarks(k_centre, 0.0f, out_of_reach));
        for (float const offset : {0.99f, 1.0f, -1.0f, -250.0f, 300.0f}) {
            std::vector<CrosshairSegment> const moved =
                centreMarks(crosshairTiltMarks(k_centre, offset, out_of_reach));
            ASSERT_EQ(moved.size(), still.size()) << offset;
            for (std::size_t i = 0; i < still.size(); ++i) {
                EXPECT_TRUE(samePoint(moved[i].from, still[i].from)) << offset;
                EXPECT_TRUE(samePoint(moved[i].to, still[i].to)) << offset;
            }
        }
    }
}

// --- crosshairReachDropPx ---

constexpr double k_pitch = 0.1;
constexpr double k_fov = 1.0;
constexpr double k_h = 720.0;

TEST(CrosshairReachDropPxTest, OnTheViewItIsTheTanFormula) {
    for (double const m : {0.05, 0.3}) {
        double const expected = (k_h / 2.0) * std::tan(m) / std::tan(k_fov / 2.0);
        ASSERT_LT(expected, k_h / 2.0);
        EXPECT_NEAR(crosshairReachDropPx(k_pitch, m, k_pitch, k_fov, k_h), expected, 1e-3) << m;
    }
}

TEST(CrosshairReachDropPxTest, ClampsAtHalfTheViewportNearNinetyDegrees) {
    for (double const m : {1.4, k_pi / 2.0 - 1e-4}) {
        EXPECT_NEAR(crosshairReachDropPx(k_pitch, m, k_pitch, k_fov, k_h), k_h / 2.0, 1e-6) << m;
    }
}

TEST(CrosshairReachDropPxTest, ACrosshairRaisedByTheElevationPutsTheEndOnTheCentre) {
    for (double const m : {0.05, 0.3, 0.45}) {
        double const raised = k_pitch + m;
        double const own_offset = crosshairOffsetYPx(raised, k_pitch, k_fov, k_h);
        ASSERT_LT(own_offset, 0.0);
        EXPECT_NEAR(crosshairReachDropPx(raised, m, k_pitch, k_fov, k_h), -own_offset, 1e-6) << m;
    }
}

TEST(CrosshairReachDropPxTest, ZeroElevationGivesZero) {
    EXPECT_NEAR(crosshairReachDropPx(k_pitch, 0.0, k_pitch, k_fov, k_h), 0.0, 1e-9);
    EXPECT_NEAR(crosshairReachDropPx(k_pitch + 0.2, 0.0, k_pitch, k_fov, k_h), 0.0, 1e-9);
}

TEST(CrosshairReachDropPxTest, MonotoneAndNeverNegative) {
    for (double const crosshair : {k_pitch, k_pitch + 0.3, k_pitch - 0.2}) {
        double previous = 0.0;
        for (double m = 0.0; m < k_pi / 2.0; m += 0.01) {
            double const drop = crosshairReachDropPx(crosshair, m, k_pitch, k_fov, k_h);
            EXPECT_GE(drop, 0.0) << crosshair << " " << m;
            EXPECT_GE(drop, previous) << crosshair << " " << m;
            previous = drop;
        }
    }
}

TEST(CrosshairReachDropPxTest, NarrowAndWideFovInsideThePreconditionStayInsideTheViewport) {
    for (double const fov : {1e-3, k_pi - 1e-3}) {
        for (double const m : {0.0, 0.3, 1.5}) {
            double const drop = crosshairReachDropPx(k_pitch, m, k_pitch, fov, k_h);
            EXPECT_TRUE(std::isfinite(drop)) << fov << " " << m;
            EXPECT_GE(drop, 0.0) << fov << " " << m;
            EXPECT_LE(drop, k_h / 2.0 + 1e-9) << fov << " " << m;
        }
    }
}

TEST(CrosshairReachDropPxTest, AZeroHeightViewportGivesZero) {
    EXPECT_NEAR(crosshairReachDropPx(k_pitch, 0.3, k_pitch, k_fov, 0.0), 0.0, 1e-12);
}

// --- crosshairShaftEnd ---

constexpr float k_vh = 720.0f;
constexpr float k_cap = k_crosshair_reach_drop_max_fraction * k_vh;
constexpr float k_short_authored = 46.0f;  // ends above the cap, like a shipped shaft

void expectEnd(float authored, float drop, float to_y, bool capped) {
    CrosshairShaftEnd const end = crosshairShaftEnd(authored, drop, k_vh);
    EXPECT_FLOAT_EQ(end.to_y, to_y) << "authored " << authored << " drop " << drop;
    EXPECT_EQ(end.capped, capped) << "authored " << authored << " drop " << drop;
}

TEST(CrosshairShaftEndTest, ADropAboveTheAuthoredEndKeepsTheAuthoredEnd) {
    static_assert(k_short_authored < k_cap);
    expectEnd(k_short_authored, 0.0f, k_short_authored, false);
    expectEnd(k_short_authored, k_short_authored - 1.0f, k_short_authored, false);
    expectEnd(k_short_authored, k_short_authored, k_short_authored, false);
}

TEST(CrosshairShaftEndTest, ADropBetweenTheAuthoredEndAndTheCapExtendsToTheDrop) {
    expectEnd(k_short_authored, k_short_authored + 1.0f, k_short_authored + 1.0f, false);
    expectEnd(k_short_authored, k_cap - 1.0f, k_cap - 1.0f, false);
    expectEnd(k_short_authored, k_cap, k_cap, false);
}

TEST(CrosshairShaftEndTest, ADropPastTheCapStopsAtTheCapAndIsCapped) {
    expectEnd(k_short_authored, k_cap + 1.0f, k_cap, true);
    expectEnd(k_short_authored, k_vh / 2.0f, k_cap, true);
}

TEST(CrosshairShaftEndTest, TheCapScalesWithTheViewportHeight) {
    CrosshairShaftEnd const small = crosshairShaftEnd(k_short_authored, 10'000.0f, 720.0f);
    CrosshairShaftEnd const large = crosshairShaftEnd(k_short_authored, 10'000.0f, 1080.0f);
    EXPECT_FLOAT_EQ(small.to_y, k_crosshair_reach_drop_max_fraction * 720.0f);
    EXPECT_FLOAT_EQ(large.to_y, k_crosshair_reach_drop_max_fraction * 1080.0f);
    EXPECT_TRUE(small.capped);
    EXPECT_TRUE(large.capped);
}

TEST(CrosshairShaftEndTest, AnAuthoredEndBelowTheCapIsAFloorAndCappedOnlyPastIt) {
    float const authored = k_cap + 20.0f;
    expectEnd(authored, k_cap + 10.0f, authored, false);
    expectEnd(authored, authored, authored, false);
    expectEnd(authored, authored + 1.0f, authored, true);
}

// --- crosshairShaftChevron ---

TEST(CrosshairShaftChevronTest, TwoStrokesMeetAtTheTipFromAboveAsWideAsTheX) {
    constexpr HudPoint k_tip{300.0f, 500.0f};
    std::vector<CrosshairSegment> const chevron = crosshairShaftChevron(k_tip);
    ASSERT_EQ(chevron.size(), 2U);
    for (CrosshairSegment const& s : chevron) {
        EXPECT_TRUE(samePoint(s.to, k_tip));
        EXPECT_LT(s.from.y, k_tip.y);  // above the tip: a downward chevron
        EXPECT_FLOAT_EQ(std::abs(s.from.x - k_tip.x), k_tip.y - s.from.y);  // 45 degrees
    }
    // One stroke on each side of the tip.
    EXPECT_FLOAT_EQ(chevron[0].from.x - k_tip.x, -(chevron[1].from.x - k_tip.x));
    EXPECT_NE(chevron[0].from.x, chevron[1].from.x);
    // As wide as the out-of-reach X.
    std::vector<CrosshairSegment> const x = crosshairTiltMarks(k_tip, 0.0f, true);
    ASSERT_EQ(x.size(), 2U);
    EXPECT_FLOAT_EQ(std::abs(chevron[0].from.x - chevron[1].from.x),
                    std::abs(x[0].to.x - x[0].from.x));
}

}  // namespace
}  // namespace unbound::render
