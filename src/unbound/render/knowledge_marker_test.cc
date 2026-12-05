/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/knowledge_marker.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

namespace unbound::render {
namespace {

std::vector<BoxCorner> const k_fill_order{BoxCorner::k_top_left, BoxCorner::k_bottom_left,
                                          BoxCorner::k_bottom_right, BoxCorner::k_top_right};

TEST(KnowledgeCornersTest, ZeroOrNegativeQuartersDrawNoCorner) {
    EXPECT_TRUE(knowledgeCorners(0).empty());
    EXPECT_TRUE(knowledgeCorners(-1).empty());
    EXPECT_TRUE(knowledgeCorners(-100).empty());
}

TEST(KnowledgeCornersTest, OneToFourQuartersDrawThePrefixOfTheFillOrder) {
    for (int q = 1; q <= 4; ++q) {
        std::vector<BoxCorner> const expected(k_fill_order.begin(), k_fill_order.begin() + q);
        EXPECT_EQ(knowledgeCorners(q), expected) << q;
    }
}

TEST(KnowledgeCornersTest, AboveFourDrawsAllFour) {
    EXPECT_EQ(knowledgeCorners(5), k_fill_order);
    EXPECT_EQ(knowledgeCorners(1000), k_fill_order);
}

TEST(MarkerBoxTest, ALongVerticalSegmentGetsAHalfWidthFromItsLength) {
    float const length = 10.0f * k_marker_half_width_min_px / k_marker_half_width_frac;
    MarkerBox const box = markerBox(100.0f, 400.0f, 100.0f, 400.0f - length);
    float const half = k_marker_half_width_frac * length;
    EXPECT_FLOAT_EQ(box.min_x, 100.0f - half);
    EXPECT_FLOAT_EQ(box.max_x, 100.0f + half);
    EXPECT_FLOAT_EQ(box.min_y, 400.0f - length);
    EXPECT_FLOAT_EQ(box.max_y, 400.0f);
}

TEST(MarkerBoxTest, AShortSegmentGetsTheMinimumHalfWidth) {
    MarkerBox const box = markerBox(50.0f, 60.0f, 50.0f, 59.0f);
    EXPECT_FLOAT_EQ(box.max_x - box.min_x, 2.0f * k_marker_half_width_min_px);
    EXPECT_FLOAT_EQ((box.min_x + box.max_x) / 2.0f, 50.0f);
    EXPECT_FLOAT_EQ(box.min_y, 59.0f);
    EXPECT_FLOAT_EQ(box.max_y, 60.0f);
}

TEST(MarkerBoxTest, ADegenerateSegmentStillGivesAWideBox) {
    MarkerBox const box = markerBox(5.0f, 5.0f, 5.0f, 5.0f);
    EXPECT_LT(box.min_x, box.max_x);
    EXPECT_LE(box.min_y, box.max_y);
}

TEST(MarkerBoxTest, ABaseAboveTheTopOnScreenStillSpansMinToMaxY) {
    MarkerBox const box = markerBox(0.0f, 10.0f, 0.0f, 300.0f);
    EXPECT_FLOAT_EQ(box.min_y, 10.0f);
    EXPECT_FLOAT_EQ(box.max_y, 300.0f);
}

TEST(MarkerBoxTest, ASlantedSegmentIsCentredOnItsMidpointXAndSizedByItsEuclideanLength) {
    MarkerBox const box = markerBox(0.0f, 0.0f, 300.0f, 400.0f);
    EXPECT_FLOAT_EQ((box.min_x + box.max_x) / 2.0f, 150.0f);
    float const half = std::max(k_marker_half_width_min_px, k_marker_half_width_frac * 500.0f);
    EXPECT_FLOAT_EQ(box.max_x - box.min_x, 2.0f * half);
}

}  // namespace
}  // namespace unbound::render
