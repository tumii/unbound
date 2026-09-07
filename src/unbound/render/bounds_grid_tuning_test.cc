#include "src/unbound/render/bounds_grid_tuning.hpp"

#include "gtest/gtest.h"

namespace unbound::render {
namespace {

TEST(BoundsGridFadeTest, ZeroDistanceIsFullyOpaque) { EXPECT_FLOAT_EQ(boundsGridFade(0.0), 1.0f); }

TEST(BoundsGridFadeTest, AtOrInsideTheFullDistanceIsFullyOpaque) {
    EXPECT_FLOAT_EQ(boundsGridFade(k_bounds_fade_full_mm), 1.0f);
    EXPECT_FLOAT_EQ(boundsGridFade(k_bounds_fade_full_mm - 1.0), 1.0f);
}

TEST(BoundsGridFadeTest, AtOrBeyondTheStartDistanceIsFullyTransparent) {
    EXPECT_FLOAT_EQ(boundsGridFade(k_bounds_fade_start_mm), 0.0f);
    EXPECT_FLOAT_EQ(boundsGridFade(k_bounds_fade_start_mm + 1000.0), 0.0f);
}

TEST(BoundsGridFadeTest, MidpointIsStrictlyBetweenZeroAndOne) {
    double const midpoint = (k_bounds_fade_full_mm + k_bounds_fade_start_mm) / 2.0;
    float const fade = boundsGridFade(midpoint);
    EXPECT_GT(fade, 0.0f);
    EXPECT_LT(fade, 1.0f);
}

TEST(BoundsGridFadeTest, MonotoneNonIncreasingOverASampledSweep) {
    float previous = boundsGridFade(0.0);
    for (int i = 1; i <= 40; ++i) {
        double const distance_mm = k_bounds_fade_start_mm * 1.5 * (static_cast<double>(i) / 40.0);
        float const fade = boundsGridFade(distance_mm);
        EXPECT_LE(fade, previous + 1e-6f) << "distance_mm=" << distance_mm;
        previous = fade;
    }
}

TEST(BoundsGridFadeTest, NegativeInputIsTreatedAsZero) {
    EXPECT_FLOAT_EQ(boundsGridFade(-500.0), boundsGridFade(0.0));
}

}  // namespace
}  // namespace unbound::render
