#include "src/unbound/render/bounds_grid_tuning.hpp"

#include "gtest/gtest.h"

namespace unbound::render {
namespace {

constexpr double k_d = boundsGridDrawDistanceMm(k_bounds_grid_distance_default_m);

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
