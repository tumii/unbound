/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/bounds_grid_tuning.hpp"

#include <climits>
#include <cstddef>
#include <vector>

#include "gtest/gtest.h"

namespace unbound::render {
namespace {

constexpr double k_d = boundsGridDrawDistanceMm(k_bounds_grid_distance_default_m);

// --- boundsGridDrawDistanceMm / boundsGridFadeFullMm ---------------------------------------

TEST(BoundsGridDrawDistanceMmTest, InRangeIsTheSettingInMillimetres) {
    for (int const m : {0, 1, 199, 200}) {
        EXPECT_DOUBLE_EQ(boundsGridDrawDistanceMm(m), m * 1000.0) << m;
    }
}

TEST(BoundsGridDrawDistanceMmTest, BelowTheRangeIsZero) {
    EXPECT_DOUBLE_EQ(boundsGridDrawDistanceMm(-1), 0.0);
    EXPECT_DOUBLE_EQ(boundsGridDrawDistanceMm(INT_MIN), 0.0);
}

TEST(BoundsGridDrawDistanceMmTest, AboveTheRangeIsTheMaximum) {
    double const max_mm = k_bounds_grid_distance_max_m * 1000.0;
    EXPECT_DOUBLE_EQ(boundsGridDrawDistanceMm(k_bounds_grid_distance_max_m + 1), max_mm);
    EXPECT_DOUBLE_EQ(boundsGridDrawDistanceMm(INT_MAX), max_mm);
}

TEST(BoundsGridDrawDistanceMmTest, DocumentedDefaultAndMaximum) {
    EXPECT_EQ(k_bounds_grid_distance_default_m, 50);
    EXPECT_EQ(k_bounds_grid_distance_max_m, 200);
}

TEST(BoundsGridDrawDistanceMmTest, NonDecreasingOverTheWholeIntRange) {
    std::vector<int> const samples = {INT_MIN, -1000000, -1,  0,       1,      50,
                                      199,     200,      201, 1000000, INT_MAX};
    for (std::size_t i = 1; i < samples.size(); ++i) {
        EXPECT_LE(boundsGridDrawDistanceMm(samples[i - 1]), boundsGridDrawDistanceMm(samples[i]))
            << samples[i];
    }
}

TEST(BoundsGridFadeFullMmTest, IsHalfTheDrawDistance) {
    for (double const d : {0.0, 1.0, 50000.0, 200000.0}) {
        EXPECT_DOUBLE_EQ(boundsGridFadeFullMm(d), d / 2.0) << d;
    }
}

TEST(BoundsGridFadeFullMmTest, NegativeDrawDistanceIsZero) {
    EXPECT_DOUBLE_EQ(boundsGridFadeFullMm(-1.0), 0.0);
    EXPECT_DOUBLE_EQ(boundsGridFadeFullMm(-50000.0), 0.0);
}

TEST(BoundsGridFadeTest, NonPositiveDrawDistanceIsZeroEverywhere) {
    for (double const d : {0.0, -1.0}) {
        for (double const x : {0.0, 1.0, 1.0e6}) {
            EXPECT_FLOAT_EQ(boundsGridFade(x, d), 0.0f) << d << " " << x;
        }
    }
}

TEST(BoundsGridFadeTest, ClassesHoldAtDefaultOneMetreAndMaximum) {
    for (double const d : {k_d, boundsGridDrawDistanceMm(1),
                           boundsGridDrawDistanceMm(k_bounds_grid_distance_max_m)}) {
        double const full = boundsGridFadeFullMm(d);
        EXPECT_EQ(boundsGridFade(0.0, d), 1.0f) << d;
        EXPECT_EQ(boundsGridFade(full - 1.0, d), 1.0f) << d;
        EXPECT_EQ(boundsGridFade(full, d), 1.0f) << d;
        EXPECT_EQ(boundsGridFade(d, d), 0.0f) << d;
        EXPECT_EQ(boundsGridFade(d + 1.0, d), 0.0f) << d;
        EXPECT_FLOAT_EQ(boundsGridFade((full + d) / 2.0, d), 0.5f) << d;
        // One millimetre past full, 1 - smoothstep differs from 1 by less than a float ulp for
        // the larger D, so the float result may round to 1; strictness is checked at D - 1 and
        // at a tenth of the way into the band.
        float const just_past_full = boundsGridFade(full + 1.0, d);
        EXPECT_GT(just_past_full, 0.0f) << d;
        EXPECT_LE(just_past_full, 1.0f) << d;
        for (double const x : {full + (d - full) / 10.0, d - 1.0}) {
            float const fade = boundsGridFade(x, d);
            EXPECT_GT(fade, 0.0f) << d << " " << x;
            EXPECT_LT(fade, 1.0f) << d << " " << x;
        }
        EXPECT_EQ(boundsGridFade(-1.0, d), boundsGridFade(0.0, d)) << d;
    }
}

TEST(BoundsGridFadeTest, NonDecreasingInTheDrawDistance) {
    for (double const x : {0.0, 10000.0, 40000.0, 120000.0}) {
        float previous = boundsGridFade(x, boundsGridDrawDistanceMm(0));
        for (int m = 1; m <= k_bounds_grid_distance_max_m; ++m) {
            float const fade = boundsGridFade(x, boundsGridDrawDistanceMm(m));
            EXPECT_GE(fade, previous) << x << " " << m;
            previous = fade;
        }
    }
}

TEST(BoundsGridFadeTest, ZeroDistanceIsFullyOpaque) {
    EXPECT_FLOAT_EQ(boundsGridFade(0.0, k_d), 1.0f);
}

TEST(BoundsGridFadeTest, AtOrInsideTheFullDistanceIsFullyOpaque) {
    double const full = boundsGridFadeFullMm(k_d);
    EXPECT_FLOAT_EQ(boundsGridFade(full, k_d), 1.0f);
    EXPECT_FLOAT_EQ(boundsGridFade(full - 1.0, k_d), 1.0f);
}

TEST(BoundsGridFadeTest, AtOrBeyondTheDrawDistanceIsFullyTransparent) {
    EXPECT_FLOAT_EQ(boundsGridFade(k_d, k_d), 0.0f);
    EXPECT_FLOAT_EQ(boundsGridFade(k_d + 1000.0, k_d), 0.0f);
}

TEST(BoundsGridFadeTest, MidpointIsStrictlyBetweenZeroAndOne) {
    double const midpoint = (boundsGridFadeFullMm(k_d) + k_d) / 2.0;
    float const fade = boundsGridFade(midpoint, k_d);
    EXPECT_GT(fade, 0.0f);
    EXPECT_LT(fade, 1.0f);
}

TEST(BoundsGridFadeTest, MonotoneNonIncreasingOverASampledSweep) {
    float previous = boundsGridFade(0.0, k_d);
    for (int i = 1; i <= 40; ++i) {
        double const distance_mm = k_d * 1.5 * (static_cast<double>(i) / 40.0);
        float const fade = boundsGridFade(distance_mm, k_d);
        EXPECT_LE(fade, previous + 1e-6f) << "distance_mm=" << distance_mm;
        previous = fade;
    }
}

TEST(BoundsGridFadeTest, NegativeInputIsTreatedAsZero) {
    EXPECT_FLOAT_EQ(boundsGridFade(-500.0, k_d), boundsGridFade(0.0, k_d));
}

TEST(BoundsGridFadeTest, ZeroDrawDistanceNeverDraws) {
    EXPECT_FLOAT_EQ(boundsGridFade(0.0, 0.0), 0.0f);
    EXPECT_FLOAT_EQ(boundsGridFade(1.0e6, 0.0), 0.0f);
}

// --- overviewRingWidthMm --------------------------------------------------------------------

struct RingCase {
    double half_mm;
    int height_px;
};

constexpr RingCase k_ring_cases[] = {
    {100.0, 2160},    {1000.0, 720},   {50000.0, 720}, {50000.0, 1080},
    {150000.0, 1080}, {400000.0, 720}, {1.0e6, 480},
};

double pixelTermMm(double half_mm, int height_px) {
    return k_bounds_overview_ring_min_px * 2.0 * half_mm / static_cast<double>(height_px);
}

TEST(OverviewRingWidthTest, NeverNarrowerThanTheWorldWidth) {
    for (RingCase const& c : k_ring_cases) {
        EXPECT_GE(overviewRingWidthMm(c.half_mm, c.height_px), k_bounds_overview_ring_width_mm);
    }
}

TEST(OverviewRingWidthTest, AlwaysCoversAtLeastTheMinimumPixels) {
    for (RingCase const& c : k_ring_cases) {
        double const w = overviewRingWidthMm(c.half_mm, c.height_px);
        EXPECT_GE(w * c.height_px / (2.0 * c.half_mm),
                  k_bounds_overview_ring_min_px * (1.0 - 1e-12))
            << c.half_mm << " / " << c.height_px;
    }
}

TEST(OverviewRingWidthTest, IsTheWorldWidthWhenThePixelTermIsBelowIt) {
    // A small half-height on a tall viewport: the pixel term is tiny.
    double const half = k_bounds_overview_ring_width_mm / 100.0;
    int const height = 2160;
    ASSERT_LT(pixelTermMm(half, height), k_bounds_overview_ring_width_mm);
    EXPECT_EQ(overviewRingWidthMm(half, height), k_bounds_overview_ring_width_mm);
}

TEST(OverviewRingWidthTest, IsThePixelTermWhenItIsAboveTheWorldWidth) {
    double const half = k_bounds_overview_ring_width_mm * 1000.0;
    int const height = 720;
    ASSERT_GT(pixelTermMm(half, height), k_bounds_overview_ring_width_mm);
    EXPECT_DOUBLE_EQ(overviewRingWidthMm(half, height), pixelTermMm(half, height));
}

TEST(OverviewRingWidthTest, NonDecreasingInHalfHeight) {
    double previous = overviewRingWidthMm(1.0, 1080);
    for (double half = 1.0; half < 1.0e7; half *= 1.5) {
        double const w = overviewRingWidthMm(half, 1080);
        EXPECT_GE(w, previous) << half;
        previous = w;
    }
}

TEST(OverviewRingWidthTest, NonIncreasingInViewportHeight) {
    double const half = 300000.0;
    double previous = overviewRingWidthMm(half, 1);
    for (int height = 2; height <= 8192; height *= 2) {
        double const w = overviewRingWidthMm(half, height);
        EXPECT_LE(w, previous) << height;
        previous = w;
    }
}

TEST(OverviewRingWidthTest, IsUsableInAConstantExpression) {
    static_assert(overviewRingWidthMm(1.0, 1080) >= k_bounds_overview_ring_width_mm);
    SUCCEED();
}

}  // namespace
}  // namespace unbound::render
