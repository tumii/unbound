#include "src/unbound/render/view_cameras.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <tuple>
#include <utility>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/map_view.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"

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

// Projection (including FOV) is the renderer's own responsibility, not this module's -- each
// update*Camera function must leave vertical_fov exactly as it found it.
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
    updateFirstPersonCamera(&camera, render3d::Vec3{0.0, 0.0, 0.0}, suit::SuitType::k_light, 0.2,
                            -0.1);
    EXPECT_DOUBLE_EQ(camera.vertical_fov, 0.123);
}

TEST(MakeMapSelectCameraTest, MapOriginProjectsLeftOfScreenCenterByHalfTheReservedStrip) {
    // The funnel's fixed dialog column (main.cpp) reserves a right-hand strip:
    // the map-select camera must
    // re-center left of true screen-center by half of it, the 3D counterpart of
    // renderer.cpp's makeBirdsEyeCamera shifting its own origin_screen_x.
    GameMap const map = makeSquareTestMap();
    int const window_width = 1600;
    int const window_height = 900;
    render3d::Camera3D const cam = makeMapSelectCamera(map, window_height, 1.0F);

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
    render3d::Camera3D const cam = makeMapSelectCamera(map, 900, 1.0F);
    EXPECT_TRUE(cam.orthographic);
    render3d::CameraBasis const basis = render3d::cameraBasis(cam);
    // Straight down: forward has no horizontal component.
    EXPECT_NEAR(basis.forward.x, 0.0, 1e-9);
    EXPECT_NEAR(basis.forward.y, 0.0, 1e-9);
    EXPECT_LT(basis.forward.z, 0.0);
}

// The north-up pin every overview drawer's convention depends on: world +y must project to screen
// UP and world +x to screen RIGHT on the map-select camera.
TEST(MakeMapSelectCameraTest, IsNorthUp) {
    GameMap const map = makeSquareTestMap();
    render3d::Camera3D const cam = makeMapSelectCamera(map, 900, 1.0F);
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
    render3d::Camera3D const fit = makeMapSelectCamera(map, 900, 1.0F);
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
    render3d::Camera3D const fit = makeMapSelectCamera(map, 900, 1.0F);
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
    // A wide window with nothing reserved: the width axis is already covered by the diagonal-only
    // formula, so the result must be EXACTLY that formula -- no incidental resize for the common
    // case.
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

    render3d::Camera3D const cam = makeMapSelectCamera(map, window_height, 1.0F, window_width);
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

TEST(MakeMapSelectCameraTest, TheWholeMapStaysInsideTheUiScaledUsableStrip) {
    GameMap map;
    map.width_m = 800.0;
    map.depth_m = 800.0;
    map.cell_size_m = 4.0;
    int const window_width = 1800;
    int const window_height = 3000;
    for (float const ui_scale : {1.0F, 1.5F, 2.0F}) {
        render3d::Camera3D const cam =
            makeMapSelectCamera(map, window_height, ui_scale, window_width);
        double const usable_width_px =
            window_width - static_cast<double>(k_funnel_dialog_reserved_width_px) * ui_scale;
        for (double x_m : {-map.width_m / 2.0, map.width_m / 2.0}) {
            render3d::ScreenPoint const sp = render3d::worldToScreen(
                cam, static_cast<double>(window_width), static_cast<double>(window_height),
                render3d::Vec3{x_m * 1000.0, 0.0, 0.0});
            ASSERT_FALSE(sp.behind);
            EXPECT_GE(sp.x, -1e-6) << ui_scale;
            EXPECT_LE(sp.x, usable_width_px + 1e-6) << ui_scale;
        }
    }
}

TEST(MakeMapSelectCameraTest, ALargerUiScaleRecentresFurtherLeft) {
    GameMap const map = makeSquareTestMap();
    int const window_width = 1600;
    int const window_height = 900;
    double previous_x = window_width;
    for (float const ui_scale : {1.0F, 1.5F, 2.0F}) {
        render3d::Camera3D const cam = makeMapSelectCamera(map, window_height, ui_scale);
        render3d::ScreenPoint const sp = render3d::worldToScreen(
            cam, static_cast<double>(window_width), static_cast<double>(window_height),
            render3d::Vec3{0.0, 0.0, 0.0});
        EXPECT_NEAR(sp.x,
                    window_width / 2.0 -
                        static_cast<double>(k_funnel_dialog_reserved_width_px) * ui_scale / 2.0,
                    1e-6)
            << ui_scale;
        EXPECT_LT(sp.x, previous_x);
        previous_x = sp.x;
    }
}

// -- updateThirdPersonCamera: height_mm and side_mm ------------------------

// The pivot is the feet lifted height_mm; the eye is dolly_distance_mm behind along the heading
// and side_mm along the heading's right (sin yaw, -cos yaw, 0); orientation (yaw, view_pitch).
TEST(UpdateThirdPersonCameraTest, HeightAndSidePlaceTheEyeAboveAndBesideTheBackOffset) {
    GameMap const map = makeFlatGroundMap();
    render3d::Vec3 const ego{1000.0, -2000.0, 0.0};
    for (double const heading_yaw : {0.0, 0.9, -2.3}) {
        for (double const side_mm : {-800.0, 0.0, 800.0}) {
            double const height_mm = 2300.0;
            double const dolly_mm = 3000.0;
            render3d::Camera3D camera;
            updateThirdPersonCamera(&camera, ego, heading_yaw, -0.2, 0.0, dolly_mm, height_mm,
                                    side_mm, map);
            double const ex =
                ego.x - dolly_mm * std::cos(heading_yaw) + side_mm * std::sin(heading_yaw);
            double const ey =
                ego.y - dolly_mm * std::sin(heading_yaw) - side_mm * std::cos(heading_yaw);
            EXPECT_NEAR(camera.position.x, ex, 1e-6) << heading_yaw << " " << side_mm;
            EXPECT_NEAR(camera.position.y, ey, 1e-6) << heading_yaw << " " << side_mm;
            EXPECT_NEAR(camera.position.z, ego.z + height_mm, 1e-6);
            EXPECT_DOUBLE_EQ(camera.yaw, heading_yaw);
            EXPECT_DOUBLE_EQ(camera.pitch, -0.2);
        }
    }
}

namespace {

struct PortRig {
    double distance_mm;
    double height_above_head_mm;
    double side_mm;
};

PortRig defaultPort(int port) {
    GameConfig const c{};
    if (port == 1)
        return {c.third_1_distance_m * 1000.0, c.third_1_height_m * 1000.0,
                c.third_1_side_m * 1000.0};
    if (port == 2)
        return {c.third_2_distance_m * 1000.0, c.third_2_height_m * 1000.0,
                c.third_2_side_m * 1000.0};
    return {c.third_3_distance_m * 1000.0, c.third_3_height_m * 1000.0, c.third_3_side_m * 1000.0};
}

// Shortest distance from the ray origin + t*dir (t >= 0) to the segment [a, b], by sampling
// finely then refining -- adequate for the metre-scale geometry here.
double rayToSegmentDistance(render3d::Vec3 o, render3d::Vec3 d, render3d::Vec3 a,
                            render3d::Vec3 b) {
    double best = 1e300;
    for (int i = 0; i <= 400; ++i) {
        double const u = i / 400.0;
        double const px = a.x + (b.x - a.x) * u;
        double const py = a.y + (b.y - a.y) * u;
        double const pz = a.z + (b.z - a.z) * u;
        double const t = std::max(0.0, (px - o.x) * d.x + (py - o.y) * d.y + (pz - o.z) * d.z);
        double const dx = o.x + d.x * t - px;
        double const dy = o.y + d.y * t - py;
        double const dz = o.z + d.z * t - pz;
        best = std::min(best, std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    return best;
}

}  // namespace

// Acceptance criterion 3: for every suit and each default port (GameConfig{}), the camera's
// centre ray at view pitch 0 and +45 deg misses the framed capsule; the body sits below centre
// for port 1, right of it for port 2 and left of it for port 3. The rig maps onto the camera as
// ThirdPersonRig's \detail states: height_mm = suit height + height_above_head_mm, distance at
// the starting dolly scale of 1, side_mm unchanged.
TEST(UpdateThirdPersonCameraTest, DefaultPortsCentreRayMissesEverySuitCapsule) {
    GameMap const map = makeFlatGroundMap();
    render3d::Vec3 const feet{0.0, 0.0, 0.0};
    double const heading_yaw = 0.7;
    for (suit::SuitType const t :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        double const r = static_cast<double>(suit::describe(t).radius.numerical_value_in(mm));
        double const h = static_cast<double>(suit::describe(t).height.numerical_value_in(mm));
        render3d::Vec3 const seg_a{feet.x, feet.y, feet.z + r};
        render3d::Vec3 const seg_b{feet.x, feet.y, feet.z + h - r};
        render3d::Vec3 const centre{feet.x, feet.y, feet.z + h / 2.0};
        for (int port = 1; port <= 3; ++port) {
            PortRig const rig = defaultPort(port);
            for (double const view_pitch : {0.0, std::acos(-1.0) / 4.0}) {
                render3d::Camera3D camera;
                updateThirdPersonCamera(&camera, feet, heading_yaw, view_pitch, 0.0,
                                        rig.distance_mm, h + rig.height_above_head_mm, rig.side_mm,
                                        map);
                render3d::Vec3 const fwd{std::cos(view_pitch) * std::cos(heading_yaw),
                                         std::cos(view_pitch) * std::sin(heading_yaw),
                                         std::sin(view_pitch)};
                EXPECT_GT(rayToSegmentDistance(camera.position, fwd, seg_a, seg_b), r)
                    << "suit " << static_cast<int>(t) << " port " << port << " pitch "
                    << view_pitch;
                if (view_pitch != 0.0) continue;
                double const to_x = centre.x - camera.position.x;
                double const to_y = centre.y - camera.position.y;
                double const to_z = centre.z - camera.position.z;
                double const right = to_x * std::sin(heading_yaw) - to_y * std::cos(heading_yaw);
                if (port == 1) EXPECT_LT(to_z, 0.0) << "suit " << static_cast<int>(t);
                if (port == 2) EXPECT_GT(right, 0.0) << "suit " << static_cast<int>(t);
                if (port == 3) EXPECT_LT(right, 0.0) << "suit " << static_cast<int>(t);
            }
        }
    }
}

// --- firstPersonTiltRad ---------------------------

TEST(FirstPersonTiltRadTest, IsTheClampedPercentOfTheBoardRollKeepingItsSign) {
    for (double const roll : {0.6, -0.6}) {
        EXPECT_EQ(firstPersonTiltRad(roll, 0), 0.0);
        EXPECT_NEAR(firstPersonTiltRad(roll, 33), roll * 33.0 / 100.0, 1e-12);
        EXPECT_NEAR(firstPersonTiltRad(roll, 100), roll, 1e-12);
        EXPECT_EQ(firstPersonTiltRad(roll, -5), firstPersonTiltRad(roll, 0));
        EXPECT_EQ(firstPersonTiltRad(roll, 150), firstPersonTiltRad(roll, 100));
        EXPECT_GT(firstPersonTiltRad(roll, 33) * roll, 0.0);
    }
    EXPECT_EQ(firstPersonTiltRad(0.0, 33), 0.0);
}

TEST(FirstPersonTiltRadTest, GrowsWithThePercent) {
    double prev = firstPersonTiltRad(0.5, 0);
    for (int pct = 10; pct <= 100; pct += 10) {
        double const t = firstPersonTiltRad(0.5, pct);
        EXPECT_GT(t, prev) << pct;
        prev = t;
    }
}

TEST(UpdateFirstPersonCameraTest, PlacesTheCameraRollFree) {
    unbound::render3d::Camera3D cam;
    cam.roll = 0.4;
    updateFirstPersonCamera(&cam, unbound::render3d::Vec3{100.0, 200.0, 0.0},
                            unbound::suit::SuitType::k_medium, 0.3, 0.1);
    EXPECT_EQ(cam.roll, 0.0);
}

// --- firstPersonEyeOffsetMm ---

constexpr std::array<suit::SuitType, 3> k_eye_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

TEST(FirstPersonEyeOffsetMmTest, AtALevelLookIsTheRestEyeAlongTheHeading) {
    using namespace mp_units::si::unit_symbols;
    for (suit::SuitType const suit : k_eye_suits) {
        FrameOffsetMm const e = eyeRestPoint(suitGeometry(suit).body_proportions);
        double const f = static_cast<double>(e.forward.numerical_value_in(mm));
        for (double const yaw : {0.0, 0.8, -2.4}) {
            render3d::Vec3 const o = firstPersonEyeOffsetMm(suit, yaw, 0.0);
            EXPECT_NEAR(o.x, f * std::cos(yaw), 1e-9);
            EXPECT_NEAR(o.y, f * std::sin(yaw), 1e-9);
            EXPECT_NEAR(o.z, eyeHeightMm(suit).numerical_value_in(mm), 1e-9);
        }
    }
}

TEST(FirstPersonEyeOffsetMmTest, IsTheSimulationsEyePointForTheSameLookRelativeToTheFeet) {
    using namespace mp_units::si::unit_symbols;
    for (suit::SuitType const suit : k_eye_suits) {
        PlayerState state;
        state.spawn.suit_type = suit;
        for (double const yaw : {0.0, 1.1, -2.9}) {
            for (double pitch_deg = -89.0; pitch_deg <= 89.0; pitch_deg += 8.9) {
                double const pitch = pitch_deg * std::numbers::pi / 180.0;
                render3d::Vec3 const o = firstPersonEyeOffsetMm(suit, yaw, pitch);
                Vec3<Length> const eye = eyePointForLook(state, yaw, pitch);
                EXPECT_NEAR(o.x, eye.x.numerical_value_in(mm), 1e-6) << yaw << " " << pitch_deg;
                EXPECT_NEAR(o.y, eye.y.numerical_value_in(mm), 1e-6) << yaw << " " << pitch_deg;
                EXPECT_NEAR(o.z, eye.z.numerical_value_in(mm), 1e-6) << yaw << " " << pitch_deg;
            }
        }
    }
}

TEST(UpdateFirstPersonCameraTest, SitsAtTheFeetPlusTheEyeOffsetLookingAlongTheLook) {
    render3d::Vec3 const feet{1200.0, -3400.0, 250.0};
    for (suit::SuitType const suit : k_eye_suits) {
        render3d::Camera3D cam;
        cam.roll = 0.3;
        updateFirstPersonCamera(&cam, feet, suit, 0.6, -1.2);
        render3d::Vec3 const o = firstPersonEyeOffsetMm(suit, 0.6, -1.2);
        EXPECT_NEAR(cam.position.x, feet.x + o.x, 1e-9);
        EXPECT_NEAR(cam.position.y, feet.y + o.y, 1e-9);
        EXPECT_NEAR(cam.position.z, feet.z + o.z, 1e-9);
        EXPECT_DOUBLE_EQ(cam.yaw, 0.6);
        EXPECT_DOUBLE_EQ(cam.pitch, -1.2);
        EXPECT_EQ(cam.roll, 0.0);
    }
}

}  // namespace unbound::render
