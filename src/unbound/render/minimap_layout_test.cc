#include "src/unbound/render/minimap_layout.hpp"

#include <gtest/gtest.h>

#include "src/unbound/physics/suit.hpp"
#include "src/unbound/render/hud_layout.hpp"

// The pure fit/projection/symbol-size math behind the `minimap` HUD element: fitOverviewView's
// whole-map-vs-range modes, overviewToScreen's affine mapping, overviewViewContains' margin,
// overviewSymbolScale's clamp and overviewSuitRadiusPx's per-suit/per-scale scaling.
namespace unbound::render {
namespace {

// -- fitOverviewView ----------------------------------------------------------

TEST(FitOverviewViewTest, WholeMapFitPicksTheLimitingAxisAndCentresOnTheOriginIgnoringCenterArgs) {
    HudRect rect{0.0f, 0.0f, 300.0f, 100.0f};  // wide rect
    OverviewView const wide =
        fitOverviewView(rect, /*map_width_mm=*/1000.0, /*map_depth_mm=*/2000.0, /*range_m=*/0.0,
                        /*center_x_mm=*/555.0, /*center_y_mm=*/-777.0);
    // w/map_width = 0.3, h/map_depth = 0.05 -> height is the limiting axis.
    EXPECT_DOUBLE_EQ(wide.pixels_per_mm, 100.0 / 2000.0);
    EXPECT_DOUBLE_EQ(wide.center_x_mm, 0.0);
    EXPECT_DOUBLE_EQ(wide.center_y_mm, 0.0);

    HudRect const tall{0.0f, 0.0f, 100.0f, 300.0f};  // tall rect, same map
    OverviewView const from_tall = fitOverviewView(tall, 1000.0, 2000.0, 0.0, 0.0, 0.0);
    // w/map_width = 0.1, h/map_depth = 0.15 -> width is the limiting axis this time.
    EXPECT_DOUBLE_EQ(from_tall.pixels_per_mm, 100.0 / 1000.0);
}

TEST(FitOverviewViewTest, RangeModeUsesRectWidthOverRangeAndKeepsTheGivenCentreUnclamped) {
    HudRect const rect{10.0f, 20.0f, 200.0f, 200.0f};
    OverviewView const view =
        fitOverviewView(rect, /*map_width_mm=*/500.0, /*map_depth_mm=*/500.0, /*range_m=*/100.0,
                        /*center_x_mm=*/999'999.0, /*center_y_mm=*/-999'999.0);
    EXPECT_DOUBLE_EQ(view.pixels_per_mm, 200.0 / (100.0 * 1000.0));
    // Unclamped: a centre far outside the (tiny) map is kept exactly.
    EXPECT_DOUBLE_EQ(view.center_x_mm, 999'999.0);
    EXPECT_DOUBLE_EQ(view.center_y_mm, -999'999.0);
}

// -- overviewToScreen -----------------------------------------------------------

TEST(OverviewToScreenTest, CentreMapsToTheRectCentreAndYIsUnflipped) {
    OverviewView view;
    view.left = 100.0f;
    view.top = 50.0f;
    view.width = 200.0f;
    view.height = 100.0f;
    view.pixels_per_mm = 0.01;
    view.center_x_mm = 500.0;
    view.center_y_mm = -300.0;

    OverviewScreenPoint const at_centre = overviewToScreen(view, 500.0, -300.0);
    EXPECT_FLOAT_EQ(at_centre.x, 200.0f);  // left + width/2
    EXPECT_FLOAT_EQ(at_centre.y, 100.0f);  // top + height/2

    // +x world -> +x screen.
    OverviewScreenPoint const dx = overviewToScreen(view, 1500.0, -300.0);
    EXPECT_FLOAT_EQ(dx.x, 210.0f);  // (1500-500)*0.01 = 10
    EXPECT_FLOAT_EQ(dx.y, 100.0f);

    // +y world -> +y screen (unflipped, the bird's-eye convention).
    OverviewScreenPoint const dy = overviewToScreen(view, 500.0, 700.0);
    EXPECT_FLOAT_EQ(dy.x, 200.0f);
    EXPECT_FLOAT_EQ(dy.y, 110.0f);  // (700-(-300))*0.01 = 10
}

// -- overviewViewContains ---------------------------------------------------------

TEST(OverviewViewContainsTest, InsideJustOutsideAndInsideOnlyThanksToMargin) {
    OverviewView view;
    view.left = 0.0f;
    view.top = 0.0f;
    view.width = 100.0f;
    view.height = 50.0f;

    EXPECT_TRUE(overviewViewContains(view, {50.0f, 25.0f}, /*margin_px=*/0.0f));
    EXPECT_FALSE(overviewViewContains(view, {150.0f, 25.0f}, /*margin_px=*/0.0f));
    // 150 is outside the plain rect (right edge at 100), but within a 60px margin.
    EXPECT_TRUE(overviewViewContains(view, {150.0f, 25.0f}, /*margin_px=*/60.0f));
}

// -- overviewSymbolScale ----------------------------------------------------------

TEST(OverviewSymbolScaleTest, ReferenceSizeGivesScaleOneBelowAndAboveClampToTheDocumentedBounds) {
    OverviewView reference;
    reference.width = k_overview_reference_px;
    reference.height = k_overview_reference_px;
    EXPECT_FLOAT_EQ(overviewSymbolScale(reference), 1.0f);

    OverviewView small;
    small.width = k_overview_reference_px / 2.0f;
    small.height = k_overview_reference_px / 2.0f;
    EXPECT_FLOAT_EQ(overviewSymbolScale(small), k_overview_symbol_scale_min);

    OverviewView large;
    large.width = k_overview_reference_px * 5.0f;
    large.height = k_overview_reference_px * 5.0f;
    EXPECT_FLOAT_EQ(overviewSymbolScale(large), k_overview_symbol_scale_max);
}

// -- overviewSuitRadiusPx ---------------------------------------------------------

TEST(OverviewSuitRadiusPxTest, OrdersLightBelowMediumBelowHeavyAtScaleOne) {
    float const light = overviewSuitRadiusPx(SuitType::k_light, 1.0f);
    float const medium = overviewSuitRadiusPx(SuitType::k_medium, 1.0f);
    float const heavy = overviewSuitRadiusPx(SuitType::k_heavy, 1.0f);
    EXPECT_LT(light, medium);
    EXPECT_LT(medium, heavy);
}

TEST(OverviewSuitRadiusPxTest, IsLinearInScaleForEverySuit) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        float const at_one = overviewSuitRadiusPx(suit, 1.0f);
        float const at_two = overviewSuitRadiusPx(suit, 2.0f);
        EXPECT_FLOAT_EQ(at_two, at_one * 2.0f) << "suit " << static_cast<int>(suit);
    }
}

}  // namespace
}  // namespace unbound::render
