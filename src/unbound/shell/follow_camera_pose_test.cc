/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/follow_camera_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/camera_arm.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/death_zoom.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::app {
namespace {

PlayerState agentMoving(std::int64_t from_x, std::int64_t to_x, std::int64_t y) {
    PlayerState agent;
    agent.spawn.agent_id = 1;
    agent.live.body.prev_position = Vec3Point<ExactLength>{
        exactLengthFromMm(from_x), exactLengthFromMm(y), exactLengthFromMm(0)};
    agent.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(to_x), exactLengthFromMm(y), exactLengthFromMm(0)};
    return agent;
}

TEST(FollowCameraPoseTest, FirstPersonSitsAtTheBlendedFeetPlusTheEyeOffsetOfTheLook) {
    GameMap const map = flatFloor();
    PlayerState const agent = agentMoving(-2000, 2000, 1000);
    ui::FollowLook const look{0.7, -0.2};
    CameraPose const pose =
        followCameraPose(agent, ui::FollowView::k_first, look, ThirdPersonRig{}, 1.0, map, 0.25);
    render3d::Vec3 const eye =
        render::firstPersonEyeOffsetMm(agent.spawn.suit_type, look.yaw_rad, look.pitch_rad);
    EXPECT_NEAR(pose.position_mm.x, -1000.0 + eye.x, 1e-9);
    EXPECT_NEAR(pose.position_mm.y, 1000.0 + eye.y, 1e-9);
    EXPECT_NEAR(pose.position_mm.z, eye.z, 1e-9);
    EXPECT_DOUBLE_EQ(pose.yaw_rad, look.yaw_rad);
    EXPECT_DOUBLE_EQ(pose.pitch_rad, look.pitch_rad);
}

TEST(FollowCameraPoseTest, FracSelectsBetweenPreviousAndCurrentFeet) {
    GameMap const map = flatFloor();
    PlayerState const agent = agentMoving(-2000, 2000, 0);
    ui::FollowLook const look;
    auto const x_at = [&](double frac) {
        return followCameraPose(agent, ui::FollowView::k_first, look, ThirdPersonRig{}, 1.0, map,
                                frac)
            .position_mm.x;
    };
    double const eye_x =
        render::firstPersonEyeOffsetMm(agent.spawn.suit_type, look.yaw_rad, look.pitch_rad).x;
    EXPECT_NEAR(x_at(0.0), -2000.0 + eye_x, 1e-9);
    EXPECT_NEAR(x_at(1.0), 2000.0 + eye_x, 1e-9);
}

// On flatFloor nothing solid lies within a short horizontal arm above the agent's head, so the
// eye is the undisturbed desired point.
TEST(FollowCameraPoseTest, ThirdPersonSitsBehindTheHeadingAtTheScaledDistance) {
    GameMap const map = flatFloor();
    PlayerState const agent = agentMoving(0, 0, 0);
    ui::FollowLook const look{0.5, 0.1};
    ThirdPersonRig rig;
    rig.distance_mm = 2000.0;
    rig.side_mm = 0.0;
    for (ui::FollowView const view : {ui::FollowView::k_third, ui::FollowView::k_freelook}) {
        for (double const scale : {1.0, 1.5}) {
            CameraPose const pose = followCameraPose(agent, view, look, rig, scale, map, 1.0);
            double const along = pose.position_mm.x * std::cos(look.yaw_rad) +
                                 pose.position_mm.y * std::sin(look.yaw_rad);
            EXPECT_NEAR(std::hypot(pose.position_mm.x, pose.position_mm.y), rig.distance_mm * scale,
                        1e-6);
            EXPECT_LT(along, 0.0);  // behind
            EXPECT_GT(pose.position_mm.z,
                      render::firstPersonEyeOffsetMm(agent.spawn.suit_type, 0.0, 0.0)
                          .z);  // above the head
            EXPECT_DOUBLE_EQ(pose.yaw_rad, look.yaw_rad);
            EXPECT_DOUBLE_EQ(pose.pitch_rad, look.pitch_rad);
        }
    }
}

TEST(FollowCameraPoseTest, PositiveSideOffsetPutsTheCameraToTheRight) {
    GameMap const map = flatFloor();
    PlayerState const agent = agentMoving(0, 0, 0);
    ui::FollowLook const look{0.0, 0.0};
    ThirdPersonRig rig;
    rig.distance_mm = 2000.0;
    rig.side_mm = 500.0;
    CameraPose const pose =
        followCameraPose(agent, ui::FollowView::k_third, look, rig, 1.0, map, 1.0);
    // Right of heading yaw 0 is (sin 0, -cos 0) = -y.
    EXPECT_LT(pose.position_mm.y, 0.0);
}

// Under convergingGap's ceiling, descending along +x, the feet stand where the ceiling is less
// than the clearance above the eye's height on the body's axis: the pivot itself is not clear, so
// k_first stands at the pivot, behind the eye, and it is exactly firstPersonCameraPositionMm for
// the blended anchor.
TEST(FollowCameraPoseTest, FirstPersonIsFirstPersonCameraPositionUnderADescendingCeiling) {
    GameMap const map = convergingGap();
    ui::FollowLook const look{0.0, 0.0};
    double const h = render::firstPersonEyeOffsetMm(PlayerState{}.spawn.suit_type, 0.0, 0.0).z;
    // convergingGap: ceiling(x) = 5000 * (8000 - x) / 16000.
    auto const feet_x = static_cast<std::int64_t>(std::lround(
        8000.0 - 16000.0 * (h + render::k_first_person_eye_clearance_mm / 3.0) / 5000.0));
    PlayerState const agent = agentMoving(feet_x - 600, feet_x, 0);
    CameraPose const pose =
        followCameraPose(agent, ui::FollowView::k_first, look, ThirdPersonRig{}, 1.0, map, 1.0);
    render3d::Vec3 const anchor{static_cast<double>(feet_x), 0.0, 0.0};
    render3d::Vec3 const expected = render::firstPersonCameraPositionMm(
        map, anchor, agent.spawn.suit_type, look.yaw_rad, look.pitch_rad);
    render3d::Vec3 const eye =
        render::firstPersonEyeOffsetMm(agent.spawn.suit_type, look.yaw_rad, look.pitch_rad);
    ASSERT_LT(expected.x, anchor.x + eye.x) << "premise: the ceiling pulls the camera back";
    EXPECT_EQ(pose.position_mm.x, expected.x);
    EXPECT_EQ(pose.position_mm.y, expected.y);
    EXPECT_EQ(pose.position_mm.z, expected.z);
    EXPECT_DOUBLE_EQ(pose.yaw_rad, look.yaw_rad);
    EXPECT_DOUBLE_EQ(pose.pitch_rad, look.pitch_rad);
}

// The third-person views are still updateThirdPersonCamera against the map.
TEST(FollowCameraPoseTest, ThirdPersonIsTheThirdPersonCameraOnTheMap) {
    GameMap const map = convergingGap();
    PlayerState const agent = agentMoving(0, 0, 0);
    ui::FollowLook const look{0.4, -0.1};
    ThirdPersonRig rig;
    rig.distance_mm = 2500.0;
    rig.side_mm = 300.0;
    double const height_mm =
        static_cast<double>(suit::describe(agent.spawn.suit_type).height.numerical_value_in(mm)) +
        rig.height_above_head_mm;
    render3d::Camera3D cam;
    render::updateThirdPersonCamera(&cam, render3d::Vec3{0.0, 0.0, 0.0}, look.yaw_rad,
                                    look.pitch_rad, rig.distance_mm * 1.5, height_mm, rig.side_mm,
                                    map);
    for (ui::FollowView const view : {ui::FollowView::k_third, ui::FollowView::k_freelook}) {
        CameraPose const pose = followCameraPose(agent, view, look, rig, 1.5, map, 1.0);
        EXPECT_NEAR(pose.position_mm.x, cam.position.x, 1e-9);
        EXPECT_NEAR(pose.position_mm.y, cam.position.y, 1e-9);
        EXPECT_NEAR(pose.position_mm.z, cam.position.z, 1e-9);
        EXPECT_DOUBLE_EQ(pose.yaw_rad, cam.yaw);
        EXPECT_DOUBLE_EQ(pose.pitch_rad, cam.pitch);
    }
}

// --- deathCamClearStart ---

constexpr double k_roof_top_z_mm = 4500.0;

// flatFloor plus a flat roof slab over the origin: 6 m x 6 m, its top at k_roof_top_z_mm.
GameMap floorWithRoof() {
    GameMap map = flatFloor();
    StructurePrimitive roof;
    roof.kind = StructureKind::k_box;
    roof.center_z_mm = k_roof_top_z_mm - 500.0;
    roof.half_x_mm = 3000.0;
    roof.half_y_mm = 3000.0;
    roof.half_z_mm = 500.0;
    map.structures.push_back(roof);
    return map;
}

bool clear(GameMap const& map, Vec3d const& p) {
    return render3d::cameraPointClear(map, render3d::Vec3{p.x, p.y, p.z},
                                      render::k_camera_arm_clearance_mm);
}

double length(Vec3d const& d) { return std::sqrt(dot(d, d)); }

CameraPose pose(double x, double y, double z, double yaw, double pitch) {
    return CameraPose{Vec3d{x, y, z}, yaw, pitch};
}

TEST(DeathCamClearStartTest, AnOpenAirStartIsReturnedUnchanged) {
    GameMap const map = flatFloor();
    CameraPose const start = pose(200.0, -300.0, 1600.0, 0.4, -0.3);
    CameraPose const top = pose(1000.0, 500.0, 6000.0, 1.2, -1.4);
    ASSERT_TRUE(clear(map, start.position_mm)) << "premise";
    ASSERT_TRUE(clear(map, top.position_mm)) << "premise";
    CameraPose const out = deathCamClearStart(map, start, top, maxTerrainHeightMm(map));
    EXPECT_EQ(out.position_mm.x, start.position_mm.x);
    EXPECT_EQ(out.position_mm.y, start.position_mm.y);
    EXPECT_EQ(out.position_mm.z, start.position_mm.z);
    EXPECT_EQ(out.yaw_rad, start.yaw_rad);
    EXPECT_EQ(out.pitch_rad, start.pitch_rad);
}

TEST(DeathCamClearStartTest, AStartUnderARoofMovesAboveItOnTheSegmentKeepingYawAndPitch) {
    GameMap const map = floorWithRoof();
    CameraPose const start = pose(0.0, 0.0, 1600.0, 0.4, 0.0);
    CameraPose const top = pose(500.0, 200.0, 12000.0, 1.2, -1.4);
    ASSERT_TRUE(clear(map, start.position_mm)) << "premise: the start itself is clear";
    CameraPose const out = deathCamClearStart(map, start, top, maxTerrainHeightMm(map));
    EXPECT_GT(out.position_mm.z, k_roof_top_z_mm) << "past the roof";
    EXPECT_LE(out.position_mm.z,
              k_roof_top_z_mm + render::k_camera_arm_clearance_mm + render::k_camera_arm_step_mm)
        << "about one step past the last blocked sample";
    EXPECT_EQ(out.yaw_rad, start.yaw_rad);
    EXPECT_EQ(out.pitch_rad, start.pitch_rad);
    // on the start -> top segment
    Vec3d const seg = top.position_mm - start.position_mm;
    Vec3d const off = out.position_mm - start.position_mm;
    double const t = dot(off, seg) / dot(seg, seg);
    EXPECT_GT(t, 0.0);
    EXPECT_LE(t, 1.0);
    EXPECT_NEAR(length(off - seg * t), 0.0, 1e-6);
}

TEST(DeathCamClearStartTest, EverySampleFromTheMovedStartToTheTopIsClear) {
    GameMap const map = floorWithRoof();
    CameraPose const start = pose(-500.0, 400.0, 1600.0, 0.0, 0.0);
    CameraPose const top = pose(800.0, -600.0, 12000.0, 0.0, -1.4);
    CameraPose const out = deathCamClearStart(map, start, top, maxTerrainHeightMm(map));
    Vec3d const rest = top.position_mm - out.position_mm;
    double const len = length(rest);
    ASSERT_GT(len, 0.0);
    for (double d = 0.0; d < len; d += render::k_camera_arm_step_mm) {
        SCOPED_TRACE(d);
        EXPECT_TRUE(clear(map, out.position_mm + rest * (d / len)));
    }
    EXPECT_TRUE(clear(map, top.position_mm));
}

TEST(DeathCamClearStartTest, AStartInsideTheRoofMovesPastItToo) {
    GameMap const map = floorWithRoof();
    CameraPose const start = pose(0.0, 0.0, k_roof_top_z_mm - 500.0, 0.1, 0.2);
    CameraPose const top = pose(0.0, 0.0, 12000.0, 0.0, -1.4);
    ASSERT_FALSE(clear(map, start.position_mm)) << "premise";
    CameraPose const out = deathCamClearStart(map, start, top, maxTerrainHeightMm(map));
    EXPECT_GT(out.position_mm.z, k_roof_top_z_mm);
    EXPECT_TRUE(clear(map, out.position_mm));
}

// The unit view direction of a pose's yaw and pitch.
Vec3d viewDir(CameraPose const& p) {
    return Vec3d{std::cos(p.pitch_rad) * std::cos(p.yaw_rad),
                 std::cos(p.pitch_rad) * std::sin(p.yaw_rad), std::sin(p.pitch_rad)};
}

// The fraction of `out` along start -> top; EXPECTs it lies on that segment.
double expectOnSegment(CameraPose const& start, CameraPose const& top, CameraPose const& out) {
    Vec3d const seg = top.position_mm - start.position_mm;
    Vec3d const off = out.position_mm - start.position_mm;
    double const t = dot(off, seg) / dot(seg, seg);
    EXPECT_GE(t, 0.0);
    EXPECT_LE(t, 1.0 + 1e-12) << "never beyond top";
    EXPECT_NEAR(length(off - seg * t), 0.0, 1e-6);
    return t;
}

// The distance from `from` of the last blocked sample on from -> to (at multiples of the step,
// and `to`), or a negative value when every sample is clear.
double lastBlockedDistance(GameMap const& map, Vec3d const& from, Vec3d const& to) {
    Vec3d const seg = to - from;
    double const len = length(seg);
    double last = -1.0;
    for (double d = 0.0; d < len; d += render::k_camera_arm_step_mm) {
        if (!clear(map, from + seg * (d / len))) last = d;
    }
    if (!clear(map, to)) last = len;
    return last;
}

// A 3 m thick wall across the x axis: its near face at near_x_mm, from the floor to top_z_mm.
StructurePrimitive wallAcrossX(double near_x_mm, double top_z_mm) {
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = near_x_mm + 1500.0;
    wall.half_x_mm = 1500.0;
    wall.half_y_mm = 5000.0;
    wall.center_z_mm = top_z_mm / 2.0;
    wall.half_z_mm = top_z_mm / 2.0;
    return wall;
}

TEST(DeathCamClearStartTest, AnOpenAirStartFacingANearWallIsReturnedUnchanged) {
    GameMap map = flatFloor();
    map.structures.push_back(wallAcrossX(1000.0, 8000.0));
    map.structure_grid = buildStructureGrid(map.structures);
    CameraPose const start = pose(0.0, 0.0, 1600.0, 0.0, 0.0);
    CameraPose const top = pose(0.0, 0.0, 12000.0, 0.0, -1.4);
    ASSERT_LT(lastBlockedDistance(map, start.position_mm, top.position_mm), 0.0)
        << "premise: the rise line is clear";
    ASSERT_FALSE(clear(map, start.position_mm + viewDir(start) * k_death_cam_view_clear_mm))
        << "premise: the view ahead is blocked";
    CameraPose const out = deathCamClearStart(map, start, top, maxTerrainHeightMm(map));
    EXPECT_EQ(out.position_mm.x, start.position_mm.x);
    EXPECT_EQ(out.position_mm.y, start.position_mm.y);
    EXPECT_EQ(out.position_mm.z, start.position_mm.z);
    EXPECT_EQ(out.yaw_rad, start.yaw_rad);
    EXPECT_EQ(out.pitch_rad, start.pitch_rad);
}

TEST(DeathCamClearStartTest, AMovedStartFacingAWallPastTheRoofRisesUntilItsViewAheadIsClear) {
    GameMap map = floorWithRoof();
    map.structures.push_back(wallAcrossX(1500.0, k_roof_top_z_mm + 3000.0));
    map.structure_grid = buildStructureGrid(map.structures);
    CameraPose const start = pose(0.0, 0.0, 1600.0, 0.0, 0.0);
    CameraPose const top = pose(0.0, 0.0, 12000.0, 0.0, -1.4);
    double const len = length(top.position_mm - start.position_mm);
    double const last = lastBlockedDistance(map, start.position_mm, top.position_mm);
    ASSERT_GE(last, 0.0) << "premise: the roof blocks the rise";
    double const past = std::min(last + render::k_camera_arm_step_mm, len);
    Vec3d const at_past = start.position_mm + (top.position_mm - start.position_mm) * (past / len);
    ASSERT_FALSE(clear(map, at_past + viewDir(start) * k_death_cam_view_clear_mm))
        << "premise: one step past the roof, the view ahead meets the wall";
    CameraPose const out = deathCamClearStart(map, start, top, maxTerrainHeightMm(map));
    double const t = expectOnSegment(start, top, out);
    EXPECT_GE(t * len, past - 1e-6) << "at least one step past the last blocked sample";
    bool const at_top = length(out.position_mm - top.position_mm) < 1e-6;
    EXPECT_TRUE(at_top || clear(map, out.position_mm + viewDir(start) * k_death_cam_view_clear_mm))
        << "the view ahead is clear, or the search reached the top";
    EXPECT_FALSE(at_top) << "the wall ends well below the top, so the search stops short of it";
    EXPECT_EQ(out.yaw_rad, start.yaw_rad);
    EXPECT_EQ(out.pitch_rad, start.pitch_rad);
}

TEST(DeathCamClearStartTest, AViewAheadThatNeverClearsStopsTheStartAtTheTop) {
    GameMap map = floorWithRoof();
    map.structures.push_back(wallAcrossX(1500.0, 40000.0));
    map.structure_grid = buildStructureGrid(map.structures);
    CameraPose const start = pose(0.0, 0.0, 1600.0, 0.0, 0.0);
    CameraPose const top = pose(0.0, 0.0, 12000.0, 0.0, -1.4);
    ASSERT_GE(lastBlockedDistance(map, start.position_mm, top.position_mm), 0.0) << "premise";
    CameraPose const out = deathCamClearStart(map, start, top, maxTerrainHeightMm(map));
    (void)expectOnSegment(start, top, out);
    EXPECT_NEAR(length(out.position_mm - top.position_mm), 0.0, 1e-6);
    EXPECT_EQ(out.yaw_rad, start.yaw_rad);
    EXPECT_EQ(out.pitch_rad, start.pitch_rad);
}

// ubd_skatepark: deaths near each corner and at the centre, at half the highest terrain, with the
// death zoom's start and the map's top view.
TEST(DeathCamClearStartTest, OnTheSkateparkTheRiseFromEveryClearedStartIsClear) {
    GameMap const map = loadMap("maps/ubd_skatepark.map.ubd");
    double const max_terrain = maxTerrainHeightMm(map);
    double const w = map.width_m * 1000.0;
    double const d = map.depth_m * 1000.0;
    CameraPose const top = ui::topViewPose(w, d, max_terrain, 1.0, 16.0 / 9.0);
    for (double const fx : {-0.45, 0.0, 0.45}) {
        for (double const fy : {-0.45, 0.0, 0.45}) {
            if ((fx == 0.0) != (fy == 0.0)) continue;
            double const x = fx * w;
            double const y = fy * d;
            SCOPED_TRACE(testing::Message() << x << "," << y);
            CameraPose const start =
                ui::deathZoomStartPose(Vec3d{x, y, max_terrain / 2.0}, std::atan2(-y, -x));
            CameraPose const out = deathCamClearStart(map, start, top, max_terrain);
            (void)expectOnSegment(start, top, out);
            EXPECT_LT(lastBlockedDistance(map, out.position_mm, top.position_mm), 0.0)
                << "a sample from the result to the top is blocked";
        }
    }
}

TEST(MaxTerrainHeightMmTest, IsTheHighestLayer) {
    EXPECT_NEAR(maxTerrainHeightMm(twoStackedGaps()), 7000.0, 1e-3);
    EXPECT_NEAR(maxTerrainHeightMm(thickSlabWithShaft()), 40'000.0, 1e-3);
}

TEST(MaxTerrainHeightMmTest, IgnoresNanHoles) {
    GameMap map = flatFloor();
    map.layers[0].heights_m[3] = std::numeric_limits<float>::quiet_NaN();
    map.layers[0].heights_m[5] = 2.5f;
    EXPECT_NEAR(maxTerrainHeightMm(map), 2500.0, 1e-3);
}

TEST(MaxTerrainHeightMmTest, NeverBelowZeroAndZeroWithoutHeights) {
    EXPECT_DOUBLE_EQ(maxTerrainHeightMm(GameMap{}), 0.0);
    GameMap sunken = flatFloor();
    for (float& h : sunken.layers[0].heights_m) h = -3.0f;
    EXPECT_DOUBLE_EQ(maxTerrainHeightMm(sunken), 0.0);
}

// A bounded pair 1..2 on a 17x17, 2 m grid: ground 1 m, underside 3 m, a top rising from 4 m
// with x at the samples the pair uses (a square footprint of half side 5.3 m when
// `with_footprint`), and a 20 m top at every other sample.
constexpr std::uint32_t k_bn = 17;
constexpr double k_bcell_mm = 2000.0;
constexpr double k_unused_top_mm = 20'000.0;

void setUnusedTop(GameMap* map, double top_mm) {
    bool const flagged = map->layers[1].pair_bounded;
    map->layers[1].pair_bounded = true;
    for (std::uint32_t iy = 0; iy < k_bn; ++iy) {
        for (std::uint32_t ix = 0; ix < k_bn; ++ix) {
            if (pairSampleInUse(*map, 1, ix, iy)) continue;
            map->layers[2].heights_m[static_cast<std::size_t>(iy) * k_bn + ix] =
                static_cast<float>(top_mm / 1000.0);
        }
    }
    map->layers[1].pair_bounded = flagged;
}

GameMap boundedPairMap(bool with_footprint) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_bn, k_bn, k_bcell_mm);
    map.layers.push_back(map_fixtures_detail::buildLayer(k_bn, k_bn, k_bcell_mm,
                                                         [](double, double) { return 1000.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_bn, k_bn, k_bcell_mm,
                                                         [](double, double) { return 3000.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_bn, k_bn, k_bcell_mm, [](double x, double) { return 4000.0 + 0.1 * (x + 16'000.0); }));
    map.layers[1].pair_bounded = true;
    if (with_footprint) {
        Region r;
        r.shape = RegionShape::k_polygon;
        r.sign = RegionSign::k_solid;
        r.extent = RegionExtent::k_layer_gap;
        r.base_layer = 1;
        r.first_point = 0;
        r.point_count = 4;
        map.region_points = {
            {-5300.0, -5300.0}, {5300.0, -5300.0}, {5300.0, 5300.0}, {-5300.0, 5300.0}};
        map.regions.push_back(r);
    }
    buildRegionIndex(&map);
    setUnusedTop(&map, k_unused_top_mm);
    return map;
}

// The maximum over layer 0 and the pair's samples in use.
double maxInUseMm(GameMap const& map) {
    double best = 0.0;
    for (std::size_t layer = 0; layer < 3; ++layer) {
        for (std::uint32_t iy = 0; iy < k_bn; ++iy) {
            for (std::uint32_t ix = 0; ix < k_bn; ++ix) {
                if (layer > 0 && !pairSampleInUse(map, 1, ix, iy)) continue;
                double const h =
                    map.layers[layer].heights_m[static_cast<std::size_t>(iy) * k_bn + ix] * 1000.0;
                best = std::max(best, h);
            }
        }
    }
    return best;
}

TEST(MaxTerrainHeightMmTest, BoundedPairCountsOnlyItsSamplesInUse) {
    GameMap const map = boundedPairMap(true);
    EXPECT_NEAR(maxTerrainHeightMm(map), maxInUseMm(map), 1e-3);
    EXPECT_LT(maxTerrainHeightMm(map), k_unused_top_mm);
}

TEST(MaxTerrainHeightMmTest, BoundedPairUnusedSamplesDoNotMoveIt) {
    GameMap const map = boundedPairMap(true);
    double const reference = maxTerrainHeightMm(map);
    for (double const top : {90'000.0, std::numeric_limits<double>::quiet_NaN(), -5000.0}) {
        GameMap changed = map;
        setUnusedTop(&changed, top);
        EXPECT_DOUBLE_EQ(maxTerrainHeightMm(changed), reference) << top;
    }
}

TEST(MaxTerrainHeightMmTest, UnusedSamplesCountWithTheFlagOff) {
    GameMap map = boundedPairMap(true);
    map.layers[1].pair_bounded = false;
    EXPECT_NEAR(maxTerrainHeightMm(map), k_unused_top_mm, 1e-3);
}

TEST(MaxTerrainHeightMmTest, BoundedPairWithoutFootprintContributesNothing) {
    EXPECT_NEAR(maxTerrainHeightMm(boundedPairMap(false)), 1000.0, 1e-3);
}

}  // namespace
}  // namespace unbound::app
