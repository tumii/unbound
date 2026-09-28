#include "src/unbound/render/view_cameras.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <utility>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/map_view.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound::render {

namespace {

GameMap makeSquareTestMap() {
    GameMap map;
    map.width_m = 800.0;
    map.depth_m = 800.0;
    map.cell_size_m = 4.0;
    return map;
}

// A large, perfectly flat floor at z = 0 with no regions -- open sky above it
// everywhere, so the spring arm (camera_arm.hpp, resolved internally by
// updateThirdPersonCamera) never shortens the arm for any of the small
// (well under 100 m) offsets these tests use. Matches camera_arm_test.cc's
// own makeFlatMap convention for "clear path" fixtures.
GameMap makeFlatGroundMap() {
    GameMap map;
    double const width_m = 200.0;
    double const depth_m = 200.0;
    double const cell_size_m = 2.0;
    map.width_m = width_m;
    map.depth_m = depth_m;
    map.cell_size_m = cell_size_m;

    MapLayer layer;
    layer.grid_width = static_cast<std::uint32_t>(width_m / cell_size_m) + 1;
    layer.grid_height = static_cast<std::uint32_t>(depth_m / cell_size_m) + 1;
    layer.heights_m.assign(static_cast<std::size_t>(layer.grid_width) * layer.grid_height, 0.0f);
    layer.normals_xyz_m.assign(layer.heights_m.size() * 3, 0.0f);
    for (std::size_t i = 0; i < layer.heights_m.size(); ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(std::move(layer));
    return map;
}

}  // namespace

// -- updateThirdPersonCamera ----------------------------------------------
//
// position_pitch_rad's own contract (view_cameras.hpp): 0.0 reproduces the
// ordinary horizontal-only offset every gameplay caller uses; a negative
// value lifts the arm itself above the target.

class ThirdPersonCameraZeroPositionPitchTest
    : public ::testing::TestWithParam<std::tuple<double, double>> {};

// For any (heading_yaw, dolly_distance_mm), position_pitch_rad == 0.0 places
// the camera exactly at the documented formula: lifted k_third_height_mm
// above the ego, offset backward along -forward(heading_yaw, 0) by the full
// dolly distance -- i.e. purely horizontal, matching every gameplay caller's
// offset before position_pitch_rad existed. view_pitch is set to a value
// distinct from position_pitch_rad to prove the camera's LOOK direction
// (camera.pitch) and the arm's OWN elevation are independent, per the header.
TEST_P(ThirdPersonCameraZeroPositionPitchTest,
       ReproducesTheHorizontalOnlyOffsetForVariousYawAndDistance) {
    auto const [heading_yaw, dolly_distance_mm] = GetParam();
    GameMap const map = makeFlatGroundMap();
    render3d::Vec3 const ego{0.0, 0.0, 0.0};
    double const view_pitch = 0.35;

    render3d::Camera3D camera;
    updateThirdPersonCamera(&camera, ego, heading_yaw, view_pitch, /*position_pitch_rad=*/0.0,
                            dolly_distance_mm, k_third_height_mm, 0.0, map);

    double const expected_x = ego.x - dolly_distance_mm * std::cos(heading_yaw);
    double const expected_y = ego.y - dolly_distance_mm * std::sin(heading_yaw);
    double const expected_z = ego.z + k_third_height_mm;
    EXPECT_NEAR(camera.position.x, expected_x, 1e-6);
    EXPECT_NEAR(camera.position.y, expected_y, 1e-6);
    EXPECT_NEAR(camera.position.z, expected_z, 1e-6);
    // Orientation follows (heading_yaw, view_pitch), never position_pitch_rad.
    EXPECT_DOUBLE_EQ(camera.yaw, heading_yaw);
    EXPECT_DOUBLE_EQ(camera.pitch, view_pitch);
}

INSTANTIATE_TEST_SUITE_P(VariousYawAndDistance, ThirdPersonCameraZeroPositionPitchTest,
                         ::testing::Values(std::make_tuple(0.0, 3000.0),
                                           std::make_tuple(1.5707963267948966, 4000.0),  // pi/2
                                           std::make_tuple(3.14159265358979, 5000.0),    // pi
                                           std::make_tuple(-0.7, 2500.0)));

// A negative position_pitch_rad raises the camera above BOTH the ego and
// where the pitch == 0.0 (horizontal-only) placement would sit -- the
// documented "lift the arm itself above tall geometry" behaviour --while
// leaving the horizontal-offset/orientation formula intact otherwise.
TEST(UpdateThirdPersonCameraTest, NegativePositionPitchRaisesTheCameraAboveTheTarget) {
    GameMap const map = makeFlatGroundMap();
    render3d::Vec3 const ego{0.0, 0.0, 0.0};
    double const heading_yaw = 0.4;
    double const view_pitch = 0.1;
    double const dolly_distance_mm = 4000.0;
    double const position_pitch_rad = -0.6;

    render3d::Camera3D zero_pitch_camera;
    updateThirdPersonCamera(&zero_pitch_camera, ego, heading_yaw, view_pitch, 0.0,
                            dolly_distance_mm, k_third_height_mm, 0.0, map);

    render3d::Camera3D raised_camera;
    updateThirdPersonCamera(&raised_camera, ego, heading_yaw, view_pitch, position_pitch_rad,
                            dolly_distance_mm, k_third_height_mm, 0.0, map);

    EXPECT_GT(raised_camera.position.z, ego.z);
    EXPECT_GT(raised_camera.position.z, zero_pitch_camera.position.z);

    // Matches the documented formula exactly (unclamped: flat, open ground).
    double const expected_z =
        ego.z + k_third_height_mm - dolly_distance_mm * std::sin(position_pitch_rad);
    EXPECT_NEAR(raised_camera.position.z, expected_z, 1e-6);
    // The horizontal offset still keeps its ordinary orientation.
    EXPECT_DOUBLE_EQ(raised_camera.yaw, heading_yaw);
    EXPECT_DOUBLE_EQ(raised_camera.pitch, view_pitch);
}

// PLAN-add-fov: projection (including FOV) is the renderer's own
// responsibility, not this module's -- each update*Camera function must leave
// vertical_fov exactly as it found it.
TEST(UpdateChaseCameraTest, LeavesVerticalFovUntouched) {
    GameMap const map = makeFlatGroundMap();
    render3d::Camera3D camera;
    camera.vertical_fov = 0.123;
    updateChaseCamera(&camera, render3d::Vec3{0.0, 0.0, 0.0}, Slice{}, 3000.0, map);
    EXPECT_DOUBLE_EQ(camera.vertical_fov, 0.123);
}

TEST(UpdateThirdPersonCameraTest, LeavesVerticalFovUntouched) {
    GameMap const map = makeFlatGroundMap();
    render3d::Camera3D camera;
    camera.vertical_fov = 0.123;
    updateThirdPersonCamera(&camera, render3d::Vec3{0.0, 0.0, 0.0}, 0.4, 0.1, 0.0, 4000.0,
                            k_third_height_mm, 0.0, map);
    EXPECT_DOUBLE_EQ(camera.vertical_fov, 0.123);
}

TEST(UpdateFirstPersonCameraTest, LeavesVerticalFovUntouched) {
    render3d::Camera3D camera;
    camera.vertical_fov = 0.123;
    updateFirstPersonCamera(&camera, render3d::Vec3{0.0, 0.0, 0.0}, 1700.0, 0.2, -0.1);
    EXPECT_DOUBLE_EQ(camera.vertical_fov, 0.123);
}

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

// The north-up pin every overview drawer's convention depends on (PLAN-minimap-again): world +y
// must project to screen UP and world +x to screen RIGHT on the map-select camera.
TEST(MakeMapSelectCameraTest, IsNorthUp) {
    GameMap const map = makeSquareTestMap();
    render3d::Camera3D const cam = makeMapSelectCamera(map, 900);
    render3d::CameraBasis const basis = render3d::cameraBasis(cam);
    EXPECT_NEAR(basis.up.x, 0.0, 1e-9);
    EXPECT_NEAR(basis.up.y, 1.0, 1e-9);
    EXPECT_NEAR(basis.up.z, 0.0, 1e-9);
    EXPECT_NEAR(basis.right.x, 1.0, 1e-9);
    EXPECT_NEAR(basis.right.y, 0.0, 1e-9);
    EXPECT_NEAR(basis.right.z, 0.0, 1e-9);
}

TEST(ApplyMapViewTest, IdentityStateReturnsTheFitCameraUnchanged) {
    GameMap const map = makeSquareTestMap();
    render3d::Camera3D const fit = makeMapSelectCamera(map, 900);
    render3d::Camera3D const applied = applyMapView(fit, MapViewState{});
    EXPECT_DOUBLE_EQ(applied.ortho_half_height_mm, fit.ortho_half_height_mm);
    EXPECT_DOUBLE_EQ(applied.position.x, fit.position.x);
    EXPECT_DOUBLE_EQ(applied.position.y, fit.position.y);
    EXPECT_DOUBLE_EQ(applied.position.z, fit.position.z);
    EXPECT_DOUBLE_EQ(applied.yaw, fit.yaw);
    EXPECT_DOUBLE_EQ(applied.pitch, fit.pitch);
}

TEST(ApplyMapViewTest, ZoomTwoHalvesOrthoHeightAndTheFitPositionsXY) {
    GameMap const map = makeSquareTestMap();
    render3d::Camera3D const fit = makeMapSelectCamera(map, 900);
    MapViewState view;
    view.zoom = 2.0;
    view.center_x_mm = 500.0;
    view.center_y_mm = -250.0;
    render3d::Camera3D const applied = applyMapView(fit, view);
    EXPECT_DOUBLE_EQ(applied.ortho_half_height_mm, fit.ortho_half_height_mm / 2.0);
    EXPECT_DOUBLE_EQ(applied.position.x, fit.position.x / 2.0 + 500.0);
    EXPECT_DOUBLE_EQ(applied.position.y, fit.position.y / 2.0 - 250.0);
    EXPECT_DOUBLE_EQ(applied.position.z, fit.position.z);
    EXPECT_DOUBLE_EQ(applied.yaw, fit.yaw);
    EXPECT_DOUBLE_EQ(applied.pitch, fit.pitch);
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

}  // namespace unbound::render
