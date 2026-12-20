/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/death_zoom.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>

#include "src/unbound/render/camera_pose.hpp"
#include "unbound/common/types.hpp"

// death_zoom.hpp: the death cam's start pose and its rise to
// the top view.
namespace unbound::ui {
namespace {

double length(Vec3d const& v) { return std::sqrt(dot(v, v)); }

Vec3d viewAxis(CameraPose const& p) {
    return {std::cos(p.pitch_rad) * std::cos(p.yaw_rad),
            std::cos(p.pitch_rad) * std::sin(p.yaw_rad), std::sin(p.pitch_rad)};
}

CameraPose topPose() { return CameraPose{Vec3d{1000.0, -2000.0, 90000.0}, 0.5, -1.5}; }

TEST(DeathZoomStartPoseTest, TheViewAxisPassesThroughTheDeathPoint) {
    Vec3d const point{12000.0, -3000.0, 2500.0};
    for (double const yaw : {0.0, 1.0, -2.5, 3.1}) {
        CameraPose const p = deathZoomStartPose(point, yaw);
        Vec3d const to_point = point - p.position_mm;
        Vec3d const axis = viewAxis(p);
        double const along = dot(to_point, axis);
        EXPECT_GT(along, 0.0) << yaw;
        EXPECT_NEAR(length(to_point - (axis * along)), 0.0, 1e-6) << yaw;
    }
}

TEST(DeathZoomStartPoseTest, SitsBehindAndAboveThePointByTheConstantsLookingAlongTheYaw) {
    Vec3d const point{500.0, 700.0, 100.0};
    double const yaw = 0.8;
    CameraPose const p = deathZoomStartPose(point, yaw);
    Vec3d const offset = p.position_mm - point;
    EXPECT_NEAR(offset.z, k_death_zoom_up_mm, 1e-6);
    Vec3d const forward{std::cos(yaw), std::sin(yaw), 0.0};
    EXPECT_NEAR(dot(offset, forward), -k_death_zoom_back_mm, 1e-6);
    EXPECT_NEAR(length(Vec3d{offset.x, offset.y, 0.0}), k_death_zoom_back_mm, 1e-6);
    EXPECT_DOUBLE_EQ(p.yaw_rad, yaw);
    EXPECT_LT(p.pitch_rad, 0.0);
}

void expectSamePose(CameraPose const& a, CameraPose const& b) {
    EXPECT_EQ(a.position_mm.x, b.position_mm.x);
    EXPECT_EQ(a.position_mm.y, b.position_mm.y);
    EXPECT_EQ(a.position_mm.z, b.position_mm.z);
    EXPECT_EQ(a.yaw_rad, b.yaw_rad);
    EXPECT_EQ(a.pitch_rad, b.pitch_rad);
}

TEST(DeathCamRisePoseTest, AtOrBeforeTheStartItIsTheStartPose) {
    CameraPose const start = deathZoomStartPose(Vec3d{0.0, 0.0, 0.0}, 0.3);
    expectSamePose(deathCamRisePose(start, topPose(), 0), start);
    expectSamePose(deathCamRisePose(start, topPose(), -5), start);
}

TEST(DeathCamRisePoseTest, AtOrAfterTheEndItIsTheTopPoseBitForBit) {
    CameraPose const start = deathZoomStartPose(Vec3d{0.0, 0.0, 0.0}, 0.3);
    expectSamePose(deathCamRisePose(start, topPose(), k_death_cam_rise_ns), topPose());
    expectSamePose(deathCamRisePose(start, topPose(), k_death_cam_rise_ns * 3), topPose());
}

TEST(DeathCamRisePoseTest, HalfwayIsTheMidpoint) {
    CameraPose const start = deathZoomStartPose(Vec3d{0.0, 0.0, 0.0}, 0.3);
    CameraPose const top = topPose();
    CameraPose const mid = deathCamRisePose(start, top, k_death_cam_rise_ns / 2);
    EXPECT_NEAR(mid.position_mm.x, (start.position_mm.x + top.position_mm.x) / 2, 1e-6);
    EXPECT_NEAR(mid.position_mm.y, (start.position_mm.y + top.position_mm.y) / 2, 1e-6);
    EXPECT_NEAR(mid.position_mm.z, (start.position_mm.z + top.position_mm.z) / 2, 1e-6);
    EXPECT_NEAR(mid.pitch_rad, (start.pitch_rad + top.pitch_rad) / 2, 1e-9);
    EXPECT_NEAR(mid.yaw_rad, (start.yaw_rad + top.yaw_rad) / 2, 1e-9);
}

TEST(DeathCamRisePoseTest, TheDistanceToTheTopNeverIncreases) {
    CameraPose const start = deathZoomStartPose(Vec3d{3000.0, 4000.0, 0.0}, -1.2);
    CameraPose const top = topPose();
    double last = length(start.position_mm - top.position_mm);
    for (std::int64_t t = 0; t <= k_death_cam_rise_ns; t += k_death_cam_rise_ns / 40) {
        double const d = length(deathCamRisePose(start, top, t).position_mm - top.position_mm);
        EXPECT_LE(d, last + 1e-9) << t;
        last = d;
    }
    EXPECT_EQ(last, 0.0);
}

TEST(DeathCamRisePoseTest, YawTakesTheShortArcAcrossPi) {
    double const pi = std::numbers::pi;
    CameraPose start{Vec3d{}, pi - 0.1, 0.0};
    CameraPose top{Vec3d{}, -pi + 0.1, 0.0};
    for (std::int64_t t = 0; t <= k_death_cam_rise_ns; t += k_death_cam_rise_ns / 10) {
        double const yaw = deathCamRisePose(start, top, t).yaw_rad;
        // On the short arc the heading stays within 0.1 rad of pi (mod 2 pi).
        EXPECT_LE(std::abs(std::remainder(yaw - pi, 2 * pi)), 0.1 + 1e-9) << t;
    }
    CameraPose const mid = deathCamRisePose(start, top, k_death_cam_rise_ns / 2);
    EXPECT_NEAR(std::abs(std::remainder(mid.yaw_rad - pi, 2 * pi)), 0.0, 1e-9);
}

}  // namespace
}  // namespace unbound::ui
