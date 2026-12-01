/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/ui_scale.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

// uiViewport's contract: the scale follows the square root of the reference ratio above it, capped
// by the largest step multiple not above the ratio; the logical size truncates back to the
// drawable and stays at least the reference for every drawable of at least 320x180.
namespace unbound::render {
namespace {

void expectExactRoundTrip(UiViewport const& ui, int w, int h) {
    EXPECT_EQ(static_cast<int>(ui.width * ui.scale), w) << w << "x" << h;
    EXPECT_EQ(static_cast<int>(ui.height * ui.scale), h) << w << "x" << h;
}

TEST(UiViewportTest, SixteenNineSizesFollowTheSquareRootCurveAtNeutral) {
    EXPECT_FLOAT_EQ(uiViewport(1280, 720, k_ui_scale_percent_neutral).scale, 1.0f);
    EXPECT_FLOAT_EQ(uiViewport(1920, 1080, k_ui_scale_percent_neutral).scale, 1.25f);
    EXPECT_FLOAT_EQ(uiViewport(2560, 1440, k_ui_scale_percent_neutral).scale, 1.5f);
    EXPECT_FLOAT_EQ(uiViewport(3840, 2160, k_ui_scale_percent_neutral).scale, 1.75f);
}

TEST(UiViewportTest, AtTheReferenceAPercentAboveNeutralKeepsScaleOne) {
    for (int p : {100, 125, 150, 200}) {
        EXPECT_FLOAT_EQ(uiViewport(1280, 720, p).scale, 1.0f) << p;
    }
}

TEST(UiViewportTest, BetweenStepsRoundsTheScaleDownAndWidensTheLogicalSize) {
    UiViewport const ui = uiViewport(1366, 768, k_ui_scale_percent_neutral);
    EXPECT_FLOAT_EQ(ui.scale, 1.0f);
    EXPECT_FLOAT_EQ(ui.width, 1366.0f);
    EXPECT_FLOAT_EQ(ui.height, 768.0f);
}

TEST(UiViewportTest, TallerOrWiderThanSixteenNineScalesByTheTighterAxis) {
    UiViewport const tall = uiViewport(1280, 1024, k_ui_scale_percent_neutral);
    EXPECT_FLOAT_EQ(tall.scale, 1.0f);
    EXPECT_FLOAT_EQ(tall.width, 1280.0f);
    EXPECT_FLOAT_EQ(tall.height, 1024.0f);
    UiViewport const wide = uiViewport(2560, 1080, k_ui_scale_percent_neutral);
    EXPECT_GE(wide.width, k_ui_reference_width);
    EXPECT_GE(wide.height, k_ui_reference_height);
    expectExactRoundTrip(wide, 2560, 1080);
}

TEST(UiViewportTest, NarrowerThanSixteenNineScalesByTheWidth) {
    UiViewport const ui = uiViewport(1152, 864, k_ui_scale_percent_neutral);
    EXPECT_FLOAT_EQ(ui.scale, 0.75f);
    EXPECT_FLOAT_EQ(ui.width, 1536.0f);
    EXPECT_FLOAT_EQ(ui.height, 1152.0f);
}

TEST(UiViewportTest, BelowTheReferenceScalesDownToKeepTheReferenceSize) {
    UiViewport const half = uiViewport(640, 360, k_ui_scale_percent_neutral);
    EXPECT_FLOAT_EQ(half.scale, 0.5f);
    EXPECT_FLOAT_EQ(half.width, 1280.0f);
    EXPECT_FLOAT_EQ(half.height, 720.0f);
    UiViewport const quarter = uiViewport(320, 180, k_ui_scale_percent_neutral);
    EXPECT_FLOAT_EQ(quarter.scale, 0.25f);
    EXPECT_FLOAT_EQ(quarter.width, 1280.0f);
    EXPECT_FLOAT_EQ(quarter.height, 720.0f);
}

TEST(UiViewportTest, BelowTheClampTheScaleStaysOneStep) {
    UiViewport const ui = uiViewport(100, 100, k_ui_scale_percent_neutral);
    EXPECT_FLOAT_EQ(ui.scale, k_ui_scale_step);
    expectExactRoundTrip(ui, 100, 100);
}

TEST(UiViewportTest, SweepHoldsRoundTripReferenceFloorStepMultipleAndCap) {
    for (int p : {50, 75, 100, 125, 150, 200}) {
        for (int w = 320; w <= 3840; w += 37) {
            for (int h = 180; h <= 2160; h += 23) {
                UiViewport const ui = uiViewport(w, h, p);
                expectExactRoundTrip(ui, w, h);
                EXPECT_GE(ui.width, k_ui_reference_width) << w << "x" << h << " " << p;
                EXPECT_GE(ui.height, k_ui_reference_height) << w << "x" << h << " " << p;
                float const steps = ui.scale / k_ui_scale_step;
                EXPECT_FLOAT_EQ(steps, std::round(steps)) << w << "x" << h;
                EXPECT_GE(ui.scale, k_ui_scale_step);
                float const cap =
                    k_ui_scale_step * static_cast<float>(std::max(1, std::min(w / 320, h / 180)));
                EXPECT_LE(ui.scale, cap) << w << "x" << h << " " << p;
            }
        }
    }
}

TEST(UiViewportTest, ScaleNeverDecreasesWhenASideOrThePercentGrows) {
    for (int p : {50, 75, 100, 125, 150}) {
        for (int w = 320; w <= 3840; w += 37) {
            for (int h = 180; h <= 2160; h += 23) {
                float const s = uiViewport(w, h, p).scale;
                EXPECT_GE(uiViewport(w + 37, h, p).scale, s) << w << "x" << h;
                EXPECT_GE(uiViewport(w, h + 23, p).scale, s) << w << "x" << h;
                EXPECT_GE(uiViewport(w, h, p + 25).scale, s) << w << "x" << h;
            }
        }
    }
}

TEST(UiViewportTest, APercentBelowNeutralShrinksTheScaleAtLargeDrawablesButNotBelowOneStep) {
    for (auto const [w, h] :
         std::vector<std::pair<int, int>>{{1920, 1080}, {2560, 1440}, {3840, 2160}}) {
        EXPECT_LT(uiViewport(w, h, 50).scale, uiViewport(w, h, k_ui_scale_percent_neutral).scale)
            << w << "x" << h;
    }
    EXPECT_GE(uiViewport(1280, 720, 50).scale, k_ui_scale_step);
}

TEST(UiViewportTest, BelowTheReferenceTheScaleIsTheCapAtNeutral) {
    for (auto const [w, h] : std::vector<std::pair<int, int>>{
             {640, 360}, {1152, 864}, {1000, 700}, {1279, 720}, {320, 180}}) {
        float const cap =
            k_ui_scale_step * static_cast<float>(std::max(1, std::min(w / 320, h / 180)));
        EXPECT_FLOAT_EQ(uiViewport(w, h, k_ui_scale_percent_neutral).scale, cap) << w << "x" << h;
    }
}

TEST(UiViewportTest, ScaleNeverDecreasesAcrossEveryPercentUpToTheTop) {
    for (int w = 320; w <= 3840; w += 97) {
        for (int h = 180; h <= 2160; h += 61) {
            float prev = 0.0f;
            for (int p : {50, 75, 100, 125, 150, 200}) {
                float const s = uiViewport(w, h, p).scale;
                EXPECT_GE(s, prev) << w << "x" << h << " " << p;
                prev = s;
            }
        }
    }
}

}  // namespace
}  // namespace unbound::render
