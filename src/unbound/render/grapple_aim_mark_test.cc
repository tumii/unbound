/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/grapple_aim_mark.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>

namespace unbound::render {
namespace {

constexpr float k_tol_px = 1e-3f;

struct Centre {
    float x;
    float y;
};

// Inside a 1280x720 viewport, the origin, and off-screen on both sides.
constexpr std::array<Centre, 4> k_centres{
    {{640.0f, 360.0f}, {0.0f, 0.0f}, {-200.0f, -50.0f}, {1500.0f, 900.0f}}};

TEST(GrappleNoAttachMarkLinesTest, EachDiagonalHasTheCentreAsItsMidpoint) {
    for (Centre const c : k_centres) {
        SCOPED_TRACE(testing::Message() << c.x << ", " << c.y);
        for (MarkLine const& l : grappleNoAttachMarkLines(c.x, c.y)) {
            EXPECT_NEAR((l.x0 + l.x1) * 0.5f, c.x, k_tol_px);
            EXPECT_NEAR((l.y0 + l.y1) * 0.5f, c.y, k_tol_px);
        }
    }
}

TEST(GrappleNoAttachMarkLinesTest, EachDiagonalSpansTwiceTheHalfSizeOnBothAxes) {
    float const span = 2.0f * k_grapple_no_attach_mark_half_px;
    for (Centre const c : k_centres) {
        SCOPED_TRACE(testing::Message() << c.x << ", " << c.y);
        for (MarkLine const& l : grappleNoAttachMarkLines(c.x, c.y)) {
            EXPECT_NEAR(std::abs(l.x1 - l.x0), span, k_tol_px);
            EXPECT_NEAR(std::abs(l.y1 - l.y0), span, k_tol_px);
        }
    }
}

TEST(GrappleNoAttachMarkLinesTest, TheDiagonalsArePerpendicular) {
    for (Centre const c : k_centres) {
        SCOPED_TRACE(testing::Message() << c.x << ", " << c.y);
        std::array<MarkLine, 2> const lines = grappleNoAttachMarkLines(c.x, c.y);
        float const dot = (lines[0].x1 - lines[0].x0) * (lines[1].x1 - lines[1].x0) +
                          (lines[0].y1 - lines[0].y0) * (lines[1].y1 - lines[1].y0);
        EXPECT_NEAR(dot, 0.0f, k_tol_px);
    }
}

TEST(GrappleNoAttachMarkLinesTest, TheFirstRunsDownRightAndTheSecondUpRight) {
    for (Centre const c : k_centres) {
        SCOPED_TRACE(testing::Message() << c.x << ", " << c.y);
        std::array<MarkLine, 2> const lines = grappleNoAttachMarkLines(c.x, c.y);
        EXPECT_GT(lines[0].x1, lines[0].x0);
        EXPECT_GT(lines[0].y1, lines[0].y0) << "screen y grows downward";
        EXPECT_GT(lines[1].x1, lines[1].x0);
        EXPECT_LT(lines[1].y1, lines[1].y0);
    }
}

TEST(GrappleNoAttachMarkLinesTest, IsUsableAtCompileTime) {
    constexpr std::array<MarkLine, 2> k_lines = grappleNoAttachMarkLines(10.0f, 20.0f);
    static_assert(k_lines[0].x0 + k_lines[0].x1 == 20.0f);
    SUCCEED();
}

}  // namespace
}  // namespace unbound::render
