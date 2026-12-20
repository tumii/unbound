/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/death_zoom.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/render/camera_pose.hpp"
#include "unbound/common/types.hpp"

// death_zoom.hpp: the death cam's start pose, its rise to the top view and its descent.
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

// --- the descent's path ---

// A hold of exactly the descent plus the ego time: the descent starts at once from the low start
// pose, d0 = 0 and d1 = C; at e = C / 2 the eased fraction s is 1/2.
constexpr std::int64_t k_low_total = k_c + k_d;

std::optional<CameraPose> lowAt(std::int64_t e) {
    return deathCamPose(camStart(), topPose(), egoPose(), e, k_low_total - e);
}

TEST(DeathCamDescentTest, FromALowStartTheMiddlePeaksAboveTheStraightLine) {
    ASSERT_LT(camStart().position_mm.z, topPose().position_mm.z);
    std::optional<CameraPose> const mid = lowAt(k_c / 2);
    ASSERT_TRUE(mid.has_value());
    double const straight_z = (camStart().position_mm.z + egoPose().position_mm.z) / 2.0;
    EXPECT_GT(mid->position_mm.z, straight_z);
    EXPECT_GT(mid->position_mm.z, egoPose().position_mm.z);
    EXPECT_GT(mid->position_mm.z, camStart().position_mm.z);
    // Lifted toward, never past, half the top view's height over the ego.
    EXPECT_LE(mid->position_mm.z, (topPose().position_mm.z + egoPose().position_mm.z) / 2.0);
}

TEST(DeathCamDescentTest, FromALowStartItComesDownOntoTheEgoFromAbove) {
    double last_z = 1e300;
    for (int i = 0; i < 10; ++i) {
        std::int64_t const e = (k_c * 3 / 4) + ((k_c / 4 - 1) * i / 10);
        std::optional<CameraPose> const p = lowAt(e);
        ASSERT_TRUE(p.has_value()) << e;
        EXPECT_GT(p->position_mm.z, egoPose().position_mm.z) << e;
        EXPECT_LE(p->position_mm.z, last_z) << e << " still coming down";
        last_z = p->position_mm.z;
    }
}

TEST(DeathCamDescentTest, FromALowStartItStartsExactlyAtTheStartPose) {
    std::optional<CameraPose> const first = lowAt(0);
    ASSERT_TRUE(first.has_value());
    expectSamePose(*first, camStart());
}

TEST(DeathCamDescentTest, FromTheTopViewItIsTheStraightLine) {
    std::int64_t const total = 10 * k_s;
    std::int64_t const d0 = total - (k_c + k_d);
    ASSERT_GE(d0, k_r) << "the descent starts at the top view";
    CameraPose const top = topPose();
    CameraPose const ego = egoPose();
    for (int i = 0; i <= 10; ++i) {
        std::int64_t const e = d0 + ((k_c - 1) * i / 10);
        double const x = static_cast<double>(e - d0) / static_cast<double>(k_c);
        double const s = (3.0 * x * x) - (2.0 * x * x * x);
        std::optional<CameraPose> const p = deathCamPose(camStart(), top, ego, e, total - e);
        ASSERT_TRUE(p.has_value()) << e;
        Vec3d const line = top.position_mm + ((ego.position_mm - top.position_mm) * s);
        EXPECT_NEAR(length(p->position_mm - line), 0.0, 1e-6) << e;
    }
}

TEST(DescendDeathCamPoseTest, TheEndsAreTheSourceAndTheEgoExactly) {
    CameraPose const src = camStart();
    CameraPose const ego = egoPose();
    expectSamePose(descendDeathCamPose(src, ego, topPose(), 0.0), src);
    expectSamePose(descendDeathCamPose(src, ego, topPose(), 1.0), ego);
}

TEST(DescendDeathCamPoseTest, OutOfRangeFractionsGiveTheSourceAndTheEgoExactly) {
    CameraPose const src = camStart();
    CameraPose const ego = egoPose();
    expectSamePose(descendDeathCamPose(src, ego, topPose(), -0.1), src);
    expectSamePose(descendDeathCamPose(src, ego, topPose(), 1.1), ego);
}

TEST(DescendDeathCamPoseTest, HorizontallyItIsTheStraightLine) {
    CameraPose const src = camStart();
    CameraPose const ego = egoPose();
    for (double const s : {0.1, 0.25, 0.5, 0.8}) {
        CameraPose const p = descendDeathCamPose(src, ego, topPose(), s);
        Vec3d const line = src.position_mm + ((ego.position_mm - src.position_mm) * s);
        EXPECT_NEAR(p.position_mm.x, line.x, 1e-6) << s;
        EXPECT_NEAR(p.position_mm.y, line.y, 1e-6) << s;
        EXPECT_GE(p.position_mm.z, line.z - 1e-6) << s << " never below the line";
    }
}

TEST(DescendDeathCamPoseTest, AStartAtTheTopViewsHeightGivesTheStraightLine) {
    CameraPose const ego = egoPose();
    CameraPose const src{Vec3d{-7000.0, 4000.0, topPose().position_mm.z}, 1.0, -1.2};
    for (double const s : {0.2, 0.5, 0.9}) {
        CameraPose const p = descendDeathCamPose(src, ego, topPose(), s);
        Vec3d const line = src.position_mm + ((ego.position_mm - src.position_mm) * s);
        EXPECT_NEAR(length(p.position_mm - line), 0.0, 1e-6) << s;
    }
}

// --- the descent's orientation ---

Vec3d unit(Vec3d const& v) { return v * (1.0 / length(v)); }

double angleBetween(Vec3d const& a, Vec3d const& b) {
    return std::acos(std::clamp(dot(unit(a), unit(b)), -1.0, 1.0));
}

struct DescentCase {
    char const* name;
    CameraPose src;
    CameraPose ego;
};

double const k_30deg = std::numbers::pi / 6.0;

// The documented input classes: a short hold's rise pose above and behind the ego, the top view
// (pitch near -89 degrees), and an ego looking up and down 30 degrees.
std::vector<DescentCase> descentCases() {
    CameraPose const rise = deathCamRisePose(camStart(), topPose(), k_r / 2);
    CameraPose const top{Vec3d{1000.0, -2000.0, 90000.0}, 0.5, -1.55};
    CameraPose ego_up = egoPose();
    ego_up.pitch_rad = k_30deg;
    CameraPose ego_down = egoPose();
    ego_down.pitch_rad = -k_30deg;
    return {{"rise", rise, egoPose()},     {"top", top, egoPose()},
            {"rise_ego_up", rise, ego_up}, {"rise_ego_down", rise, ego_down},
            {"top_ego_up", top, ego_up},   {"top_ego_down", top, ego_down}};
}

TEST(DescendDeathCamPoseTest, TheOrientationIsContinuousInTheFraction) {
    double const step = 1e-4;
    for (DescentCase const& c : descentCases()) {
        CameraPose last = descendDeathCamPose(c.src, c.ego, topPose(), 0.0);
        for (double s = step; s <= 1.0 + 1e-12; s += step) {
            CameraPose const p = descendDeathCamPose(c.src, c.ego, topPose(), s);
            EXPECT_LE(angleBetween(viewAxis(p), viewAxis(last)), 0.01) << c.name << " " << s;
            EXPECT_NEAR(p.pitch_rad, last.pitch_rad, 0.01) << c.name << " " << s;
            // Near the top view's -89 degrees the yaw is ill-conditioned; the view axis says it.
            if (std::abs(p.pitch_rad) < 1.4 && std::abs(last.pitch_rad) < 1.4) {
                EXPECT_LE(yawGap(p.yaw_rad, last.yaw_rad), 0.01) << c.name << " " << s;
            }
            last = p;
        }
    }
}

TEST(DescendDeathCamPoseTest, ThePitchStaysWithinTheCameraLimit) {
    for (DescentCase const& c : descentCases()) {
        for (int i = 0; i <= 100; ++i) {
            double const s = i / 100.0;
            CameraPose const p = descendDeathCamPose(c.src, c.ego, topPose(), s);
            EXPECT_LE(std::abs(p.pitch_rad), k_camera_pitch_limit_rad) << c.name << " " << s;
        }
    }
}

// All on one horizontal line: a source at the top view's height makes the path the straight line
// along +x toward the ego, and the view target lies further along +x, so the direction to it is +x
// throughout.
CameraPose lineTop() { return CameraPose{Vec3d{0.0, 0.0, 1000.0}, 0.0, -1.5}; }
CameraPose lineEgo() { return CameraPose{Vec3d{0.0, 0.0, 1000.0}, 0.0, 0.0}; }

TEST(DescendDeathCamPoseTest, AlreadyLookingAtTheTargetItKeepsLooking) {
    CameraPose const src{Vec3d{-20000.0, 0.0, 1000.0}, 0.0, 0.0};
    for (double const s : {0.1, 0.25, 0.5, 0.9}) {
        CameraPose const p = descendDeathCamPose(src, lineEgo(), lineTop(), s);
        EXPECT_NEAR(angleBetween(viewAxis(p), Vec3d{1.0, 0.0, 0.0}), 0.0, 1e-9) << s;
    }
}

// The documented view target for a camera at `p`: ahead of the ego along its view, farther ahead
// the higher the camera is above the eye, up to the cap.
Vec3d viewTarget(CameraPose const& p, CameraPose const& ego) {
    double const ahead =
        std::min(k_death_cam_view_target_mm + (k_death_cam_view_target_per_height *
                                               std::max(0.0, p.position_mm.z - ego.position_mm.z)),
                 k_death_cam_view_target_max_mm);
    return ego.position_mm + (viewAxis(ego) * ahead);
}

TEST(DescendDeathCamPoseTest, FromHalfwayToTheBlendItLooksStraightAtTheMovingViewTarget) {
    for (DescentCase const& c : descentCases()) {
        for (double const s : {0.5, 0.52, 0.55, k_death_cam_ego_blend_from}) {
            CameraPose const p = descendDeathCamPose(c.src, c.ego, topPose(), s);
            Vec3d const to_target = viewTarget(p, c.ego) - p.position_mm;
            EXPECT_NEAR(angleBetween(viewAxis(p), to_target), 0.0, 1e-6) << c.name << " " << s;
        }
    }
}

TEST(DescendDeathCamPoseTest, FromTheBlendsEndItIsTheOwnViewsDirection) {
    for (DescentCase const& c : descentCases()) {
        for (double const s : {k_death_cam_ego_blend_to, 0.97, 0.999}) {
            CameraPose const p = descendDeathCamPose(c.src, c.ego, topPose(), s);
            EXPECT_NEAR(angleBetween(viewAxis(p), viewAxis(c.ego)), 0.0, 1e-9)
                << c.name << " " << s;
            EXPECT_NEAR(p.pitch_rad, c.ego.pitch_rad, 1e-9) << c.name << " " << s;
            EXPECT_NEAR(yawGap(p.yaw_rad, c.ego.yaw_rad), 0.0, 1e-9) << c.name << " " << s;
        }
    }
}

TEST(DescendDeathCamPoseTest, FarAboveTheViewTargetIsCappedAtTheMaximumDistance) {
    // Source and top view so high that the uncapped distance would be several times the cap.
    CameraPose const top{Vec3d{0.0, 0.0, 2'000'000.0}, 0.0, -1.5};
    CameraPose const src{Vec3d{-30000.0, 0.0, 2'000'000.0}, 0.0, -1.5};
    CameraPose const ego{Vec3d{0.0, 0.0, 1000.0}, 0.0, 0.0};
    for (double const s : {0.5, 0.55, k_death_cam_ego_blend_from}) {
        CameraPose const p = descendDeathCamPose(src, ego, top, s);
        double const uncapped =
            k_death_cam_view_target_mm +
            (k_death_cam_view_target_per_height * (p.position_mm.z - ego.position_mm.z));
        ASSERT_GT(uncapped, 2.0 * k_death_cam_view_target_max_mm) << s;
        Vec3d const capped = ego.position_mm + (viewAxis(ego) * k_death_cam_view_target_max_mm);
        EXPECT_NEAR(angleBetween(viewAxis(p), capped - p.position_mm), 0.0, 1e-6) << s;
        Vec3d const far = ego.position_mm + (viewAxis(ego) * uncapped);
        EXPECT_GT(angleBetween(viewAxis(p), far - p.position_mm), 1e-3) << s;
    }
}

// A death behind the spawn: the source lies behind the ego's view and looks opposite to it (yaw pi
// apart), so the view target lies straight behind the source's view.
CameraPose behindSrc() { return CameraPose{Vec3d{-30000.0, 0.0, 8000.0}, std::numbers::pi, -0.3}; }
CameraPose behindEgo() { return CameraPose{Vec3d{0.0, 0.0, 1000.0}, 0.0, 0.0}; }
CameraPose behindTop() { return CameraPose{Vec3d{-15000.0, 0.0, 90000.0}, 0.0, -1.55}; }

TEST(DescendDeathCamPoseTest, ADeathBehindTheSpawnTurnsAlongTheShortArcWithoutAJump) {
    double const step = 1e-4;
    CameraPose last = descendDeathCamPose(behindSrc(), behindEgo(), behindTop(), 0.0);
    double turned = 0.0;
    for (double s = step; s <= 1.0 + 1e-12; s += step) {
        CameraPose const p = descendDeathCamPose(behindSrc(), behindEgo(), behindTop(), s);
        double const d = yawGap(p.yaw_rad, last.yaw_rad);
        EXPECT_LE(d, 0.01) << s;
        EXPECT_LE(angleBetween(viewAxis(p), viewAxis(last)), 0.01) << s;
        turned += d;
        last = p;
    }
    // One half turn, not a turn and a turn back, and not the long way round.
    EXPECT_NEAR(turned, std::numbers::pi, 0.05);
    EXPECT_NEAR(yawGap(last.yaw_rad, behindEgo().yaw_rad), 0.0, 1e-9);
}

// The visible spin of the image about the view axis per unit of s: |dyaw| * |sin pitch| / ds.
double maxSpinRate(CameraPose const& src, CameraPose const& ego, CameraPose const& top) {
    double const step = 1e-4;
    double worst = 0.0;
    CameraPose last = descendDeathCamPose(src, ego, top, 0.0);
    for (double s = step; s <= 1.0 + 1e-12; s += step) {
        CameraPose const p = descendDeathCamPose(src, ego, top, s);
        double const sin_pitch =
            std::max(std::abs(std::sin(p.pitch_rad)), std::abs(std::sin(last.pitch_rad)));
        worst = std::max(worst, yawGap(p.yaw_rad, last.yaw_rad) * sin_pitch / step);
        last = p;
    }
    return worst;
}

TEST(DescendDeathCamPoseTest, TheYawRateStaysBoundedAcrossTheWholeDescent) {
    CameraPose const ego = behindEgo();
    CameraPose const side{Vec3d{0.0, -30000.0, 8000.0}, std::numbers::pi / 2.0, -0.3};
    CameraPose const top_src{Vec3d{-15000.0, 2000.0, 90000.0}, 2.5, -1.55};
    struct Case {
        char const* name;
        CameraPose src;
    };
    // A half turn eased over half the descent peaks near 3 pi per unit s; a swing through the
    // pole is an order of magnitude more.
    for (Case const& c : {Case{"behind", behindSrc()}, Case{"side", side}, Case{"top", top_src}}) {
        double const rate = maxSpinRate(c.src, ego, behindTop());
        EXPECT_LE(rate, 4.0 * std::numbers::pi) << c.name;
    }
}

// The documented look at the view target from the pose's own position.
void lookAt(CameraPose const& p, CameraPose const& ego, double& yaw, double& pitch) {
    Vec3d const to = viewTarget(p, ego) - p.position_mm;
    yaw = std::atan2(to.y, to.x);
    pitch = std::asin(to.z / length(to));
}

TEST(DescendDeathCamPoseTest, YawAndPitchFollowThePerComponentBlend) {
    double const w1_quarter = 0.5;  // smoothstep(0.5)
    for (DescentCase const& c : descentCases()) {
        CameraPose const p = descendDeathCamPose(c.src, c.ego, topPose(), 0.25);
        double ly = 0.0;
        double lp = 0.0;
        lookAt(p, c.ego, ly, lp);
        EXPECT_NEAR(p.pitch_rad, c.src.pitch_rad + ((lp - c.src.pitch_rad) * w1_quarter), 1e-9)
            << c.name;
        EXPECT_NEAR(
            yawGap(p.yaw_rad,
                   c.src.yaw_rad +
                       (std::remainder(ly - c.src.yaw_rad, 2 * std::numbers::pi) * w1_quarter)),
            0.0, 1e-9)
            << c.name;
    }
    double const s = (k_death_cam_ego_blend_from + k_death_cam_ego_blend_to) / 2.0;
    double const w2 = 0.5;  // smoothstep at the blend's midpoint
    for (DescentCase const& c : descentCases()) {
        CameraPose const p = descendDeathCamPose(c.src, c.ego, topPose(), s);
        double ly = 0.0;
        double lp = 0.0;
        lookAt(p, c.ego, ly, lp);
        EXPECT_NEAR(p.pitch_rad, (lp * (1.0 - w2)) + (c.ego.pitch_rad * w2), 1e-9) << c.name;
        EXPECT_NEAR(
            yawGap(p.yaw_rad, ly + (std::remainder(c.ego.yaw_rad - ly, 2 * std::numbers::pi) * w2)),
            0.0, 1e-9)
            << c.name;
    }
}

TEST(DeathCamPoseTest, TheDescentIsDescendDeathCamPoseAtTheEasedFraction) {
    for (std::int64_t const total : {10 * k_s, k_c + k_d + (k_r / 2), k_c + k_d}) {
        std::int64_t const d0 = std::max<std::int64_t>(0, total - (k_c + k_d));
        std::int64_t const d1 = total - k_d;
        CameraPose const src = deathCamRisePose(camStart(), topPose(), d0);
        for (int i = 0; i < 10; ++i) {
            std::int64_t const e = d0 + ((d1 - d0) * i / 10);
            double const x = static_cast<double>(e - d0) / static_cast<double>(d1 - d0);
            double const s = (3.0 * x * x) - (2.0 * x * x * x);
            std::optional<CameraPose> const p =
                deathCamPose(camStart(), topPose(), egoPose(), e, total - e);
            ASSERT_TRUE(p.has_value()) << total << " " << e;
            expectNearPose(*p, descendDeathCamPose(src, egoPose(), topPose(), s), 1e-6, 1e-9);
        }
    }
}

}  // namespace
}  // namespace unbound::ui
