/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/death_zoom.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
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

// --- the rise: deathCamDollyDirection, openDeathCamRise, topDeathCamRise, deathCamRisePose ---

constexpr std::int64_t k_look = k_death_cam_look_ns;
constexpr std::int64_t k_rise = k_death_cam_rise_ns;

double riseYawGap(double a, double b) {
    return std::abs(std::remainder(a - b, 2 * std::numbers::pi));
}

Vec3d cross(Vec3d const& a, Vec3d const& b) {
    return {(a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x)};
}

double vectorAngle(Vec3d const& a, Vec3d const& b) {
    return std::atan2(length(cross(a, b)), dot(a, b));
}

// The distance of `p` from the segment a->b, and its fraction along it (unclamped).
struct OnSegment {
    double off_mm;
    double t;
};
OnSegment onSegment(Vec3d const& a, Vec3d const& b, Vec3d const& p) {
    Vec3d const seg = b - a;
    double const t = dot(p - a, seg) / dot(seg, seg);
    return {length((p - a) - (seg * t)), t};
}

void expectOnSegment(Vec3d const& a, Vec3d const& b, Vec3d const& p) {
    OnSegment const s = onSegment(a, b, p);
    EXPECT_LE(s.off_mm, 1e-6);
    EXPECT_GE(s.t, -1e-12);
    EXPECT_LE(s.t, 1.0 + 1e-12);
}

double smooth(double x) {
    double const c = std::clamp(x, 0.0, 1.0);
    return (3.0 * c * c) - (2.0 * c * c * c);
}

// The travel's eased fraction u at `e` (L <= e < R), as deathCamRisePose documents it.
double travelU(std::int64_t e) {
    return smooth(static_cast<double>(e - k_look) / static_cast<double>(k_rise - k_look));
}

Vec3d const k_site{2000.0, 3000.0, 100.0};

struct RiseCase {
    std::string name;
    DeathCamRise rise;
    bool open_from_site = false;
};

// Open rises from the death zoom's start for three yaws, a hand-made arc and a hand-made cut.
std::vector<RiseCase> riseCases() {
    std::vector<RiseCase> cases;
    for (double const yaw : {0.0, std::numbers::pi / 2.0, -3.0}) {
        cases.push_back({"open yaw " + std::to_string(yaw),
                         openDeathCamRise(deathZoomStartPose(k_site, yaw)), true});
    }
    CameraPose const start = deathZoomStartPose(k_site, 0.4);
    Vec3d const dir = deathCamDollyDirection(start);
    Vec3d const arc_end = start.position_mm + (dir * 20'000.0);
    Vec3d const control{arc_end.x, arc_end.y, topPose().position_mm.z};
    cases.push_back({"arc", DeathCamRise{start, arc_end, arc_end, control}, false});
    Vec3d const cut_end = start.position_mm + (dir * 8'000.0);
    Vec3d const cut_from = cut_end + ((topPose().position_mm - cut_end) * 0.3);
    cases.push_back({"cut", DeathCamRise{start, cut_end, cut_from, std::nullopt}, false});
    return cases;
}

TEST(DeathCamDollyDirectionTest, IsTheUnitVectorOppositeTheViewDirection) {
    for (double const yaw : {0.0, 1.0, -2.5, 3.1}) {
        for (double const pitch : {-1.2, -0.3, 0.0, 0.7}) {
            CameraPose const p{Vec3d{1.0, 2.0, 3.0}, yaw, pitch};
            Vec3d const d = deathCamDollyDirection(p);
            EXPECT_NEAR(length(d), 1.0, 1e-12) << yaw << " " << pitch;
            EXPECT_NEAR(vectorAngle(d, viewAxis(p)), std::numbers::pi, 1e-9) << yaw << " " << pitch;
        }
    }
}

TEST(DeathCamDollyDirectionTest, ForADeathZoomStartItPointsUp) {
    for (double const yaw : {0.0, std::numbers::pi / 2.0, -3.0, 2.2}) {
        EXPECT_GT(deathCamDollyDirection(deathZoomStartPose(k_site, yaw)).z, 0.0) << yaw;
    }
}

TEST(OpenDeathCamRiseTest, BacksOffTheFullDollyAndTravelsStraight) {
    for (double const yaw : {0.0, std::numbers::pi / 2.0, -3.0}) {
        SCOPED_TRACE(yaw);
        CameraPose const start = deathZoomStartPose(k_site, yaw);
        DeathCamRise const r = openDeathCamRise(start);
        expectSamePose(r.start, start);
        EXPECT_EQ(r.dolly_end_mm.x, r.leg_from_mm.x);
        EXPECT_EQ(r.dolly_end_mm.y, r.leg_from_mm.y);
        EXPECT_EQ(r.dolly_end_mm.z, r.leg_from_mm.z);
        Vec3d const expected =
            start.position_mm + (deathCamDollyDirection(start) * k_death_cam_dolly_mm);
        EXPECT_NEAR(length(r.dolly_end_mm - expected), 0.0, 1e-9);
        EXPECT_FALSE(r.arc_control_mm.has_value());
    }
}

TEST(TopDeathCamRiseTest, ItsPoseIsTheTopAtEveryTime) {
    CameraPose const top = topPose();
    DeathCamRise const r = topDeathCamRise(top);
    EXPECT_FALSE(r.arc_control_mm.has_value());
    for (std::int64_t const e :
         {std::int64_t{-1}, std::int64_t{0}, k_look, k_rise - 1, k_rise + k_rise}) {
        SCOPED_TRACE(e);
        expectSamePose(deathCamRisePose(r, top, e), top);
    }
}

TEST(DeathCamRisePoseTest, AtOrBeforeTheStartItIsTheStartAndFromTheEndTheTopBitForBit) {
    for (RiseCase const& c : riseCases()) {
        SCOPED_TRACE(c.name);
        expectSamePose(deathCamRisePose(c.rise, topPose(), -1), c.rise.start);
        expectSamePose(deathCamRisePose(c.rise, topPose(), 0), c.rise.start);
        expectSamePose(deathCamRisePose(c.rise, topPose(), k_rise), topPose());
        expectSamePose(deathCamRisePose(c.rise, topPose(), k_rise + k_rise), topPose());
    }
}

TEST(DeathCamRisePoseTest, TheBackOffKeepsTheOrientationAndMovesOutAlongItsSegment) {
    for (RiseCase const& c : riseCases()) {
        SCOPED_TRACE(c.name);
        double last = 0.0;
        std::vector<std::int64_t> times{1};
        for (int i = 1; i < 40; ++i) times.push_back(k_look * i / 40);
        times.push_back(k_look - 1);
        for (std::int64_t const e : times) {
            SCOPED_TRACE(e);
            CameraPose const p = deathCamRisePose(c.rise, topPose(), e);
            EXPECT_EQ(p.yaw_rad, c.rise.start.yaw_rad);
            EXPECT_EQ(p.pitch_rad, c.rise.start.pitch_rad);
            expectOnSegment(c.rise.start.position_mm, c.rise.dolly_end_mm, p.position_mm);
            double const from_start = length(p.position_mm - c.rise.start.position_mm);
            EXPECT_GE(from_start, last);
            last = from_start;
        }
    }
}

TEST(DeathCamRisePoseTest, AnOpenBackOffKeepsTheSiteOnTheViewAxis) {
    for (RiseCase const& c : riseCases()) {
        if (!c.open_from_site) continue;
        SCOPED_TRACE(c.name);
        for (std::int64_t const e : {std::int64_t{1}, k_look / 3, k_look / 2, k_look - 1}) {
            CameraPose const p = deathCamRisePose(c.rise, topPose(), e);
            EXPECT_LT(vectorAngle(k_site - p.position_mm, viewAxis(p)), 1e-9) << e;
        }
    }
}

TEST(DeathCamRisePoseTest, AtTheLookTimeItIsAtTheLegStartWithTheStartOrientation) {
    for (RiseCase const& c : riseCases()) {
        SCOPED_TRACE(c.name);
        CameraPose const p = deathCamRisePose(c.rise, topPose(), k_look);
        EXPECT_NEAR(length(p.position_mm - c.rise.leg_from_mm), 0.0, 1e-9);
        EXPECT_DOUBLE_EQ(p.yaw_rad, c.rise.start.yaw_rad);
        EXPECT_DOUBLE_EQ(p.pitch_rad, c.rise.start.pitch_rad);
    }
}

TEST(DeathCamRisePoseTest, WithoutACutTheBackOffMeetsTheTravelWithoutAJump) {
    for (RiseCase const& c : riseCases()) {
        if (c.name == "cut") continue;
        SCOPED_TRACE(c.name);
        CameraPose const before = deathCamRisePose(c.rise, topPose(), k_look - 1);
        CameraPose const at = deathCamRisePose(c.rise, topPose(), k_look);
        EXPECT_LT(length(before.position_mm - at.position_mm), 1e-3);
    }
}

TEST(DeathCamRisePoseTest, TheTravelFollowsItsLineOrItsBezier) {
    for (RiseCase const& c : riseCases()) {
        SCOPED_TRACE(c.name);
        Vec3d const a = c.rise.leg_from_mm;
        Vec3d const b = topPose().position_mm;
        for (std::int64_t const e : {k_look, k_look + 1, (k_look + k_rise) / 2,
                                     k_look + ((k_rise - k_look) / 5), k_rise - 1}) {
            SCOPED_TRACE(e);
            CameraPose const p = deathCamRisePose(c.rise, topPose(), e);
            if (c.rise.arc_control_mm) {
                double const u = travelU(e);
                Vec3d const bezier = (a * ((1.0 - u) * (1.0 - u))) +
                                     (*c.rise.arc_control_mm * (2.0 * u * (1.0 - u))) +
                                     (b * (u * u));
                EXPECT_LT(length(p.position_mm - bezier), 1e-6);
            } else {
                expectOnSegment(a, b, p.position_mm);
            }
        }
    }
}

TEST(DeathCamRisePoseTest, TheTravelBlendsPitchAndYawAlongTheShortArc) {
    double const pi = std::numbers::pi;
    for (RiseCase c : riseCases()) {
        SCOPED_TRACE(c.name);
        c.rise.start.yaw_rad = pi - 0.1;
        CameraPose top = topPose();
        top.yaw_rad = -pi + 0.1;
        bool long_arc_differs = false;
        for (std::int64_t const e :
             {k_look + 1, k_look + ((k_rise - k_look) / 4), (k_look + k_rise) / 2, k_rise - 1}) {
            SCOPED_TRACE(e);
            CameraPose const p = deathCamRisePose(c.rise, top, e);
            double const u = travelU(e);
            double const start_yaw = c.rise.start.yaw_rad;
            double const start_pitch = c.rise.start.pitch_rad;
            EXPECT_NEAR(p.pitch_rad, start_pitch + ((top.pitch_rad - start_pitch) * u), 1e-9);
            double const short_arc = start_yaw + (0.2 * u);  // pi - 0.1 to pi + 0.1
            EXPECT_LE(riseYawGap(p.yaw_rad, short_arc), 1e-9);
            double const long_arc = start_yaw + ((top.yaw_rad - start_yaw) * u);
            if (riseYawGap(p.yaw_rad, long_arc) > 1e-3) long_arc_differs = true;
        }
        EXPECT_TRUE(long_arc_differs) << "the check tells the long arc apart";
    }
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
            deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), e, std::nullopt);
        ASSERT_TRUE(p.has_value()) << e;
        expectSamePose(*p, deathCamRisePose(openDeathCamRise(camStart()), topPose(), e));
    }
}

TEST(DeathCamPoseTest, TheOwnCameraShowsOnceTheRemainingHoldIsAtMostTheEgoTime) {
    for (std::int64_t const rem : {k_d, k_d - 1, std::int64_t{0}}) {
        EXPECT_FALSE(
            deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), k_r, rem).has_value())
            << rem;
    }
    EXPECT_TRUE(
        deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), k_r, k_d + 1).has_value());
}

TEST(DeathCamPoseTest, WithoutAnEgoTheOwnCameraShowsFromTheDescentAndEgoTimeOn) {
    EXPECT_FALSE(deathCamPose(openDeathCamRise(camStart()), topPose(), std::nullopt, k_r, k_c + k_d)
                     .has_value());
    EXPECT_FALSE(deathCamPose(openDeathCamRise(camStart()), topPose(), std::nullopt, k_r, k_d + 1)
                     .has_value());
    for (std::int64_t const e : {std::int64_t{0}, k_r / 2, 4 * k_r}) {
        std::optional<CameraPose> const p =
            deathCamPose(openDeathCamRise(camStart()), topPose(), std::nullopt, e, k_c + k_d + 1);
        ASSERT_TRUE(p.has_value()) << e;
        expectSamePose(*p, deathCamRisePose(openDeathCamRise(camStart()), topPose(), e));
    }
}

TEST(DeathCamPoseTest, NegativeElapsedIsTreatedAsZero) {
    for (std::optional<std::int64_t> const rem :
         {std::optional<std::int64_t>{}, std::optional<std::int64_t>{k_d + (k_c / 2)},
          std::optional<std::int64_t>{10 * k_r}}) {
        std::optional<CameraPose> const neg =
            deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), -500'000'000, rem);
        std::optional<CameraPose> const zero =
            deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), 0, rem);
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
    auto at = [&](std::int64_t e) {
        return deathCamPose(openDeathCamRise(start), top, ego, e, total - e);
    };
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
        expectSamePose(*p, deathCamRisePose(openDeathCamRise(start), top, e));
    }
    // The descent starts where the rise is at d0, without a jump.
    CameraPose const src = deathCamRisePose(openDeathCamRise(start), top, d0);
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
            deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), e, total - e);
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
        deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), d0, total - d0);
    ASSERT_TRUE(p.has_value());
    EXPECT_GT(length(p->position_mm - topPose().position_mm), 1.0) << "the top is never reached";
}

TEST(DeathCamPoseTest, AHoldOfAtMostDescentPlusEgoDescendsFromTheStartAtOnce) {
    for (std::int64_t const total : {k_c + k_d, k_c, (k_c + k_d) / 2 + k_d / 4}) {
        expectTimeline(total);
        std::optional<CameraPose> const p =
            deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), 0, total);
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
        std::optional<CameraPose> const p =
            deathCamPose(openDeathCamRise(camStart()), top, ego, e, total - e);
        ASSERT_TRUE(p.has_value()) << e;
        EXPECT_LE(yawGap(p->yaw_rad, pi), 0.1 + 1e-9) << e;
    }
}

TEST(DeathCamPoseTest, AResetHoldMidDescentGoesBackToTheRiseOrTop) {
    std::int64_t const e = 6 * k_s;
    // half way down
    std::int64_t const rem = k_d + (k_c / 2);
    std::optional<CameraPose> const down =
        deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), e, rem);
    ASSERT_TRUE(down.has_value());
    EXPECT_GT(length(down->position_mm - topPose().position_mm), 1.0);

    std::int64_t const reset = 8 * k_s;
    std::optional<CameraPose> const back =
        deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), e, reset);
    ASSERT_TRUE(back.has_value());
    expectSamePose(*back, deathCamRisePose(openDeathCamRise(camStart()), topPose(), e));
}

// --- the descent's path ---

// A hold of exactly the descent plus the ego time: the descent starts at once from the low start
// pose, d0 = 0 and d1 = C; at e = C / 2 the eased fraction s is 1/2.
constexpr std::int64_t k_low_total = k_c + k_d;

std::optional<CameraPose> lowAt(std::int64_t e) {
    return deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), e, k_low_total - e);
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
        std::optional<CameraPose> const p =
            deathCamPose(openDeathCamRise(camStart()), top, ego, e, total - e);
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
    CameraPose const rise = deathCamRisePose(openDeathCamRise(camStart()), topPose(), k_r / 2);
    CameraPose const top{Vec3d{1000.0, -2000.0, 90000.0}, 0.5, -1.55};
    CameraPose ego_up = egoPose();
    ego_up.pitch_rad = k_30deg;
    CameraPose ego_down = egoPose();
    ego_down.pitch_rad = -k_30deg;
    return {{"rise", rise, egoPose()},     {"top", top, egoPose()},
            {"rise_ego_up", rise, ego_up}, {"rise_ego_down", rise, ego_down},
            {"top_ego_up", top, ego_up},   {"top_ego_down", top, ego_down}};
}

// Every orientation fixture with its own top view.
struct OrientationCase {
    std::string name;
    CameraPose src;
    CameraPose ego;
    CameraPose top;
};

// `pose` turned by `angle_rad` about the vertical through `pivot_mm`.
CameraPose rotatedAbout(CameraPose const& pose, Vec3d const& pivot_mm, double angle_rad) {
    Vec3d const d = pose.position_mm - pivot_mm;
    double const c = std::cos(angle_rad);
    double const s = std::sin(angle_rad);
    return CameraPose{pivot_mm + Vec3d{(c * d.x) - (s * d.y), (s * d.x) + (c * d.y), d.z},
                      pose.yaw_rad + angle_rad, pose.pitch_rad};
}

CameraPose overflightEgo() { return CameraPose{Vec3d{0.0, 0.0, 1000.0}, 0.0, 0.0}; }

// A top view above the horizontal midpoint of `src` and the ego.
CameraPose midTop(CameraPose const& src) {
    return CameraPose{Vec3d{src.position_mm.x / 2.0, src.position_mm.y / 2.0, 90000.0}, 0.0, -1.55};
}

// The overflight fixtures: deaths ahead of the spawn (near and far, on the heading line and off
// it by 2 m) looking back at it, and the same turned by 0.7 rad about the ego.
std::vector<OrientationCase> overflightCases() {
    std::vector<OrientationCase> cases;
    double const pi = std::numbers::pi;
    for (double const x : {30000.0, 180000.0}) {
        for (double const y : {0.0, 2000.0}) {
            CameraPose const src{Vec3d{x, y, 8000.0}, pi, -0.3};
            CameraPose const top = midTop(src);
            std::string const name =
                "overflight x=" + std::to_string(x) + " y=" + std::to_string(y);
            cases.push_back({name, src, overflightEgo(), top});
            Vec3d const pivot = overflightEgo().position_mm;
            cases.push_back({name + " rotated", rotatedAbout(src, pivot, 0.7),
                             rotatedAbout(overflightEgo(), pivot, 0.7),
                             rotatedAbout(top, pivot, 0.7)});
        }
    }
    return cases;
}

// Ahead, side and behind deaths with the source's yaw swept over k pi / 18.
std::vector<OrientationCase> yawSweepCases() {
    std::vector<OrientationCase> cases;
    struct Place {
        char const* name;
        Vec3d at;
    };
    for (Place const& place :
         {Place{"ahead", Vec3d{180000.0, 0.0, 8000.0}}, Place{"side", Vec3d{0.0, -30000.0, 8000.0}},
          Place{"behind", Vec3d{-30000.0, 0.0, 8000.0}}}) {
        for (int k = 0; k < 36; ++k) {
            CameraPose const src{place.at, k * std::numbers::pi / 18.0, -0.3};
            cases.push_back({std::string{place.name} + " k=" + std::to_string(k), src,
                             overflightEgo(), midTop(src)});
        }
    }
    return cases;
}

std::vector<OrientationCase> orientationCases() {
    std::vector<OrientationCase> cases;
    for (DescentCase const& c : descentCases()) cases.push_back({c.name, c.src, c.ego, topPose()});
    for (OrientationCase const& c : overflightCases()) cases.push_back(c);
    for (OrientationCase const& c : yawSweepCases()) cases.push_back(c);
    return cases;
}

TEST(DescendDeathCamPoseTest, TheOrientationIsContinuousInTheFraction) {
    double const step = 1e-4;
    for (OrientationCase const& c : orientationCases()) {
        CameraPose last = descendDeathCamPose(c.src, c.ego, c.top, 0.0);
        int failures = 0;
        for (double s = step; s <= 1.0 + 1e-12 && failures < 3; s += step) {
            CameraPose const p = descendDeathCamPose(c.src, c.ego, c.top, s);
            bool ok = angleBetween(viewAxis(p), viewAxis(last)) <= 0.01 &&
                      std::abs(p.pitch_rad - last.pitch_rad) <= 0.01;
            // Near the top view's -89 degrees the yaw is ill-conditioned; the view axis says it.
            if (std::abs(p.pitch_rad) < 1.4 && std::abs(last.pitch_rad) < 1.4) {
                ok = ok && yawGap(p.yaw_rad, last.yaw_rad) <= 0.01;
            }
            if (!ok) {
                ++failures;
                ADD_FAILURE() << c.name << " s=" << s << " axis step "
                              << angleBetween(viewAxis(p), viewAxis(last)) << " pitch "
                              << last.pitch_rad << "->" << p.pitch_rad << " yaw " << last.yaw_rad
                              << "->" << p.yaw_rad;
            }
            last = p;
        }
    }
}

TEST(DescendDeathCamPoseTest, ThePitchStaysWithinTheCameraLimit) {
    for (OrientationCase const& c : orientationCases()) {
        for (int i = 0; i <= 100; ++i) {
            double const s = i / 100.0;
            CameraPose const p = descendDeathCamPose(c.src, c.ego, c.top, s);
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

Vec3d heading(CameraPose const& ego) { return {std::cos(ego.yaw_rad), std::sin(ego.yaw_rad), 0.0}; }

// The documented view target for a camera at `p`: ahead of the ego along its view, farther ahead
// the higher the camera is above the eye, up to the cap, then pushed along the own heading so that
// it stays at least k_death_cam_view_target_mm ahead of the camera.
Vec3d viewTarget(CameraPose const& p, CameraPose const& ego) {
    double const ahead =
        std::min(k_death_cam_view_target_mm + (k_death_cam_view_target_per_height *
                                               std::max(0.0, p.position_mm.z - ego.position_mm.z)),
                 k_death_cam_view_target_max_mm);
    Vec3d const h = heading(ego);
    Vec3d const t0 = ego.position_mm + (viewAxis(ego) * ahead);
    double const push =
        std::max(0.0, dot(p.position_mm - ego.position_mm, h) + k_death_cam_view_target_mm -
                          dot(t0 - ego.position_mm, h));
    return t0 + (h * push);
}

// The documented look at the view target from `p`, its pitch clamped to the camera limit.
Vec3d clampedLookAxis(CameraPose const& p, CameraPose const& ego) {
    Vec3d const to = viewTarget(p, ego) - p.position_mm;
    double const pitch = std::clamp(std::asin(to.z / length(to)), -k_camera_pitch_limit_rad,
                                    k_camera_pitch_limit_rad);
    return viewAxis(CameraPose{Vec3d{}, std::atan2(to.y, to.x), pitch});
}

TEST(DescendDeathCamPoseTest, FromHalfwayToTheBlendItLooksStraightAtTheMovingViewTarget) {
    for (OrientationCase const& c : orientationCases()) {
        for (double const s : {0.5, 0.52, 0.55, k_death_cam_ego_blend_from}) {
            CameraPose const p = descendDeathCamPose(c.src, c.ego, c.top, s);
            EXPECT_NEAR(angleBetween(viewAxis(p), clampedLookAxis(p, c.ego)), 0.0, 1e-6)
                << c.name << " " << s;
        }
    }
}

TEST(DescendDeathCamPoseTest, TheViewTargetStaysAheadOfTheCameraAlongTheOwnHeading) {
    for (OrientationCase const& c : orientationCases()) {
        for (double const s : {0.5, 0.55, k_death_cam_ego_blend_from}) {
            CameraPose const p = descendDeathCamPose(c.src, c.ego, c.top, s);
            Vec3d const axis = viewAxis(p);
            Vec3d const horizontal{axis.x, axis.y, 0.0};
            // Looking at a target ahead along the heading: the horizontal view never points back.
            EXPECT_GT(dot(horizontal, heading(c.ego)), 0.0) << c.name << " " << s;
        }
    }
}

TEST(DescendDeathCamPoseTest, FromTheBlendsEndItIsTheOwnViewsDirection) {
    for (OrientationCase const& c : orientationCases()) {
        for (double const s : {k_death_cam_ego_blend_to, 0.97, 0.999}) {
            CameraPose const p = descendDeathCamPose(c.src, c.ego, c.top, s);
            EXPECT_NEAR(angleBetween(viewAxis(p), viewAxis(c.ego)), 0.0, 1e-9)
                << c.name << " " << s;
            EXPECT_NEAR(p.pitch_rad, c.ego.pitch_rad, 1e-9) << c.name << " " << s;
            EXPECT_NEAR(yawGap(p.yaw_rad, c.ego.yaw_rad), 0.0, 1e-9) << c.name << " " << s;
        }
    }
}

TEST(DescendDeathCamPoseTest, BeforeTheTurnEndsThePitchFollowsTheDocumentedBlend) {
    // At s = 0.25 the turn weight w1 = smoothstep(0.5) = 1/2 and the ego blend has not started.
    for (OrientationCase const& c : orientationCases()) {
        CameraPose const p = descendDeathCamPose(c.src, c.ego, c.top, 0.25);
        Vec3d const to = viewTarget(p, c.ego) - p.position_mm;
        double const look_pitch = std::asin(to.z / length(to));
        double const expected = std::clamp(c.src.pitch_rad + ((look_pitch - c.src.pitch_rad) / 2.0),
                                           -k_camera_pitch_limit_rad, k_camera_pitch_limit_rad);
        EXPECT_NEAR(p.pitch_rad, expected, 1e-9) << c.name;
    }
}

// The yaw at s = 0.25 is ego.yaw + sigma + (d - sigma) / 2, sigma the source's short-arc offset.
TEST(DescendDeathCamPoseTest, BeforeTheTurnEndsTheYawFollowsTheDocumentedShortArcBlend) {
    double const pi = std::numbers::pi;
    auto const offset = [](Vec3d const& v, CameraPose const& ego) {
        Vec3d const h = heading(ego);
        Vec3d const side{-h.y, h.x, 0.0};
        return std::atan2(dot(v, side), dot(v, h));
    };
    for (OrientationCase const& c : orientationCases()) {
        CameraPose const p = descendDeathCamPose(c.src, c.ego, c.top, 0.25);
        double const d = offset(viewTarget(p, c.ego) - p.position_mm, c.ego);
        double const d0 = offset(viewTarget(c.src, c.ego) - c.src.position_mm, c.ego);
        double wrapped = std::remainder(c.src.yaw_rad - c.ego.yaw_rad - d0, 2 * pi);
        if (wrapped <= -pi) wrapped += 2 * pi;
        double const sigma = d0 + wrapped;
        double const expected = c.ego.yaw_rad + sigma + ((d - sigma) / 2.0);
        EXPECT_NEAR(p.yaw_rad, expected, 1e-9) << c.name;
        // The long arc (sigma one turn the other way) blends to a yaw pi away, mod 2 pi.
        double const long_sigma = sigma + (wrapped > 0.0 ? -2 * pi : 2 * pi);
        double const long_yaw = c.ego.yaw_rad + long_sigma + ((d - long_sigma) / 2.0);
        EXPECT_GT(yawGap(p.yaw_rad, long_yaw), 1.0) << c.name;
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
        Vec3d const capped = viewTarget(p, ego);
        EXPECT_NEAR(angleBetween(viewAxis(p), capped - p.position_mm), 0.0, 1e-6) << s;
        Vec3d const far = ego.position_mm + (viewAxis(ego) * uncapped);
        EXPECT_GT(angleBetween(viewAxis(p), far - p.position_mm), 1e-3) << s;
    }
}

// The sum of the yaw steps over the whole descent, per Delta s = 1e-4.
double summedTurn(CameraPose const& src, CameraPose const& ego, CameraPose const& top) {
    double const step = 1e-4;
    double turned = 0.0;
    CameraPose last = descendDeathCamPose(src, ego, top, 0.0);
    for (double s = step; s <= 1.0 + 1e-12; s += step) {
        CameraPose const p = descendDeathCamPose(src, ego, top, s);
        turned += yawGap(p.yaw_rad, last.yaw_rad);
        last = p;
    }
    return turned;
}

// A death behind the spawn: the source lies behind the ego's view and looks opposite to it (yaw pi
// apart), so the view target lies straight behind the source's view.
CameraPose behindSrc() { return CameraPose{Vec3d{-30000.0, 0.0, 8000.0}, std::numbers::pi, -0.3}; }
CameraPose behindEgo() { return CameraPose{Vec3d{0.0, 0.0, 1000.0}, 0.0, 0.0}; }
CameraPose behindTop() { return CameraPose{Vec3d{-15000.0, 0.0, 90000.0}, 0.0, -1.55}; }

TEST(DescendDeathCamPoseTest, ADeathBehindTheSpawnTurnsAlongTheShortArcWithoutAJump) {
    // One half turn, not a turn and a turn back, and not the long way round.
    EXPECT_NEAR(summedTurn(behindSrc(), behindEgo(), behindTop()), std::numbers::pi, 0.05);
    CameraPose const end = descendDeathCamPose(behindSrc(), behindEgo(), behindTop(), 0.999);
    EXPECT_NEAR(yawGap(end.yaw_rad, behindEgo().yaw_rad), 0.0, 1e-9);
}

// A death ahead of the spawn on its heading line.
CameraPose aheadSrc(double yaw_rad) {
    return CameraPose{Vec3d{180000.0, 0.0, 8000.0}, yaw_rad, -0.3};
}

TEST(DescendDeathCamPoseTest, AnAheadDeathLookingAlongTheOwnHeadingNeverTurns) {
    CameraPose const src = aheadSrc(overflightEgo().yaw_rad);
    EXPECT_NEAR(summedTurn(src, overflightEgo(), midTop(src)), 0.0, 1e-9);
}

TEST(DescendDeathCamPoseTest, AnAheadDeathLookingBackMakesOneHalfTurn) {
    CameraPose const src = aheadSrc(overflightEgo().yaw_rad + std::numbers::pi);
    EXPECT_NEAR(summedTurn(src, overflightEgo(), midTop(src)), std::numbers::pi, 0.05);
}

TEST(DescendDeathCamPoseTest, AfterTheTurnAnAheadDeathNeverLooksBackAgainstTheOwnHeading) {
    std::vector<OrientationCase> cases;
    for (OrientationCase const& c : overflightCases()) cases.push_back(c);
    for (OrientationCase const& c : yawSweepCases()) {
        if (c.name.starts_with("ahead")) cases.push_back(c);
    }
    for (OrientationCase const& c : cases) {
        for (double s = 0.5; s < 1.0; s += 0.01) {
            Vec3d const axis = viewAxis(descendDeathCamPose(c.src, c.ego, c.top, s));
            EXPECT_GE(dot(Vec3d{axis.x, axis.y, 0.0}, heading(c.ego)), 0.0) << c.name << " " << s;
        }
    }
}

TEST(DeathCamPoseTest, OneNanosecondBeforeTheOwnViewItIsTheOwnViewsOrientation) {
    std::int64_t const total = 10 * k_s;
    std::int64_t const remaining = k_d + 1;
    std::optional<CameraPose> const p = deathCamPose(openDeathCamRise(camStart()), topPose(),
                                                     egoPose(), total - remaining, remaining);
    ASSERT_TRUE(p.has_value());
    EXPECT_LE(yawGap(p->yaw_rad, egoPose().yaw_rad), 1e-3);
    EXPECT_NEAR(p->pitch_rad, egoPose().pitch_rad, 1e-3);
}

TEST(DeathCamPoseTest, TheDescentIsDescendDeathCamPoseAtTheEasedFraction) {
    for (std::int64_t const total : {10 * k_s, k_c + k_d + (k_r / 2), k_c + k_d}) {
        std::int64_t const d0 = std::max<std::int64_t>(0, total - (k_c + k_d));
        std::int64_t const d1 = total - k_d;
        CameraPose const src = deathCamRisePose(openDeathCamRise(camStart()), topPose(), d0);
        for (int i = 0; i < 10; ++i) {
            std::int64_t const e = d0 + ((d1 - d0) * i / 10);
            double const x = static_cast<double>(e - d0) / static_cast<double>(d1 - d0);
            double const s = (3.0 * x * x) - (2.0 * x * x * x);
            std::optional<CameraPose> const p =
                deathCamPose(openDeathCamRise(camStart()), topPose(), egoPose(), e, total - e);
            ASSERT_TRUE(p.has_value()) << total << " " << e;
            expectNearPose(*p, descendDeathCamPose(src, egoPose(), topPose(), s), 1e-6, 1e-9);
        }
    }
}

// --- deathCamPose with a shaped rise ---

TEST(DeathCamPoseTest, BeforeTheDescentItIsTheShapedRiseAndTheDescentStartsFromIt) {
    for (RiseCase const& c : riseCases()) {
        for (std::int64_t const total : {10 * k_s, k_c + k_d + (k_r / 2), k_c + k_d + (k_r / 4)}) {
            SCOPED_TRACE(c.name + " " + std::to_string(total));
            std::int64_t const d0 = total - (k_c + k_d);
            for (std::int64_t const e : {std::int64_t{0}, d0 / 3, d0 / 2, d0 - 1}) {
                std::optional<CameraPose> const p =
                    deathCamPose(c.rise, topPose(), egoPose(), e, total - e);
                ASSERT_TRUE(p.has_value()) << e;
                expectSamePose(*p, deathCamRisePose(c.rise, topPose(), e));
            }
            std::optional<CameraPose> const first =
                deathCamPose(c.rise, topPose(), egoPose(), d0, total - d0);
            ASSERT_TRUE(first.has_value());
            expectSamePose(*first, deathCamRisePose(c.rise, topPose(), d0));
        }
    }
}

}  // namespace
}  // namespace unbound::ui
