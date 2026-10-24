#include "src/unbound/render/ui_scale.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

// uiViewport's contract: the scale is the largest step multiple not above the reference ratio (at
// least one step), the logical size truncates back to the drawable, and stays at least the
// reference for every drawable of at least 320x180.
namespace unbound::render {
namespace {

void expectExactRoundTrip(UiViewport const& ui, int w, int h) {
    EXPECT_EQ(static_cast<int>(ui.width * ui.scale), w) << w << "x" << h;
    EXPECT_EQ(static_cast<int>(ui.height * ui.scale), h) << w << "x" << h;
}

TEST(UiViewportTest, ExactMultiplesOfTheReferenceScaleByTheMultipleAndKeepTheReferenceSize) {
    for (int n = 1; n <= 3; ++n) {
        int const w = static_cast<int>(k_ui_reference_width) * n;
        int const h = static_cast<int>(k_ui_reference_height) * n;
        UiViewport const ui = uiViewport(w, h);
        EXPECT_FLOAT_EQ(ui.scale, static_cast<float>(n));
        EXPECT_FLOAT_EQ(ui.width, k_ui_reference_width);
        EXPECT_FLOAT_EQ(ui.height, k_ui_reference_height);
    }
}

TEST(UiViewportTest, InStepMultiplesKeepTheReferenceSize) {
    UiViewport const a = uiViewport(1600, 900);
    EXPECT_FLOAT_EQ(a.scale, 1.25f);
    EXPECT_FLOAT_EQ(a.width, 1280.0f);
    EXPECT_FLOAT_EQ(a.height, 720.0f);
    UiViewport const b = uiViewport(1920, 1080);
    EXPECT_FLOAT_EQ(b.scale, 1.5f);
    EXPECT_FLOAT_EQ(b.width, 1280.0f);
    EXPECT_FLOAT_EQ(b.height, 720.0f);
}

TEST(UiViewportTest, BetweenStepsRoundsTheScaleDownAndWidensTheLogicalSize) {
    UiViewport const ui = uiViewport(1366, 768);
    EXPECT_FLOAT_EQ(ui.scale, 1.0f);
    EXPECT_FLOAT_EQ(ui.width, 1366.0f);
    EXPECT_FLOAT_EQ(ui.height, 768.0f);
}

TEST(UiViewportTest, TallerOrWiderThanSixteenNineScalesByTheTighterAxis) {
    UiViewport const tall = uiViewport(1280, 1024);
    EXPECT_FLOAT_EQ(tall.scale, 1.0f);
    EXPECT_FLOAT_EQ(tall.width, 1280.0f);
    EXPECT_FLOAT_EQ(tall.height, 1024.0f);
    UiViewport const wide = uiViewport(2560, 1080);
    EXPECT_FLOAT_EQ(wide.scale, 1.5f);
    EXPECT_GE(wide.width, 2560.0f / 1.5f);
    EXPECT_FLOAT_EQ(wide.height, 720.0f);
    expectExactRoundTrip(wide, 2560, 1080);
}

TEST(UiViewportTest, NarrowerThanSixteenNineScalesByTheWidth) {
    UiViewport const ui = uiViewport(1152, 864);
    EXPECT_FLOAT_EQ(ui.scale, 0.75f);
    EXPECT_FLOAT_EQ(ui.width, 1536.0f);
    EXPECT_FLOAT_EQ(ui.height, 1152.0f);
}

TEST(UiViewportTest, BelowTheReferenceScalesDownToKeepTheReferenceSize) {
    UiViewport const half = uiViewport(640, 360);
    EXPECT_FLOAT_EQ(half.scale, 0.5f);
    EXPECT_FLOAT_EQ(half.width, 1280.0f);
    EXPECT_FLOAT_EQ(half.height, 720.0f);
    UiViewport const quarter = uiViewport(320, 180);
    EXPECT_FLOAT_EQ(quarter.scale, 0.25f);
    EXPECT_FLOAT_EQ(quarter.width, 1280.0f);
    EXPECT_FLOAT_EQ(quarter.height, 720.0f);
}

TEST(UiViewportTest, BelowTheClampTheScaleStaysOneStep) {
    UiViewport const ui = uiViewport(100, 100);
    EXPECT_FLOAT_EQ(ui.scale, k_ui_scale_step);
    expectExactRoundTrip(ui, 100, 100);
}

TEST(UiViewportTest, SweepHoldsRoundTripReferenceFloorStepMultipleAndBound) {
    for (int w = 320; w <= 3840; w += 7) {
        for (int h = 180; h <= 2160; h += 11) {
            UiViewport const ui = uiViewport(w, h);
            expectExactRoundTrip(ui, w, h);
            EXPECT_GE(ui.width, k_ui_reference_width) << w << "x" << h;
            EXPECT_GE(ui.height, k_ui_reference_height) << w << "x" << h;
            float const steps = ui.scale / k_ui_scale_step;
            EXPECT_FLOAT_EQ(steps, std::round(steps)) << w << "x" << h;
            EXPECT_GE(ui.scale, k_ui_scale_step);
            float const bound = std::min(static_cast<float>(w) / k_ui_reference_width,
                                         static_cast<float>(h) / k_ui_reference_height);
            if (bound >= k_ui_scale_step) {
                EXPECT_LE(ui.scale, bound) << w << "x" << h;
                // The largest step multiple not above the bound.
                EXPECT_GT(ui.scale + k_ui_scale_step, bound) << w << "x" << h;
            }
        }
    }
}

TEST(UiViewportTest, ScaleNeverDecreasesWhenEitherSideGrows) {
    for (int w = 320; w <= 3840; w += 7) {
        for (int h = 180; h <= 2160; h += 11) {
            float const s = uiViewport(w, h).scale;
            EXPECT_GE(uiViewport(w + 7, h).scale, s) << w << "x" << h;
            EXPECT_GE(uiViewport(w, h + 11).scale, s) << w << "x" << h;
        }
    }
}

}  // namespace
}  // namespace unbound::render
