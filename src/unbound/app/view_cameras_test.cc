#include "src/unbound/app/view_cameras.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <tuple>

#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render3d/camera3d.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound::app {

using namespace unbound::render;
namespace {

GameMap makeSquareTestMap() {
    GameMap map;
    map.width_m = 800.0;
    map.depth_m = 800.0;
    map.cell_size_m = 4.0;
    return map;
}

}  // namespace

TEST(MakeMapSelectCameraTest, MapOriginProjectsLeftOfScreenCenterByHalfTheReservedStrip) {
    // The funnel's fixed dialog column (main.cpp) reserves a right-hand strip
    // (ISSUES.md, ship-gating playtest 2026-08-09): the map-select camera must
    // re-center left of true screen-center by half of it, the 3D counterpart of
    // renderer.cpp's makeBirdsEyeCamera shifting its own origin_screen_x.
    GameMap const map = makeSquareTestMap();
    int const window_width = 1600;
    int const window_height = 900;
    render3d::Camera3D const cam = makeMapSelectCamera(map, window_height);

    // Orthographic projection: x/y screen position does not depend on depth,
    // so any z projects the map's true (0,0) center the same way.
    render3d::ScreenPoint const origin_sp =
        render3d::worldToScreen(cam, static_cast<double>(window_width),
                                static_cast<double>(window_height), render3d::Vec3{0.0, 0.0, 0.0});
    ASSERT_FALSE(origin_sp.behind);

    double const expected_x =
        window_width / 2.0 - static_cast<double>(k_funnel_dialog_reserved_width_px) / 2.0;
    EXPECT_NEAR(origin_sp.x, expected_x, 1e-6);
    // Only the horizontal axis shifts.
    EXPECT_NEAR(origin_sp.y, window_height / 2.0, 1e-6);
}

TEST(MakeMapSelectCameraTest, StaysOrthographicAndStraightDown) {
    GameMap const map = makeSquareTestMap();
    render3d::Camera3D const cam = makeMapSelectCamera(map, 900);
    EXPECT_TRUE(cam.orthographic);
    render3d::CameraBasis const basis = render3d::cameraBasis(cam);
    // Straight down: forward has no horizontal component.
    EXPECT_NEAR(basis.forward.x, 0.0, 1e-9);
    EXPECT_NEAR(basis.forward.y, 0.0, 1e-9);
    EXPECT_LT(basis.forward.z, 0.0);
}

// orthoHalfHeightMmToFit: the property that matters is "the whole map lands
// inside usable_width_px x window_height_px", for any window size and map
// extent -- not just the specific numbers the other tests happen to use.
class OrthoHalfHeightFitsTest
    : public ::testing::TestWithParam<std::tuple<double, double, double, double>> {};

TEST_P(OrthoHalfHeightFitsTest, WholeMapLandsInsideUsableWidthAndWindowHeight) {
    auto const [map_width_m, map_depth_m, usable_width_px, window_height_px] = GetParam();
    double const fit_margin = 1.2;
    double const half_height_mm = orthoHalfHeightMmToFit(map_width_m, map_depth_m, usable_width_px,
                                                         window_height_px, fit_margin);
    ASSERT_GT(half_height_mm, 0.0);

    // Uniform ortho scale (camera3d.cpp): half_height_mm world-mm spans
    // window_height_px/2 screen-px in EITHER direction, so this is the one
    // conversion factor for both axes.
    double const px_per_mm = (window_height_px * 0.5) / half_height_mm;
    double const map_width_px = map_width_m * 1000.0 * px_per_mm;
    double const map_depth_px = map_depth_m * 1000.0 * px_per_mm;

    // fit_margin only ever makes the box MORE generous (>= 1), so the map's
    // own footprint must land strictly inside the usable area, not just up to
    // some margin-dependent slop.
    EXPECT_LE(map_width_px, usable_width_px + 1e-6);
    EXPECT_LE(map_depth_px, window_height_px + 1e-6);
}

INSTANTIATE_TEST_SUITE_P(VariousWindowsAndMaps, OrthoHalfHeightFitsTest,
                         ::testing::Values(
                             // Square map, a normal reserved strip out of a wide window.
                             std::make_tuple(800.0, 800.0, 1600.0 - 352.0, 900.0),
                             // Square map, a TALL narrow window -- the width axis binds hardest.
                             std::make_tuple(800.0, 800.0, 1200.0 - 352.0, 2000.0),
                             // Wide rectangular map.
                             std::make_tuple(1600.0, 400.0, 1920.0 - 352.0, 1080.0),
                             // Tall rectangular map.
                             std::make_tuple(400.0, 1600.0, 1920.0 - 352.0, 1080.0),
                             // No reservation at all (usable == full width).
                             std::make_tuple(800.0, 800.0, 1600.0, 900.0),
                             // A reservation so large it nearly consumes a small window.
                             std::make_tuple(800.0, 800.0, 40.0, 480.0),
                             // A tiny map in a huge window.
                             std::make_tuple(20.0, 20.0, 3840.0 - 352.0, 2160.0)));

TEST(OrthoHalfHeightMmToFitTest, MatchesTheDiagonalOnlyFormulaWhenWidthIsNotTheBinder) {
    // A wide window with nothing reserved: the width axis was already covered
    // by the diagonal-only formula this function replaces (its own original
    // "any reasonable aspect ratio" claim), so the result must be EXACTLY that
    // formula -- no incidental resize for the common case.
    double const map_width_m = 800.0;
    double const map_depth_m = 800.0;
    double const window_width_px = 1600.0;
    double const window_height_px = 900.0;
    double const fit_margin = 1.2;
    double const diagonal_mm =
        std::sqrt(map_width_m * map_width_m + map_depth_m * map_depth_m) * 1000.0;

    double const half_height_mm = orthoHalfHeightMmToFit(map_width_m, map_depth_m, window_width_px,
                                                         window_height_px, fit_margin);
    EXPECT_NEAR(half_height_mm, diagonal_mm * 0.5 * fit_margin, 1e-6);
}

TEST(OrthoHalfHeightMmToFitTest, GrowsBeyondTheDiagonalFormulaWhenWidthIsTheBinder) {
    // A tall narrow window: the width axis now needs MORE than the
    // diagonal-only formula provides.
    double const map_width_m = 800.0;
    double const map_depth_m = 800.0;
    double const usable_width_px = 400.0;
    double const window_height_px = 2000.0;
    double const fit_margin = 1.2;
    double const diagonal_mm =
        std::sqrt(map_width_m * map_width_m + map_depth_m * map_depth_m) * 1000.0;

    double const half_height_mm = orthoHalfHeightMmToFit(map_width_m, map_depth_m, usable_width_px,
                                                         window_height_px, fit_margin);
    EXPECT_GT(half_height_mm, diagonal_mm * 0.5 * fit_margin);
}

TEST(MakeMapSelectCameraTest, WithWindowWidthTheMapsOwnEdgesLandInsideTheUsableStrip) {
    // The property that matters end-to-end: pass window_width, and the map's
    // farthest corner from the shifted center must still project within the
    // window's LEFT (usable) region -- never past 0 (off the left edge) and
    // never past the reserved strip's boundary on the right.
    GameMap map;
    map.width_m = 800.0;
    map.depth_m = 800.0;
    map.cell_size_m = 4.0;
    int const window_width = 1200;   // width is the binder here
    int const window_height = 2000;  // (tall, narrow window)

    render3d::Camera3D const cam = makeMapSelectCamera(map, window_height, window_width);
    double const usable_width_px =
        window_width - static_cast<double>(k_funnel_dialog_reserved_width_px);

    for (double x_m : {-map.width_m / 2.0, map.width_m / 2.0}) {
        render3d::ScreenPoint const sp = render3d::worldToScreen(
            cam, static_cast<double>(window_width), static_cast<double>(window_height),
            render3d::Vec3{x_m * 1000.0, 0.0, 0.0});
        ASSERT_FALSE(sp.behind);
        EXPECT_GE(sp.x, -1e-6);
        EXPECT_LE(sp.x, usable_width_px + 1e-6);
    }
}

}  // namespace unbound::app
