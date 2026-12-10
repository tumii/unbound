/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/projectile_tracer.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/camera3d.hpp"

namespace unbound::ui {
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

// buildTracerCones: one truncated cone per consecutive path pair, head
// side first, radius/alpha faded by age off the SAME formula buildTracerStreak's ramp uses --
// asserted here relative to `params`, never as literals.

void expectVec3Near(render3d::Vec3 const& a, render3d::Vec3 const& b, double eps = 1e-9) {
    EXPECT_NEAR(a.x, b.x, eps);
    EXPECT_NEAR(a.y, b.y, eps);
    EXPECT_NEAR(a.z, b.z, eps);
}

// The doc's own age -> radius/alpha ramp, so every test below states its expectation in terms of
// `params` rather than a re-derived literal.
double expectedRadiusAtAge(TracerParams const& params, std::int64_t age_ns,
                           std::int64_t window_ns) {
    double const a = static_cast<double>(age_ns) / static_cast<double>(window_ns);
    return params.base_radius_mm * (1.0 + (params.tail_radius_scale - 1.0) * a);
}

float expectedAlphaAtAge(TracerParams const& params, std::int64_t age_ns, std::int64_t window_ns) {
    double const a = static_cast<double>(age_ns) / static_cast<double>(window_ns);
    return params.head_alpha * static_cast<float>(1.0 - a);
}

TEST(BuildTracerConesTest, EmptyForFewerThanTwoPoints) {
    std::span<TracerPathPoint const> const empty_path;
    EXPECT_TRUE(
        buildTracerCones(empty_path, defaultParams(), /*window_ns=*/1000, /*now_ns=*/0).empty());

    std::array<TracerPathPoint, 1> const single{at({0.0, 0.0, 0.0}, 0)};
    EXPECT_TRUE(
        buildTracerCones(single, defaultParams(), /*window_ns=*/1000, /*now_ns=*/0).empty());
}

TEST(BuildTracerConesTest, WindowNotPositiveIsEmptyRegardlessOfThePath) {
    std::array<TracerPathPoint, 2> const path{at({0.0, 0.0, 0.0}, 0), at({100.0, 0.0, 0.0}, 200)};
    EXPECT_TRUE(buildTracerCones(path, defaultParams(), /*window_ns=*/0, /*now_ns=*/0).empty());
    EXPECT_TRUE(buildTracerCones(path, defaultParams(), /*window_ns=*/-5, /*now_ns=*/0).empty());
}

TEST(BuildTracerConesTest, AllPointsOlderThanTheWindowIsEmpty) {
    std::array<TracerPathPoint, 2> const path{at({0.0, 0.0, 0.0}, 1500),
                                              at({100.0, 0.0, 0.0}, 2500)};
    EXPECT_TRUE(buildTracerCones(path, defaultParams(), /*window_ns=*/1000, /*now_ns=*/0).empty());
}

TEST(BuildTracerConesTest, TwoPointsInsideTheWindowProduceOneUnclippedCone) {
    TracerParams const params = defaultParams();
    std::int64_t const window_ns = 1000;
    std::array<TracerPathPoint, 2> const path{at({0.0, 0.0, 0.0}, 0), at({100.0, 0.0, 0.0}, 200)};

    auto const cones = buildTracerCones(path, params, window_ns, /*now_ns=*/0);
    ASSERT_EQ(cones.size(), 1u);
    TracerCone const& cone = cones.front();

    expectVec3Near(cone.start, path[0].position);
    expectVec3Near(cone.end, path[1].position);
    EXPECT_NEAR(cone.start_radius_mm, expectedRadiusAtAge(params, 0, window_ns), 1e-9);
    EXPECT_NEAR(cone.start_alpha, expectedAlphaAtAge(params, 0, window_ns), 1e-6);
    EXPECT_NEAR(cone.end_radius_mm, expectedRadiusAtAge(params, 200, window_ns), 1e-9);
    EXPECT_NEAR(cone.end_alpha, expectedAlphaAtAge(params, 200, window_ns), 1e-6);
}

// Boundary case of the same two-point shape (a round that died on its spawn tick has exactly this
// kind of trail): the older point sits just inside the window
// edge rather than comfortably inside it, and still draws exactly one cone, not zero.
TEST(BuildTracerConesTest, TwoPointTrailAtTheWindowEdgeStillDrawsOneCone) {
    TracerParams const params = defaultParams();
    std::int64_t const window_ns = 1000;
    std::array<TracerPathPoint, 2> const path{at({0.0, 0.0, 0.0}, 0),
                                              at({100.0, 0.0, 0.0}, window_ns - 1)};

    auto const cones = buildTracerCones(path, params, window_ns, /*now_ns=*/0);
    ASSERT_EQ(cones.size(), 1u);
}

TEST(BuildTracerConesTest,
     ASegmentStraddlingTheWindowEdgeIsClippedThereWithZeroAlphaAndTailRadius) {
    TracerParams const params = defaultParams();
    std::int64_t const window_ns = 1000;
    // p0 -> p1 fully inside the window; p1 -> p2 straddles the edge (p2 is well past it).
    std::array<TracerPathPoint, 3> const path{at({0.0, 0.0, 0.0}, 0), at({100.0, 0.0, 0.0}, 200),
                                              at({600.0, 0.0, 0.0}, 1200)};

    auto const cones = buildTracerCones(path, params, window_ns, /*now_ns=*/0);
    ASSERT_EQ(cones.size(), 2u);

    TracerCone const& first = cones[0];
    expectVec3Near(first.start, path[0].position);
    expectVec3Near(first.end, path[1].position);
    EXPECT_NEAR(first.end_radius_mm, expectedRadiusAtAge(params, 200, window_ns), 1e-9);
    EXPECT_NEAR(first.end_alpha, expectedAlphaAtAge(params, 200, window_ns), 1e-6);

    TracerCone const& clipped = cones[1];
    // Joint continuity: the clipped cone's start is exactly the prior cone's end.
    expectVec3Near(clipped.start, first.end);
    EXPECT_NEAR(clipped.start_radius_mm, first.end_radius_mm, 1e-9);
    EXPECT_NEAR(clipped.start_alpha, first.end_alpha, 1e-6);

    // Clipped at the window edge: position linear in time between p1 (age 200) and p2 (age 1200)
    // at age == window_ns (t = (1000 - 200) / (1200 - 200) = 0.8).
    render3d::Vec3 const expected_clip_position = lerpVec3(path[1].position, path[2].position, 0.8);
    expectVec3Near(clipped.end, expected_clip_position);
    EXPECT_NEAR(clipped.end_alpha, 0.0f, 1e-6);
    EXPECT_NEAR(clipped.end_radius_mm, params.base_radius_mm * params.tail_radius_scale, 1e-9);
}

TEST(BuildTracerConesTest, DuplicatePositionsAreSkippedWhileContinuityHoldsAcrossTheGap) {
    TracerParams const params = defaultParams();
    std::int64_t const window_ns = 1000;
    // p0 -> p1 is zero-length (dropped); p1 -> p2 and p2 -> p3 are real segments.
    std::array<TracerPathPoint, 4> const path{at({0.0, 0.0, 0.0}, 0), at({0.0, 0.0, 0.0}, 100),
                                              at({50.0, 0.0, 0.0}, 200),
                                              at({150.0, 0.0, 0.0}, 300)};

    auto const cones = buildTracerCones(path, params, window_ns, /*now_ns=*/0);
    ASSERT_EQ(cones.size(), 2u);
    expectVec3Near(cones[0].start, path[1].position);
    expectVec3Near(cones[0].end, path[2].position);
    expectVec3Near(cones[1].start, path[2].position);
    expectVec3Near(cones[1].end, path[3].position);
    EXPECT_NEAR(cones[0].end_radius_mm, cones[1].start_radius_mm, 1e-9);
    EXPECT_NEAR(cones[0].end_alpha, cones[1].start_alpha, 1e-6);
}

TEST(BuildTracerConesTest, JointContinuityOverATenPointPath) {
    TracerParams const params = defaultParams();
    std::int64_t const window_ns = 100'000;
    std::array<TracerPathPoint, 10> path{};
    for (std::size_t i = 0; i < path.size(); ++i) {
        path[i] = at({static_cast<double>(i) * 10.0, 0.0, 0.0}, static_cast<std::int64_t>(i) * 100);
    }

    auto const cones = buildTracerCones(path, params, window_ns, /*now_ns=*/0);
    ASSERT_EQ(cones.size(), path.size() - 1);
    for (std::size_t i = 0; i + 1 < cones.size(); ++i) {
        expectVec3Near(cones[i].end, cones[i + 1].start);
        EXPECT_NEAR(cones[i].end_radius_mm, cones[i + 1].start_radius_mm, 1e-9);
        EXPECT_NEAR(cones[i].end_alpha, cones[i + 1].start_alpha, 1e-6);
    }
}

// Ending a path right after its first point at least window_ns old gives the same streak and the
// same cones as the whole path, also across repeated positions at the window edge.
TEST(TracerPathTruncationTest, PointsPastTheFirstAgedOneChangeNothing) {
    std::vector<TracerPathPoint> path;
    for (int i = 0; i < 40; ++i) {
        int const k = i == 21 ? 20 : i;
        path.push_back(at({37.0 * k, 3.0 * k, -2.0 * k}, 25 * i));
    }
    TracerParams const params = defaultParams();
    for (std::int64_t const window_ns : {1, 24, 25, 26, 300, 500, 525, 530, 2'000}) {
        std::size_t keep = path.size();
        for (std::size_t i = 0; i < path.size(); ++i) {
            if (0 - path[i].timestamp_ns >= window_ns) {
                keep = i + 1;
                break;
            }
        }
        std::span<TracerPathPoint const> const whole(path);
        std::span<TracerPathPoint const> const cut = whole.first(keep);

        std::vector<TracerSample> const a = buildTracerStreak(whole, params, window_ns, 0);
        std::vector<TracerSample> const b = buildTracerStreak(cut, params, window_ns, 0);
        ASSERT_EQ(a.size(), b.size()) << window_ns;
        for (std::size_t i = 0; i < a.size(); ++i) {
            EXPECT_EQ(a[i].center.x, b[i].center.x);
            EXPECT_EQ(a[i].center.y, b[i].center.y);
            EXPECT_EQ(a[i].center.z, b[i].center.z);
            EXPECT_EQ(a[i].radius_mm, b[i].radius_mm);
            EXPECT_EQ(a[i].alpha, b[i].alpha);
        }

        std::vector<TracerCone> const c = buildTracerCones(whole, params, window_ns, 0);
        std::vector<TracerCone> const d = buildTracerCones(cut, params, window_ns, 0);
        ASSERT_EQ(c.size(), d.size()) << window_ns;
        for (std::size_t i = 0; i < c.size(); ++i) {
            EXPECT_EQ(c[i].start.x, d[i].start.x);
            EXPECT_EQ(c[i].end.x, d[i].end.x);
            EXPECT_EQ(c[i].end.y, d[i].end.y);
            EXPECT_EQ(c[i].start_radius_mm, d[i].start_radius_mm);
            EXPECT_EQ(c[i].end_radius_mm, d[i].end_radius_mm);
            EXPECT_EQ(c[i].end_alpha, d[i].end_alpha);
        }
    }
}

}  // namespace
}  // namespace unbound::ui
