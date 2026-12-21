/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/follow_camera_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <numbers>
#include <vector>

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

// --- deathCamRise ---

double length(Vec3d const& d) { return std::sqrt(dot(d, d)); }

// The documented clear test: above the highest terrain by the clearance, or terrain-clear there.
bool riseClear(GameMap const& map, double max_terrain_mm, Vec3d const& p) {
    double const c = render::k_camera_arm_clearance_mm;
    return p.z > max_terrain_mm + c || render3d::cameraTerrainClear(map, {p.x, p.y, p.z}, c);
}

// The documented samples of the line a->b: every step from a while shorter than the line, then b.
std::vector<Vec3d> lineSamples(Vec3d const& a, Vec3d const& b) {
    std::vector<Vec3d> out;
    double const len = length(b - a);
    double const step = render::k_camera_arm_step_mm;
    for (double t = step; t < len; t += step) out.push_back(a + ((b - a) * (t / len)));
    out.push_back(b);
    return out;
}

// The documented samples of the arc's Bezier a, c, b: u = k / m, m = max(1, ceil((|c - a| + |b -
// c|) / step)).
std::vector<Vec3d> bezierSamples(Vec3d const& a, Vec3d const& c, Vec3d const& b) {
    double const m =
        std::max(1.0, std::ceil((length(c - a) + length(b - c)) / render::k_camera_arm_step_mm));
    std::vector<Vec3d> out;
    for (double k = 0.0; k <= m; k += 1.0) {
        double const u = k / m;
        out.push_back((a * ((1.0 - u) * (1.0 - u))) + (c * (2.0 * u * (1.0 - u))) + (b * (u * u)));
    }
    return out;
}

// The distance of `p` from the line a->b and its distance along it from a.
struct Along {
    double off_mm;
    double t_mm;
};
Along along(Vec3d const& a, Vec3d const& b, Vec3d const& p) {
    Vec3d const dir = (b - a) * (1.0 / length(b - a));
    double const t = dot(p - a, dir);
    return {length((p - a) - (dir * t)), t};
}

void expectSameVec(Vec3d const& a, Vec3d const& b, double tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

void expectSameRise(ui::DeathCamRise const& a, ui::DeathCamRise const& b) {
    expectSameVec(a.start.position_mm, b.start.position_mm, 0.0);
    EXPECT_EQ(a.start.yaw_rad, b.start.yaw_rad);
    EXPECT_EQ(a.start.pitch_rad, b.start.pitch_rad);
    expectSameVec(a.dolly_end_mm, b.dolly_end_mm, 1e-9);
    expectSameVec(a.leg_from_mm, b.leg_from_mm, 1e-9);
    EXPECT_EQ(a.arc_control_mm.has_value(), b.arc_control_mm.has_value());
}

// A square map of n x n cells 2000 mm apart, centred on the origin, one layer of `height_mm`.
GameMap terrainMap(std::uint32_t n, std::function<double(double, double)> const& height_mm) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, n, n, 2000.0);
    map.layers.push_back(map_fixtures_detail::buildLayer(n, n, 2000.0, height_mm));
    buildRegionIndex(&map);
    return map;
}

GameMap flatTerrain() {
    return terrainMap(61, [](double, double) { return 0.0; });
}

CameraPose highTop() { return CameraPose{Vec3d{3000.0, -2000.0, 60'000.0}, 0.5, -1.5}; }

TEST(DeathCamRiseTest, OnFlatOpenTerrainItIsTheOpenRise) {
    GameMap const map = flatTerrain();
    for (double const yaw : {0.0, std::numbers::pi / 2.0, -3.0}) {
        SCOPED_TRACE(yaw);
        CameraPose const start = ui::deathZoomStartPose(Vec3d{1000.0, 2000.0, 0.0}, yaw);
        expectSameRise(deathCamRise(map, start, highTop(), maxTerrainHeightMm(map)),
                       ui::openDeathCamRise(start));
    }
}

// A roof slab over the death site and a box enclosing the start: buildings never block.
TEST(DeathCamRiseTest, StructuresDoNotShapeTheRise) {
    Vec3d const site{1000.0, 2000.0, 0.0};
    CameraPose const start = ui::deathZoomStartPose(site, 0.4);
    GameMap roofed = flatTerrain();
    StructurePrimitive roof;
    roof.kind = StructureKind::k_box;
    roof.center_x_mm = site.x;
    roof.center_y_mm = site.y;
    roof.center_z_mm = 6000.0;
    roof.half_x_mm = 12'000.0;
    roof.half_y_mm = 12'000.0;
    roof.half_z_mm = 500.0;
    roofed.structures.push_back(roof);
    roofed.structure_grid = buildStructureGrid(roofed.structures);
    GameMap walled = flatTerrain();
    StructurePrimitive box = roof;
    box.center_x_mm = start.position_mm.x;
    box.center_y_mm = start.position_mm.y;
    box.center_z_mm = start.position_mm.z;
    box.half_x_mm = 3000.0;
    box.half_y_mm = 3000.0;
    box.half_z_mm = 3000.0;
    walled.structures.push_back(box);
    walled.structure_grid = buildStructureGrid(walled.structures);
    for (GameMap const* map : {&roofed, &walled}) {
        ASSERT_FALSE(render3d::cameraPointClear(
            *map,
            render3d::Vec3{start.position_mm.x, start.position_mm.y,
                           map == &roofed ? 6000.0 : start.position_mm.z},
            render::k_camera_arm_clearance_mm))
            << "premise: the structure stands in the way";
        expectSameRise(deathCamRise(*map, start, highTop(), maxTerrainHeightMm(*map)),
                       ui::openDeathCamRise(start));
    }
}

// Terrain rising 1.5 mm per mm toward -x from x = -2000: the back-off (toward -x, from a start
// looking along +x) meets it well within the dolly length.
TEST(DeathCamRiseTest, ASlopeBehindTheStartEndsTheBackOffBeforeIt) {
    GameMap const map =
        terrainMap(61, [](double x, double) { return std::max(0.0, (-2000.0 - x) * 1.5); });
    double const max_terrain = maxTerrainHeightMm(map);
    CameraPose const start = ui::deathZoomStartPose(Vec3d{10'000.0, 0.0, 0.0}, 0.0);
    ui::DeathCamRise const rise = deathCamRise(map, start, highTop(), max_terrain);
    expectSameVec(rise.start.position_mm, start.position_mm, 0.0);
    Vec3d const dir = ui::deathCamDollyDirection(start);
    Vec3d const full = start.position_mm + (dir * ui::k_death_cam_dolly_mm);
    Along const a = along(start.position_mm, full, rise.dolly_end_mm);
    EXPECT_LT(a.off_mm, 1e-6) << "on the back line";
    double const reach = length(rise.dolly_end_mm - start.position_mm);
    EXPECT_GT(reach, 0.0);
    EXPECT_LT(reach, ui::k_death_cam_dolly_mm);
    for (Vec3d const& p : lineSamples(start.position_mm, rise.dolly_end_mm)) {
        EXPECT_TRUE(riseClear(map, max_terrain, p)) << p.x << "," << p.z;
    }
    Vec3d const next = start.position_mm + (dir * (reach + render::k_camera_arm_step_mm));
    EXPECT_FALSE(riseClear(map, max_terrain, next)) << "the next step past it";
}

// A ridge 55 m tall across x in [10, 14] m, between the back-off's end (far toward -x) and a top
// view at 60 m toward +x: the straight travel meets it, the arc over it clears.
TEST(DeathCamRiseTest, ARidgeAcrossTheStraightTravelGivesTheArcOverIt) {
    GameMap const map = terrainMap(
        61, [](double x, double) { return x >= 10'000.0 && x <= 14'000.0 ? 55'000.0 : 0.0; });
    double const max_terrain = maxTerrainHeightMm(map);
    CameraPose const start = ui::deathZoomStartPose(Vec3d{0.0, 0.0, 0.0}, 0.0);
    CameraPose const top{Vec3d{30'000.0, 0.0, 60'000.0}, 0.0, -1.5};
    ui::DeathCamRise const rise = deathCamRise(map, start, top, max_terrain);
    bool straight_blocked = false;
    for (Vec3d const& p : lineSamples(rise.dolly_end_mm, top.position_mm)) {
        if (!riseClear(map, max_terrain, p)) straight_blocked = true;
    }
    ASSERT_TRUE(straight_blocked) << "premise: the ridge blocks the straight travel";
    ASSERT_TRUE(rise.arc_control_mm.has_value());
    Vec3d const c = *rise.arc_control_mm;
    EXPECT_EQ(c.x, rise.dolly_end_mm.x);
    EXPECT_EQ(c.y, rise.dolly_end_mm.y);
    EXPECT_EQ(c.z, top.position_mm.z);
    expectSameVec(rise.leg_from_mm, rise.dolly_end_mm, 0.0);
    for (Vec3d const& p : bezierSamples(rise.dolly_end_mm, c, top.position_mm)) {
        EXPECT_TRUE(riseClear(map, max_terrain, p)) << p.x << "," << p.z;
    }
}

// A terrain slab over the start (floor 0, underside 6 m, top 8 m, everywhere) and the top view
// above it: the back-off, the straight travel and the arc all meet the slab, so the travel cuts
// to past it.
TEST(DeathCamRiseTest, ACeilingOverTheStartCutsTheTravelToPastIt) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, 41, 41, 2000.0);
    for (double const h : {0.0, 6000.0, 8000.0}) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(41, 41, 2000.0, [h](double, double) { return h; }));
    }
    buildRegionIndex(&map);
    double const max_terrain = maxTerrainHeightMm(map);
    CameraPose const start = ui::deathZoomStartPose(Vec3d{0.0, 0.0, 0.0}, 0.0);
    CameraPose const top{Vec3d{2000.0, 1000.0, 30'000.0}, 0.0, -1.5};
    ASSERT_TRUE(riseClear(map, max_terrain, start.position_mm)) << "premise: under the slab";
    ui::DeathCamRise const rise = deathCamRise(map, start, top, max_terrain);
    EXPECT_FALSE(rise.arc_control_mm.has_value());
    Along const a = along(rise.dolly_end_mm, top.position_mm, rise.leg_from_mm);
    EXPECT_LT(a.off_mm, 1e-6) << "on dolly_end->top";
    EXPECT_GT(a.t_mm, 0.0);
    EXPECT_LE(a.t_mm, length(top.position_mm - rise.dolly_end_mm) + 1e-6);
    EXPECT_GT(rise.leg_from_mm.z, 8000.0) << "past the slab";
    for (Vec3d const& p : lineSamples(rise.leg_from_mm, top.position_mm)) {
        EXPECT_TRUE(riseClear(map, max_terrain, p)) << p.x << "," << p.z;
    }
    EXPECT_TRUE(riseClear(map, max_terrain, rise.leg_from_mm));
}

// Flat terrain at 10 m and a start 5 m up, inside it.
TEST(DeathCamRiseTest, AStartBelowTheSurfaceMovesUpTowardTheTopKeepingItsOrientation) {
    GameMap const map = terrainMap(41, [](double, double) { return 10'000.0; });
    double const max_terrain = maxTerrainHeightMm(map);
    CameraPose const start{Vec3d{1000.0, -500.0, 5000.0}, 0.7, -0.4};
    CameraPose const top{Vec3d{0.0, 0.0, 40'000.0}, 0.0, -1.5};
    ASSERT_FALSE(riseClear(map, max_terrain, start.position_mm)) << "premise";
    ui::DeathCamRise const rise = deathCamRise(map, start, top, max_terrain);
    Along const a = along(start.position_mm, top.position_mm, rise.start.position_mm);
    EXPECT_LT(a.off_mm, 1e-6);
    EXPECT_GT(a.t_mm, 0.0);
    EXPECT_LE(a.t_mm, length(top.position_mm - start.position_mm) + 1e-6);
    EXPECT_EQ(rise.start.yaw_rad, start.yaw_rad);
    EXPECT_EQ(rise.start.pitch_rad, start.pitch_rad);
    EXPECT_TRUE(riseClear(map, max_terrain, rise.start.position_mm));
}

// A buried start's back-off runs from the moved start S along S's dolly direction, every sample
// clear.
TEST(DeathCamRiseTest, ABuriedStartsBackOffRunsFromTheMovedStart) {
    GameMap const map = terrainMap(41, [](double, double) { return 10'000.0; });
    double const max_terrain = maxTerrainHeightMm(map);
    CameraPose const start = ui::deathZoomStartPose(Vec3d{1000.0, -500.0, 1000.0}, 0.7);
    CameraPose const top{Vec3d{0.0, 0.0, 40'000.0}, 0.0, -1.5};
    ASSERT_FALSE(riseClear(map, max_terrain, start.position_mm)) << "premise";
    ui::DeathCamRise const rise = deathCamRise(map, start, top, max_terrain);
    Vec3d const s = rise.start.position_mm;
    ASSERT_GT(length(s - start.position_mm), 0.0) << "premise: the start moved";
    Vec3d const full = s + (ui::deathCamDollyDirection(rise.start) * ui::k_death_cam_dolly_mm);
    Along const a = along(s, full, rise.dolly_end_mm);
    EXPECT_LT(a.off_mm, 1e-6) << "on the moved start's back line";
    EXPECT_GE(a.t_mm, -1e-6);
    EXPECT_LE(a.t_mm, ui::k_death_cam_dolly_mm + 1e-6);
    if (a.t_mm > 0.0) {
        for (Vec3d const& p : lineSamples(s, rise.dolly_end_mm)) {
            EXPECT_TRUE(riseClear(map, max_terrain, p)) << p.x << "," << p.z;
        }
    }
}

// ubd_skatepark: deaths near each corner and at the centre, at half the highest terrain, with the
// map's top view: every back-off and travel sample is clear.
TEST(DeathCamRiseTest, OnTheSkateparkEveryBackOffAndTravelSampleIsClear) {
    GameMap const map = loadMap("maps/ubd_skatepark.map.ubd");
    double const max_terrain = maxTerrainHeightMm(map);
    double const w = map.width_m * 1000.0;
    double const d = map.depth_m * 1000.0;
    CameraPose const top = ui::topViewPose(w, d, max_terrain, 1.0, 16.0 / 9.0);
    for (double const fx : {-0.45, 0.0, 0.45}) {
        for (double const fy : {-0.45, 0.0, 0.45}) {
            if ((fx == 0.0) != (fy == 0.0)) continue;
            for (double const yaw : {0.0, std::numbers::pi / 2.0}) {
                SCOPED_TRACE(testing::Message() << fx << "," << fy << " yaw " << yaw);
                CameraPose const start =
                    ui::deathZoomStartPose(Vec3d{fx * w, fy * d, max_terrain / 2.0}, yaw);
                ui::DeathCamRise const rise = deathCamRise(map, start, top, max_terrain);
                Vec3d const from = rise.start.position_mm;
                if (length(rise.dolly_end_mm - from) > 0.0) {
                    for (Vec3d const& p : lineSamples(from, rise.dolly_end_mm)) {
                        EXPECT_TRUE(riseClear(map, max_terrain, p)) << "back-off";
                    }
                }
                std::vector<Vec3d> const travel =
                    rise.arc_control_mm
                        ? bezierSamples(rise.leg_from_mm, *rise.arc_control_mm, top.position_mm)
                        : lineSamples(rise.leg_from_mm, top.position_mm);
                for (Vec3d const& p : travel) {
                    EXPECT_TRUE(riseClear(map, max_terrain, p)) << "travel";
                }
            }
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
