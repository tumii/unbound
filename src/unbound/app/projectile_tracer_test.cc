#include "src/unbound/app/projectile_tracer.hpp"

#include <array>

#include "gtest/gtest.h"
#include "src/unbound/render3d/camera3d.hpp"

namespace unbound::app {
namespace {

using render3d::Vec3;

TEST(LerpVec3Test, EndpointsAndMidpoint) {
    Vec3 const a{0.0, 0.0, 0.0};
    Vec3 const b{10.0, -20.0, 4.0};
    EXPECT_EQ(lerpVec3(a, b, 0.0).x, a.x);
    EXPECT_EQ(lerpVec3(a, b, 1.0).y, b.y);
    Vec3 const mid = lerpVec3(a, b, 0.5);
    EXPECT_DOUBLE_EQ(mid.x, 5.0);
    EXPECT_DOUBLE_EQ(mid.y, -10.0);
    EXPECT_DOUBLE_EQ(mid.z, 2.0);
}

TracerParams defaultParams() {
    return TracerParams{/*base_radius_mm=*/10.0, /*fill_step_mm=*/10.0,
                        /*max_fill_per_segment=*/64, /*head_alpha=*/0.5f,
                        /*tail_radius_scale=*/0.5};
}

// Head-first path point at a given position and age (ns before now); the tests
// fix now at 0 so age is just the negated timestamp.
TracerPathPoint at(Vec3 position, std::int64_t age_ns) {
    return TracerPathPoint{position, -age_ns};
}

TEST(BuildTracerStreakTest, EmptyForDegeneratePaths) {
    std::array<TracerPathPoint, 1> const single{at({0.0, 0.0, 0.0}, 0)};
    EXPECT_TRUE(
        buildTracerStreak(single, defaultParams(), /*window_ns=*/1000, /*now_ns=*/0).empty());

    std::array<TracerPathPoint, 2> const zero_len{at({1.0, 1.0, 1.0}, 0), at({1.0, 1.0, 1.0}, 100)};
    EXPECT_TRUE(
        buildTracerStreak(zero_len, defaultParams(), /*window_ns=*/1000, /*now_ns=*/0).empty());
}

TEST(BuildTracerStreakTest, FillsGapAtRoughlyOneStep) {
    // Head at origin, a single path point 50 mm back along +x. With a 10 mm
    // step that is 5 fills; consecutive samples stay within one step so the
    // tube reads continuous. Window comfortably covers the path's age.
    std::array<TracerPathPoint, 2> const path{at({0.0, 0.0, 0.0}, 0), at({-50.0, 0.0, 0.0}, 100)};
    auto const samples = buildTracerStreak(path, defaultParams(), /*window_ns=*/1000, /*now_ns=*/0);
    ASSERT_EQ(samples.size(), 5u);
    double prev_x = 0.0;
    for (auto const& s : samples) {
        EXPECT_LE(std::abs(s.center.x - prev_x), 10.0 + 1e-9);
        prev_x = s.center.x;
    }
}

TEST(BuildTracerStreakTest, AlphaAndRadiusFadeFromHeadToTail) {
    std::array<TracerPathPoint, 2> const path{at({0.0, 0.0, 0.0}, 0), at({-50.0, 0.0, 0.0}, 100)};
    auto const samples = buildTracerStreak(path, defaultParams(), /*window_ns=*/1000, /*now_ns=*/0);
    ASSERT_GE(samples.size(), 2u);
    // Monotonic fade: each sample dimmer and no larger than the one ahead of it.
    for (std::size_t i = 1; i < samples.size(); ++i) {
        EXPECT_LT(samples[i].alpha, samples[i - 1].alpha);
        EXPECT_LE(samples[i].radius_mm, samples[i - 1].radius_mm + 1e-9);
    }
    // Front sample near full head alpha; none exceeds it.
    EXPECT_LE(samples.front().alpha, 0.5f);
    EXPECT_GT(samples.front().alpha, 0.4f);
}

TEST(BuildTracerStreakTest, DropsSamplesPastTimeWindow) {
    // A 1000 mm / 1000 ns segment with a 100 ns window: only the newest tenth
    // (by age) survives, so nothing older than that -- i.e. |x| < 100 mm -- is
    // emitted, and the streak is non-empty.
    std::array<TracerPathPoint, 2> const path{at({0.0, 0.0, 0.0}, 0),
                                              at({-1000.0, 0.0, 0.0}, 1000)};
    auto const samples = buildTracerStreak(path, defaultParams(), /*window_ns=*/100, /*now_ns=*/0);
    for (auto const& s : samples) {
        EXPECT_LT(std::abs(s.center.x), 100.0);
    }
    EXPECT_FALSE(samples.empty());
}

TEST(BuildTracerStreakTest, CapsFillPerSegment) {
    TracerParams params = defaultParams();
    params.max_fill_per_segment = 3;
    params.fill_step_mm = 1.0;  // would want ~90 fills over a 90 mm segment
    std::array<TracerPathPoint, 2> const path{at({0.0, 0.0, 0.0}, 0), at({-90.0, 0.0, 0.0}, 90)};
    // Window far larger than the path's age so the cap, not the window, bounds it.
    auto const samples = buildTracerStreak(path, params, /*window_ns=*/1'000'000, /*now_ns=*/0);
    EXPECT_EQ(samples.size(), 3u);
}

}  // namespace
}  // namespace unbound::app
