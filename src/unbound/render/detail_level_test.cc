/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// render/detail_level.hpp against its Doxygen: the projected size per scale class and its
// relations, the tube detail level at the threshold boundaries, the strides per level, and the
// round level per band edge and its relations.
#include "src/unbound/render/detail_level.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>

#include "src/unbound/render/camera3d.hpp"

namespace unbound::render3d {
namespace {

constexpr Vec3 k_cam{10.0, -20.0, 30.0};
constexpr Vec3 k_far_point{10.0, -20.0, 5030.0};   // 5000 mm from k_cam
constexpr Vec3 k_twice_far{10.0, -20.0, 10030.0};  // 10000 mm from k_cam
constexpr DetailScale k_persp{.px_per_radian = 1000.0, .ortho_px_per_mm = 0.0};
constexpr DetailScale k_ortho{.px_per_radian = 0.0, .ortho_px_per_mm = 0.5};

TEST(ProjectedSizePx, UnsetScaleIsInfiniteForAnySizeAndPoint) {
    constexpr double k_inf = std::numeric_limits<double>::infinity();
    for (DetailScale const s :
         {DetailScale{}, DetailScale{.px_per_radian = -3.0, .ortho_px_per_mm = -1.0}}) {
        EXPECT_EQ(projectedSizePx(s, k_cam, k_far_point, 50.0), k_inf);
        EXPECT_EQ(projectedSizePx(s, k_cam, k_cam, 0.0), k_inf);
        EXPECT_EQ(projectedSizePx(s, k_cam, k_twice_far, -5.0), k_inf);
    }
}

TEST(ProjectedSizePx, PerspectiveIsSizeTimesScaleOverDistance) {
    EXPECT_NEAR(projectedSizePx(k_persp, k_cam, k_far_point, 50.0), 50.0 * 1000.0 / 5000.0, 1e-12);
}

TEST(ProjectedSizePx, PerspectiveIsProportionalToSizeAndScale) {
    double const base = projectedSizePx(k_persp, k_cam, k_far_point, 50.0);
    EXPECT_NEAR(projectedSizePx(k_persp, k_cam, k_far_point, 150.0), 3.0 * base, 1e-12);
    DetailScale const doubled{.px_per_radian = 2000.0, .ortho_px_per_mm = 0.0};
    EXPECT_NEAR(projectedSizePx(doubled, k_cam, k_far_point, 50.0), 2.0 * base, 1e-12);
}

TEST(ProjectedSizePx, PerspectiveHalvesAtTwiceTheDistance) {
    EXPECT_NEAR(projectedSizePx(k_persp, k_cam, k_twice_far, 50.0),
                0.5 * projectedSizePx(k_persp, k_cam, k_far_point, 50.0), 1e-12);
}

TEST(ProjectedSizePx, PerspectiveDistanceBelowOneMillimetreEqualsOneMillimetre) {
    Vec3 const one_mm{k_cam.x + 1.0, k_cam.y, k_cam.z};
    Vec3 const tenth_mm{k_cam.x, k_cam.y + 0.1, k_cam.z};
    double const at_one = projectedSizePx(k_persp, k_cam, one_mm, 50.0);
    EXPECT_TRUE(std::isfinite(at_one));
    EXPECT_EQ(projectedSizePx(k_persp, k_cam, k_cam, 50.0), at_one);
    EXPECT_EQ(projectedSizePx(k_persp, k_cam, tenth_mm, 50.0), at_one);
}

TEST(ProjectedSizePx, OrthographicIsSizeTimesScaleIndependentOfPoint) {
    double const at_cam = projectedSizePx(k_ortho, k_cam, k_cam, 50.0);
    EXPECT_NEAR(at_cam, 50.0 * 0.5, 1e-12);
    EXPECT_EQ(projectedSizePx(k_ortho, k_cam, k_far_point, 50.0), at_cam);
    EXPECT_EQ(projectedSizePx(k_ortho, k_cam, k_twice_far, 50.0), at_cam);
}

TEST(ProjectedSizePx, BothPositiveUsesOrthographic) {
    DetailScale const both{.px_per_radian = 1000.0, .ortho_px_per_mm = 0.5};
    EXPECT_EQ(projectedSizePx(both, k_cam, k_far_point, 50.0),
              projectedSizePx(k_ortho, k_cam, k_far_point, 50.0));
    EXPECT_EQ(projectedSizePx(both, k_cam, k_twice_far, 50.0),
              projectedSizePx(k_ortho, k_cam, k_twice_far, 50.0));
}

TEST(ProjectedSizePx, NonPositiveSizeIsZeroForASetScale) {
    for (DetailScale const s : {k_persp, k_ortho}) {
        EXPECT_EQ(projectedSizePx(s, k_cam, k_far_point, 0.0), 0.0);
        EXPECT_EQ(projectedSizePx(s, k_cam, k_far_point, -7.0), 0.0);
        EXPECT_EQ(projectedSizePx(s, k_cam, k_cam, -7.0), 0.0);
    }
}

TEST(TubeDetailLevel, BoundariesFollowTheConstants) {
    EXPECT_EQ(tubeDetailLevel(0.0), DetailLevel::k_far);
    EXPECT_EQ(tubeDetailLevel(std::nextafter(k_tube_mid_radius_px, 0.0)), DetailLevel::k_far);
    EXPECT_EQ(tubeDetailLevel(k_tube_mid_radius_px), DetailLevel::k_mid);
    EXPECT_EQ(tubeDetailLevel(std::nextafter(k_tube_near_radius_px, 0.0)), DetailLevel::k_mid);
    EXPECT_EQ(tubeDetailLevel(k_tube_near_radius_px), DetailLevel::k_near);
}

TEST(TubeDetailLevel, InfinityAndNanAreNear) {
    EXPECT_EQ(tubeDetailLevel(std::numeric_limits<double>::infinity()), DetailLevel::k_near);
    EXPECT_EQ(tubeDetailLevel(std::numeric_limits<double>::quiet_NaN()), DetailLevel::k_near);
}

TEST(TubeDetailLevel, MidThresholdIsBelowNearThreshold) {
    EXPECT_LT(k_tube_mid_radius_px, k_tube_near_radius_px);
}

TEST(TubeDetailStride, IsOneTwoFourAndIncreasesTowardFar) {
    EXPECT_EQ(tubeDetailStride(DetailLevel::k_near), 1U);
    EXPECT_EQ(tubeDetailStride(DetailLevel::k_mid), 2U);
    EXPECT_EQ(tubeDetailStride(DetailLevel::k_far), 4U);
    EXPECT_LT(tubeDetailStride(DetailLevel::k_near), tubeDetailStride(DetailLevel::k_mid));
    EXPECT_LT(tubeDetailStride(DetailLevel::k_mid), tubeDetailStride(DetailLevel::k_far));
}

constexpr std::size_t k_highest_round = k_round_level_count - 1;

// The radius in pixels at which level `i`'s chord gap reaches the bound, from the documented
// formula.
double roundBandEdgePx(std::size_t i) {
    return k_round_chord_px /
           (1.0 - std::cos(std::numbers::pi / static_cast<double>(k_round_level_segments[i])));
}

TEST(RoundLevelSegments, StrictlyRising) {
    for (std::size_t i = 1; i < k_round_level_count; ++i) {
        EXPECT_LT(k_round_level_segments[i - 1], k_round_level_segments[i]) << i;
    }
}

TEST(RoundLevelRings, IsHalfTheSegmentsOfEachLevel) {
    for (std::size_t i = 0; i < k_round_level_count; ++i) {
        EXPECT_EQ(roundLevelRings(i) * 2, k_round_level_segments[i]) << i;
    }
}

TEST(RoundDetailLevel, NonPositiveRadiusIsLevelZero) {
    EXPECT_EQ(roundDetailLevel(0.0), 0U);
    EXPECT_EQ(roundDetailLevel(-0.0), 0U);
    EXPECT_EQ(roundDetailLevel(-1.0), 0U);
    EXPECT_EQ(roundDetailLevel(-std::numeric_limits<double>::infinity()), 0U);
}

TEST(RoundDetailLevel, InfinityAndNanAreTheHighestLevel) {
    EXPECT_EQ(roundDetailLevel(std::numeric_limits<double>::infinity()), k_highest_round);
    EXPECT_EQ(roundDetailLevel(std::numeric_limits<double>::quiet_NaN()), k_highest_round);
}

TEST(RoundDetailLevel, VeryLargeFiniteRadiusIsTheHighestLevel) {
    EXPECT_EQ(roundDetailLevel(1e12), k_highest_round);
    EXPECT_EQ(roundDetailLevel(std::numeric_limits<double>::max()), k_highest_round);
}

TEST(RoundDetailLevel, JustInsideAndJustOutsideEachBandEdge) {
    for (std::size_t i = 0; i < k_highest_round; ++i) {
        double const edge = roundBandEdgePx(i);
        EXPECT_EQ(roundDetailLevel(edge * (1.0 - 1e-6)), i) << i;
        EXPECT_EQ(roundDetailLevel(edge * (1.0 + 1e-6)), i + 1) << i;
    }
}

TEST(RoundDetailLevel, InsideEachBand) {
    double lower = 0.0;
    for (std::size_t i = 0; i < k_highest_round; ++i) {
        double const upper = roundBandEdgePx(i);
        EXPECT_EQ(roundDetailLevel(0.5 * (lower + upper)), i) << i;
        lower = upper;
    }
    EXPECT_EQ(roundDetailLevel(2.0 * lower), k_highest_round);
}

TEST(RoundDetailLevel, NeverFallsAndLowerLevelsMeetTheGapBound) {
    std::size_t previous = 0;
    for (double r = 0.01; r < 1e4; r *= 1.01) {
        std::size_t const level = roundDetailLevel(r);
        ASSERT_LT(level, k_round_level_count) << r;
        EXPECT_GE(level, previous) << r;
        if (level < k_highest_round) {
            double const gap =
                r * (1.0 - std::cos(std::numbers::pi /
                                    static_cast<double>(k_round_level_segments[level])));
            EXPECT_LE(gap, k_round_chord_px) << r;
        }
        previous = level;
    }
}

// The draw path in pure code: a 25 mm radius receding from 0.2 m to 200 m under a perspective
// scale.
TEST(RoundDetailLevelSmoke, RecedingRadiusCoarsensFromHighestToZero) {
    constexpr DetailScale k_720p_60deg{.px_per_radian = 720.0 / (std::numbers::pi / 3.0),
                                       .ortho_px_per_mm = 0.0};
    constexpr double k_radius_mm = 25.0;
    std::size_t previous = k_highest_round;
    std::size_t first = 0;
    std::size_t last = 0;
    bool started = false;
    for (double d = 200.0; d <= 200000.0; d *= 1.05) {
        Vec3 const at{k_cam.x, k_cam.y, k_cam.z + d};
        std::size_t const level =
            roundDetailLevel(projectedSizePx(k_720p_60deg, k_cam, at, k_radius_mm));
        if (!started) {
            first = level;
            started = true;
        }
        EXPECT_LE(level, previous) << d;
        previous = level;
        last = level;
    }
    EXPECT_EQ(first, k_highest_round);
    EXPECT_EQ(last, 0U);
    EXPECT_EQ(roundDetailLevel(projectedSizePx(DetailScale{}, k_cam, k_far_point, k_radius_mm)),
              k_highest_round);
}

}  // namespace
}  // namespace unbound::render3d
