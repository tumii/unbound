/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/death_zoom.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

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

// --- deathCamPose ---

constexpr std::int64_t k_r = k_death_cam_rise_ns;
constexpr std::int64_t k_c = k_death_cam_descent_ns;
constexpr std::int64_t k_d = k_death_cam_ego_ns;
constexpr std::int64_t k_s = 1'000'000'000;

CameraPose camStart() { return deathZoomStartPose(Vec3d{2000.0, 3000.0, 100.0}, 0.3); }
CameraPose egoPose() { return CameraPose{Vec3d{5000.0, 6000.0, 1800.0}, -2.9, 0.1}; }

double yawGap(double a, double b) { return std::abs(std::remainder(a - b, 2 * std::numbers::pi)); }

void expectNearPose(CameraPose const& a, CameraPose const& b, double mm, double rad) {
    EXPECT_LE(length(a.position_mm - b.position_mm), mm);
    EXPECT_LE(yawGap(a.yaw_rad, b.yaw_rad), rad);
    EXPECT_NEAR(a.pitch_rad, b.pitch_rad, rad);
}

TEST(DeathCamPoseTest, WithoutAHeldBodyItIsTheRiseThenTheTop) {
    for (std::int64_t const e : {std::int64_t{0}, k_r / 3, k_r, 3 * k_r, 20 * k_r}) {
        std::optional<CameraPose> const p =
            deathCamPose(camStart(), topPose(), egoPose(), e, std::nullopt);
        ASSERT_TRUE(p.has_value()) << e;
        expectSamePose(*p, deathCamRisePose(camStart(), topPose(), e));
    }
}

TEST(DeathCamPoseTest, TheOwnCameraShowsOnceTheRemainingHoldIsAtMostTheEgoTime) {
    for (std::int64_t const rem : {k_d, k_d - 1, std::int64_t{0}}) {
        EXPECT_FALSE(deathCamPose(camStart(), topPose(), egoPose(), k_r, rem).has_value()) << rem;
    }
    EXPECT_TRUE(deathCamPose(camStart(), topPose(), egoPose(), k_r, k_d + 1).has_value());
}

TEST(DeathCamPoseTest, WithoutAnEgoTheOwnCameraShowsFromTheDescentAndEgoTimeOn) {
    EXPECT_FALSE(deathCamPose(camStart(), topPose(), std::nullopt, k_r, k_c + k_d).has_value());
    EXPECT_FALSE(deathCamPose(camStart(), topPose(), std::nullopt, k_r, k_d + 1).has_value());
    for (std::int64_t const e : {std::int64_t{0}, k_r / 2, 4 * k_r}) {
        std::optional<CameraPose> const p =
            deathCamPose(camStart(), topPose(), std::nullopt, e, k_c + k_d + 1);
        ASSERT_TRUE(p.has_value()) << e;
        expectSamePose(*p, deathCamRisePose(camStart(), topPose(), e));
    }
}

TEST(DeathCamPoseTest, NegativeElapsedIsTreatedAsZero) {
    for (std::optional<std::int64_t> const rem :
         {std::optional<std::int64_t>{}, std::optional<std::int64_t>{k_d + (k_c / 2)},
          std::optional<std::int64_t>{10 * k_r}}) {
        std::optional<CameraPose> const neg =
            deathCamPose(camStart(), topPose(), egoPose(), -500'000'000, rem);
        std::optional<CameraPose> const zero =
            deathCamPose(camStart(), topPose(), egoPose(), 0, rem);
        ASSERT_TRUE(neg.has_value() && zero.has_value());
        expectSamePose(*neg, *zero);
    }
}

// One timeline per total hold `total` (elapsed + remaining constant), sampled at the bounds:
// d0 = max(0, total - (C + D)) where the descent starts, d1 = total - D where the own view shows.
void expectTimeline(std::int64_t total) {
    SCOPED_TRACE(total);
    CameraPose const start = camStart();
    CameraPose const top = topPose();
    CameraPose const ego = egoPose();
    auto at = [&](std::int64_t e) { return deathCamPose(start, top, ego, e, total - e); };
    if (total <= k_d) {
        for (std::int64_t const e : {std::int64_t{0}, total / 2, total}) {
            EXPECT_FALSE(at(e).has_value()) << e;
        }
        return;
    }
    std::int64_t const d0 = std::max<std::int64_t>(0, total - (k_c + k_d));
    std::int64_t const d1 = total - k_d;
    // Before the descent: the rise, then the top.
    for (std::int64_t const e : {std::int64_t{0}, d0 / 2, d0 - 1}) {
        if (e < 0 || e >= d0) continue;
        std::optional<CameraPose> const p = at(e);
        ASSERT_TRUE(p.has_value()) << e;
        expectSamePose(*p, deathCamRisePose(start, top, e));
    }
    // The descent starts where the rise is at d0, without a jump.
    CameraPose const src = deathCamRisePose(start, top, d0);
    std::optional<CameraPose> const first = at(d0);
    ASSERT_TRUE(first.has_value());
    expectNearPose(*first, src, 1e-6, 1e-9);
    // Within the descent the horizontal distance to the ego pose never increases (the path may
    // lift above the straight line).
    auto horizontal = [&](Vec3d const& p) {
        Vec3d const d = p - ego.position_mm;
        return length(Vec3d{d.x, d.y, 0.0});
    };
    double last = horizontal(src.position_mm);
    for (int i = 1; i <= 20; ++i) {
        std::int64_t const e = d0 + ((d1 - 1 - d0) * i / 20);
        std::optional<CameraPose> const p = at(e);
        ASSERT_TRUE(p.has_value()) << e;
        double const d = horizontal(p->position_mm);
        EXPECT_LE(d, last + 1e-6) << e;
        last = d;
    }
    // It arrives at the ego pose by d1.
    std::optional<CameraPose> const arrival = at(d1 - 1);
    ASSERT_TRUE(arrival.has_value());
    expectNearPose(*arrival, ego, 1.0, 1e-6);
    EXPECT_FALSE(at(d1).has_value());
    EXPECT_FALSE(at(total).has_value());
}

TEST(DeathCamPoseTest, ALongHoldRisesHoldsTheTopAndDescends) {
    expectTimeline(10 * k_s);
    // The top holds between the rise and the descent.
    std::int64_t const total = 10 * k_s;
    std::int64_t const d0 = total - (k_c + k_d);
    ASSERT_GT(d0, k_r);
    for (std::int64_t const e : {k_r, (k_r + d0) / 2, d0 - 1}) {
        std::optional<CameraPose> const p =
            deathCamPose(camStart(), topPose(), egoPose(), e, total - e);
        ASSERT_TRUE(p.has_value()) << e;
        expectSamePose(*p, topPose());
    }
}

TEST(DeathCamPoseTest, AHoldOfRisePlusDescentPlusEgoReachesTheTopJustAsItDescends) {
    expectTimeline(k_r + k_c + k_d);
}

TEST(DeathCamPoseTest, AShorterHoldCutsTheRiseShortForTheDescent) {
    std::int64_t const total = k_c + k_d + (k_r / 2);
    expectTimeline(total);
    std::int64_t const d0 = total - (k_c + k_d);
    std::optional<CameraPose> const p =
        deathCamPose(camStart(), topPose(), egoPose(), d0, total - d0);
    ASSERT_TRUE(p.has_value());
    EXPECT_GT(length(p->position_mm - topPose().position_mm), 1.0) << "the top is never reached";
}

TEST(DeathCamPoseTest, AHoldOfAtMostDescentPlusEgoDescendsFromTheStartAtOnce) {
    for (std::int64_t const total : {k_c + k_d, k_c, (k_c + k_d) / 2 + k_d / 4}) {
        expectTimeline(total);
        std::optional<CameraPose> const p =
            deathCamPose(camStart(), topPose(), egoPose(), 0, total);
        ASSERT_TRUE(p.has_value()) << total;
        expectNearPose(*p, camStart(), 1e-6, 1e-9);
    }
}

TEST(DeathCamPoseTest, AHoldOfAtMostTheEgoTimeShowsTheOwnCameraThroughout) {
    expectTimeline(k_d);
    expectTimeline(k_d / 2);
}

TEST(DeathCamPoseTest, TheDescentTurnsAlongTheShortArc) {
    double const pi = std::numbers::pi;
    CameraPose const top{Vec3d{0.0, 0.0, 90000.0}, pi - 0.1, -1.5};
    CameraPose const ego{Vec3d{0.0, 0.0, 1000.0}, -pi + 0.1, 0.0};
    std::int64_t const total = 10 * k_s;
    std::int64_t const d0 = total - (k_c + k_d);
    for (std::int64_t e = d0; e < total - k_d; e += k_c / 10) {
        std::optional<CameraPose> const p = deathCamPose(camStart(), top, ego, e, total - e);
        ASSERT_TRUE(p.has_value()) << e;
        EXPECT_LE(yawGap(p->yaw_rad, pi), 0.1 + 1e-9) << e;
    }
}

TEST(DeathCamPoseTest, AResetHoldMidDescentGoesBackToTheRiseOrTop) {
    std::int64_t const e = 6 * k_s;
    // half way down
    std::int64_t const rem = k_d + (k_c / 2);
    std::optional<CameraPose> const down = deathCamPose(camStart(), topPose(), egoPose(), e, rem);
    ASSERT_TRUE(down.has_value());
    EXPECT_GT(length(down->position_mm - topPose().position_mm), 1.0);

    std::int64_t const reset = 8 * k_s;
    std::optional<CameraPose> const back = deathCamPose(camStart(), topPose(), egoPose(), e, reset);
    ASSERT_TRUE(back.has_value());
    expectSamePose(*back, deathCamRisePose(camStart(), topPose(), e));
}

}  // namespace
}  // namespace unbound::ui
