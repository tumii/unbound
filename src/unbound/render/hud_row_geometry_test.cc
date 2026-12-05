/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_row_geometry.hpp"

#include <gtest/gtest.h>

#include <cmath>

// hudBarNameFits: a bar shows its name only when name, the least gap and the value fit its width.
namespace unbound::render {
namespace {

TEST(HudBarNameFitsTest, NameGapAndValueExactlyFillingTheBarFits) {
    float const name_w = 40.0f;
    float const value_w = 30.0f;
    float const bar_w = name_w + k_hud_row_caption_min_gap_px + value_w;
    EXPECT_TRUE(hudBarNameFits(bar_w, name_w, value_w));
}

TEST(HudBarNameFitsTest, OneUlpWiderThanTheBarDoesNotFit) {
    float const name_w = 40.0f;
    float const value_w = 30.0f;
    float const bar_w = name_w + k_hud_row_caption_min_gap_px + value_w;
    // One ulp of the bar width: the sum is one ulp wider than the bar.
    EXPECT_FALSE(hudBarNameFits(std::nextafter(bar_w, 0.0f), name_w, value_w));
}

TEST(HudBarNameFitsTest, WithoutAValueTheGapIsIgnored) {
    EXPECT_TRUE(hudBarNameFits(60.0f, 60.0f, 0.0f));
    EXPECT_FALSE(hudBarNameFits(60.0f, std::nextafter(60.0f, 100.0f), 0.0f));
}

TEST(HudBarNameFitsTest, AZeroWidthBarNeverShowsANonEmptyName) {
    EXPECT_FALSE(hudBarNameFits(0.0f, 10.0f, 0.0f));
    EXPECT_FALSE(hudBarNameFits(0.0f, 10.0f, 5.0f));
}

}  // namespace
}  // namespace unbound::render
