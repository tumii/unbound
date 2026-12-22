/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_row_scale.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/hud_row_geometry.hpp"

// The bar and weapons row sizes at an element's font=: the row constants scaled, text never below
// the minimum.
namespace unbound::render {
namespace {

// Every size but the two fonts is its constant times `scale`.
void expectUnclampedSizes(HudRowMetrics const& m, float scale) {
    EXPECT_FLOAT_EQ(m.scale, scale);
    EXPECT_FLOAT_EQ(m.bar_h_px, k_hud_row_bar_h_px * scale);
    EXPECT_FLOAT_EQ(m.caption_gap_px, k_hud_row_caption_gap_px * scale);
    EXPECT_FLOAT_EQ(m.value_inset_px, k_hud_row_value_inset_px * scale);
    EXPECT_FLOAT_EQ(m.pitch_px, k_hud_row_pitch_px * scale);
    EXPECT_FLOAT_EQ(m.backdrop_margin_px, k_hud_row_backdrop_margin_px * scale);
}

float rowContentHeight(HudRowMetrics const& m) {
    return m.caption_font_px + m.caption_gap_px + m.bar_h_px;
}

TEST(HudRowMetricsTest, AtFullFontEveryMemberIsExactlyItsConstant) {
    HudRowMetrics const m = hudRowMetrics(k_hud_row_full_font_px);
    EXPECT_EQ(m.scale, 1.0f);
    EXPECT_EQ(m.bar_h_px, k_hud_row_bar_h_px);
    EXPECT_EQ(m.caption_font_px, k_hud_row_caption_font_px);
    EXPECT_EQ(m.caption_gap_px, k_hud_row_caption_gap_px);
    EXPECT_EQ(m.value_font_px, k_hud_row_value_font_px);
    EXPECT_EQ(m.value_inset_px, k_hud_row_value_inset_px);
    EXPECT_EQ(m.pitch_px, k_hud_row_pitch_px);
    EXPECT_EQ(m.backdrop_margin_px, k_hud_row_backdrop_margin_px);
}

TEST(HudRowMetricsTest, AnElementWithoutAFontKeyIsAtFullFont) {
    EXPECT_EQ(HudElement{}.font_px, k_hud_row_full_font_px);
}

TEST(HudRowMetricsTest, AtTwiceTheFullFontEverySizeDoublesTextIncluded) {
    HudRowMetrics const m = hudRowMetrics(2.0f * k_hud_row_full_font_px);
    expectUnclampedSizes(m, 2.0f);
    EXPECT_FLOAT_EQ(m.caption_font_px, 2.0f * k_hud_row_caption_font_px);
    EXPECT_FLOAT_EQ(m.value_font_px, 2.0f * k_hud_row_value_font_px);
}

TEST(HudRowMetricsTest, AtFontTenBothTextsAreAtTheMinimumAndTheRestScales) {
    HudRowMetrics const m = hudRowMetrics(10.0f);
    expectUnclampedSizes(m, 0.625f);
    EXPECT_EQ(m.caption_font_px, k_hud_row_min_text_px);
    EXPECT_EQ(m.value_font_px, k_hud_row_min_text_px);
}

TEST(HudRowMetricsTest, AtFontFourteenOnlyTheValueTextIsAtTheMinimum) {
    HudRowMetrics const m = hudRowMetrics(14.0f);
    expectUnclampedSizes(m, 0.875f);
    EXPECT_FLOAT_EQ(m.caption_font_px, 0.875f * k_hud_row_caption_font_px);
    EXPECT_GT(m.caption_font_px, k_hud_row_min_text_px);
    EXPECT_EQ(m.value_font_px, k_hud_row_min_text_px);
}

TEST(HudRowMetricsTest, ARowFitsItsPitchAtFontTenAndOutgrowsItAtFontEight) {
    HudRowMetrics const fits = hudRowMetrics(10.0f);
    EXPECT_LE(rowContentHeight(fits), fits.pitch_px);
    HudRowMetrics const touches = hudRowMetrics(8.0f);
    EXPECT_GT(rowContentHeight(touches), touches.pitch_px);
}

TEST(WeaponsBackdropHeightTest, AtFullFontEqualsTheBackdropRectForEveryRowCount) {
    HudRect const panel{20.0f, 300.0f, 216.0f, 176.0f};
    for (std::size_t rows = 0; rows <= k_hud_weapons_max_rows; ++rows) {
        EXPECT_FLOAT_EQ(weaponsBackdropHeight(rows, k_hud_row_full_font_px),
                        weaponsBackdropRect(panel, rows).h)
            << rows;
    }
}

TEST(WeaponsBackdropHeightTest, AtFontTenIsTheScaledPitchesPlusBothMargins) {
    HudRowMetrics const m = hudRowMetrics(10.0f);
    for (std::size_t const rows : {std::size_t{1}, k_hud_weapons_max_rows}) {
        EXPECT_FLOAT_EQ(weaponsBackdropHeight(rows, 10.0f),
                        static_cast<float>(rows) * m.pitch_px + 2.0f * m.backdrop_margin_px)
            << rows;
    }
}

TEST(WeaponsBackdropHeightTest, NoRowsIsZeroAtAnyFont) {
    for (float const font_px : {10.0f, 16.0f, 32.0f}) {
        EXPECT_EQ(weaponsBackdropHeight(0, font_px), 0.0f) << font_px;
    }
}

}  // namespace
}  // namespace unbound::render
