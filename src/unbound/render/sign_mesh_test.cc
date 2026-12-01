/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/sign_mesh.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "gtest/gtest.h"

namespace unbound::render {
namespace {

struct Box {
    double u_min = std::numeric_limits<double>::infinity();
    double u_max = -std::numeric_limits<double>::infinity();
    double v_min = std::numeric_limits<double>::infinity();
    double v_max = -std::numeric_limits<double>::infinity();
};

Box boundsOf(std::vector<SignStroke> const& strokes) {
    Box b;
    for (SignStroke const& s : strokes) {
        b.u_min = std::min({b.u_min, s.u0, s.u1});
        b.u_max = std::max({b.u_max, s.u0, s.u1});
        b.v_min = std::min({b.v_min, s.v0, s.v1});
        b.v_max = std::max({b.v_max, s.v0, s.v1});
    }
    return b;
}

std::vector<SignStroke> layout(std::vector<std::string> const& lines, double h) {
    return signStrokes(lines, h);
}

constexpr double k_h = 500.0;

TEST(SignStrokes, OneLetterIsCentredOnOrigin) {
    std::vector<SignStroke> const strokes = layout({"A"}, k_h);
    ASSERT_FALSE(strokes.empty());
    Box const b = boundsOf(strokes);
    EXPECT_NEAR(b.u_min, -b.u_max, 1e-9 * k_h);
    EXPECT_NEAR(b.v_min, -b.v_max, 1e-9 * k_h);
}

TEST(SignStrokes, SecondLineSitsOnePitchBelowTheFirst) {
    std::vector<SignStroke> const one = layout({"A"}, k_h);
    std::vector<SignStroke> const two = layout({"A", "A"}, k_h);
    ASSERT_EQ(two.size(), 2 * one.size());
    double const pitch = k_sign_line_pitch_ratio * k_h;
    // Each line keeps its own shape; the block re-centres, so the top line moves up half a pitch
    // and the bottom one down half a pitch.
    std::size_t above = 0;
    std::size_t below = 0;
    for (SignStroke const& s : two) {
        (s.v0 + s.v1 > 0.0 ? above : below) += 1;
    }
    EXPECT_EQ(above, one.size());
    EXPECT_EQ(below, one.size());
    Box const b1 = boundsOf(one);
    Box const b2 = boundsOf(two);
    EXPECT_NEAR(b2.v_max, b1.v_max + 0.5 * pitch, 1e-9 * k_h);
    EXPECT_NEAR(b2.v_min, b1.v_min - 0.5 * pitch, 1e-9 * k_h);
    EXPECT_NEAR(b2.u_min, b1.u_min, 1e-9 * k_h);
    EXPECT_NEAR(b2.u_max, b1.u_max, 1e-9 * k_h);
}

TEST(SignStrokes, EveryWidthIsTheStrokeRatio) {
    for (SignStroke const& s : layout({"HELLO", "WORLD 42"}, k_h)) {
        EXPECT_NEAR(s.width, k_sign_stroke_ratio * k_h, 1e-9 * k_h);
    }
}

TEST(SignStrokes, CoordinatesScaleWithHeight) {
    std::vector<std::string> const lines = {"SIGN", "TEXT 7"};
    std::vector<SignStroke> const a = layout(lines, k_h);
    std::vector<SignStroke> const b = layout(lines, 2.0 * k_h);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_NEAR(b[i].u0, 2.0 * a[i].u0, 1e-9 * k_h);
        EXPECT_NEAR(b[i].v0, 2.0 * a[i].v0, 1e-9 * k_h);
        EXPECT_NEAR(b[i].u1, 2.0 * a[i].u1, 1e-9 * k_h);
        EXPECT_NEAR(b[i].v1, 2.0 * a[i].v1, 1e-9 * k_h);
        EXPECT_NEAR(b[i].width, 2.0 * a[i].width, 1e-9 * k_h);
    }
}

TEST(SignStrokes, EmptyLineAddsNoStrokeButTakesItsPitch) {
    std::vector<SignStroke> const two = layout({"A", "A"}, k_h);
    std::vector<SignStroke> const gap = layout({"A", "", "A"}, k_h);
    ASSERT_EQ(gap.size(), two.size());
    double const pitch = k_sign_line_pitch_ratio * k_h;
    Box const b2 = boundsOf(two);
    Box const bg = boundsOf(gap);
    EXPECT_NEAR((bg.v_max - bg.v_min) - (b2.v_max - b2.v_min), pitch, 1e-9 * k_h);
}

TEST(SignStrokes, LineOfSpacesAddsNoStroke) {
    EXPECT_EQ(layout({"A", "   "}, k_h).size(), layout({"A"}, k_h).size());
    EXPECT_TRUE(layout({"   "}, k_h).empty());
}

// The documented legibility relation: the clear gap between two letters (advance - cell width -
// stroke width) is wider than the gap between a glyph's centre upright and its side.
TEST(SignStrokes, LetterGapIsWiderThanTheInnerGap) {
    double const letter_gap = k_sign_advance_ratio - k_sign_glyph_aspect - k_sign_stroke_ratio;
    double const inner_gap = k_sign_glyph_aspect / 2.0 - k_sign_stroke_ratio;
    EXPECT_GT(letter_gap, inner_gap);
}

TEST(SignStrokes, NoLinesGiveNoStrokes) { EXPECT_TRUE(layout({}, k_h).empty()); }

TEST(SignStrokes, LongerLineSpansWiderAndStaysCentred) {
    Box const one = boundsOf(layout({"8"}, k_h));
    Box const three = boundsOf(layout({"888"}, k_h));
    double const advance = k_sign_advance_ratio * k_h;
    EXPECT_NEAR((three.u_max - three.u_min) - (one.u_max - one.u_min), 2.0 * advance, 1e-9 * k_h);
    EXPECT_NEAR(three.u_min, -three.u_max, 1e-9 * k_h);
}

TEST(SignDepth, ReliefStaysBelowDepthForEveryHeight) {
    for (double h = 1.0; h <= 1e6; h *= 1.5) {
        EXPECT_GT(signReliefMm(h), 0.0) << h;
        EXPECT_LT(signReliefMm(h), signDepthMm(h)) << h;
    }
}

TEST(SignDepth, SmallSignsGetTheMinimums) {
    EXPECT_EQ(signReliefMm(1.0), k_sign_relief_mm);
    EXPECT_EQ(signDepthMm(1.0), k_sign_depth_mm);
}

TEST(SignDepth, ReliefAndDepthNeverShrinkAndGrowPastTheMinimumsWithHeight) {
    for (double h = 1.0; h <= 1e6; h *= 1.5) {
        EXPECT_LE(signReliefMm(h), signReliefMm(h * 1.5)) << h;
        EXPECT_LE(signDepthMm(h), signDepthMm(h * 1.5)) << h;
        EXPECT_GE(signReliefMm(h), k_sign_relief_mm) << h;
        EXPECT_GE(signDepthMm(h), k_sign_depth_mm) << h;
    }
    double const big = 1e6;
    EXPECT_GT(signReliefMm(big), k_sign_relief_mm);
    EXPECT_GT(signDepthMm(big), k_sign_depth_mm);
    EXPECT_DOUBLE_EQ(signReliefMm(2.0 * big), 2.0 * signReliefMm(big));
    EXPECT_DOUBLE_EQ(signDepthMm(2.0 * big), 2.0 * signDepthMm(big));
}

}  // namespace
}  // namespace unbound::render
