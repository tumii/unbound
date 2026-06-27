#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <vector>

#include "src/fpsz/physics/collision.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/suit.hpp"

namespace fpsz {
namespace {

// Deterministic (seeded) pseudo-random points scattered across a square
// arena -- representative of bodies spread across a real map, not
// artificially clustered (which would short-circuit overlap checks
// early) or artificially exactly-overlapping (which would force every
// substep to run unrealistically often).
std::vector<Vec3d> scatteredPositions(int count, double spread_mm, unsigned seed) {
    std::vector<Vec3d> positions(count);
    std::srand(seed);
    auto const rand01 = [] { return static_cast<double>(std::rand()) / RAND_MAX; };
    for (int i = 0; i < count; ++i) {
        positions[i] =
            Vec3d{(rand01() - 0.5) * spread_mm, (rand01() - 0.5) * spread_mm, rand01() * spread_mm};
    }
    return positions;
}

// Each start position plus a small random per-tick displacement (up to
// max_step_mm in each axis) -- representative of one tick's actual
// motion (even a 130 m/s projectile only covers ~1300mm per 10ms tick),
// not two independently-random points (which would wildly overstate
// the relative displacement the sweep has to cover, and therefore the
// substep count, between a typical pair).
std::vector<Vec3d> displacedBy(std::vector<Vec3d> const& starts, double max_step_mm,
                               unsigned seed) {
    std::vector<Vec3d> ends(starts.size());
    std::srand(seed);
    auto const rand_delta = [&] {
        return (static_cast<double>(std::rand()) / RAND_MAX * 2.0 - 1.0) * max_step_mm;
    };
    for (std::size_t i = 0; i < starts.size(); ++i) {
        ends[i] = starts[i] + Vec3d{rand_delta(), rand_delta(), rand_delta()};
    }
    return ends;
}

constexpr double k_arena_spread_mm = 800'000.0;  // matches the existing 800x800m map
// The ego's launch speed is the fastest thing currently in the
// simulation (~130 m/s); at 100Hz that's ~1300mm/tick -- a realistic
// upper bound for how far any one body moves in a single tick.
constexpr double k_max_per_tick_step_mm = 1300.0;

}  // namespace

// These are safeguard probes, not correctness tests: the current
// ball-vs-ball/ball-vs-capsule checks are a brute-force sweep over
// every pair (no broad phase yet -- see collision.hpp's doc comment),
// which is fine at the handful of projectiles this PoC has been tested
// with, but won't necessarily hold up at a stated future scale (e.g. a
// 64-player match with up to 1024 simultaneous projectiles). Each test
// exercises the real sweptSphere*Overlap primitives at that scale and
// compares the result against the real per-tick time budget
// (kPhysicsTickSeconds, 100Hz) with a soft EXPECT (not a fatal ASSERT),
// so a failure here is the literal "warning" this is meant to give --
// it means the broad phase mentioned in collision.hpp needs to happen
// before this scale is real, not a crash in the test runner.
TEST(CollisionPerformanceTest, BallVsBallSweepFitsTickBudgetAt1024Projectiles) {
    constexpr int k_projectile_count = 1024;
    double const ball_radius_mm = TestBall{}.collisionVolume().radius_mm;

    std::vector<Vec3d> const starts = scatteredPositions(k_projectile_count, k_arena_spread_mm, 1);
    std::vector<Vec3d> const ends = displacedBy(starts, k_max_per_tick_step_mm, 2);

    auto const begin = std::chrono::steady_clock::now();
    int hits = 0;
    for (int i = 0; i < k_projectile_count; ++i) {
        for (int j = i + 1; j < k_projectile_count; ++j) {
            Vec3d normal{};
            double penetration = 0.0;
            double hit_t = 0.0;
            if (sweptSphereSphereOverlap(starts[i], ends[i], ball_radius_mm, starts[j], ends[j],
                                         ball_radius_mm, &hit_t, &normal, &penetration)) {
                ++hits;
            }
        }
    }
    double const elapsed_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    double const tick_budget_ms = k_physics_tick_seconds.numerical_value_in(s) * 1000.0;

    std::cerr << "[CollisionPerformanceTest] "
              << (k_projectile_count * (k_projectile_count - 1) / 2) << " ball-vs-ball pairs ("
              << hits << " hits) in " << elapsed_ms << " ms (tick budget: " << tick_budget_ms
              << " ms)\n";

    EXPECT_LT(elapsed_ms, tick_budget_ms)
        << "ball-vs-ball collision alone exceeds the 100Hz tick budget at " << k_projectile_count
        << " projectiles -- needs a broad phase (spatial grid/BVH) before running at this "
           "scale, not just a faster narrow phase.";
}

TEST(CollisionPerformanceTest, BallVsCapsuleSweepFitsTickBudgetAt64CapsulesAnd1024Projectiles) {
    constexpr int k_projectile_count = 1024;
    constexpr int k_capsule_count = 64;
    double const ball_radius_mm = TestBall{}.collisionVolume().radius_mm;
    LightSuit const suit;
    double const capsule_segment_length_mm = suit.collisionVolume().segment_length_mm;

    std::vector<Vec3d> const ball_starts =
        scatteredPositions(k_projectile_count, k_arena_spread_mm, 3);
    std::vector<Vec3d> const ball_ends = displacedBy(ball_starts, k_max_per_tick_step_mm, 4);
    // Ego top running speed (10 m/s, ~100mm/tick) is far slower than a
    // fired projectile -- the per-tick step here is deliberately small
    // relative to the balls' to reflect that.
    std::vector<Vec3d> const capsule_bottom_starts =
        scatteredPositions(k_capsule_count, k_arena_spread_mm, 5);
    std::vector<Vec3d> const capsule_bottom_ends = displacedBy(capsule_bottom_starts, 100.0, 6);

    auto const begin = std::chrono::steady_clock::now();
    int hits = 0;
    for (int i = 0; i < k_projectile_count; ++i) {
        for (int c = 0; c < k_capsule_count; ++c) {
            Vec3d const cap_offset{0.0, 0.0, capsule_segment_length_mm};
            Vec3d const top_start = capsule_bottom_starts[c] + cap_offset;
            Vec3d const top_end = capsule_bottom_ends[c] + cap_offset;
            Vec3d normal{};
            double penetration = 0.0;
            double hit_t = 0.0;
            if (sweptSphereCapsuleOverlap(ball_starts[i], ball_ends[i], ball_radius_mm,
                                          capsule_bottom_starts[c], capsule_bottom_ends[c],
                                          top_start, top_end, suit.radiusMm(), &hit_t, &normal,
                                          &penetration)) {
                ++hits;
            }
        }
    }
    double const elapsed_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    double const tick_budget_ms = k_physics_tick_seconds.numerical_value_in(s) * 1000.0;

    std::cerr << "[CollisionPerformanceTest] " << (k_projectile_count * k_capsule_count)
              << " ball-vs-capsule pairs (" << hits << " hits) in " << elapsed_ms
              << " ms (tick budget: " << tick_budget_ms << " ms)\n";

    EXPECT_LT(elapsed_ms, tick_budget_ms)
        << "ball-vs-capsule collision alone exceeds the 100Hz tick budget at " << k_capsule_count
        << " capsules and " << k_projectile_count << " projectiles.";
}

}  // namespace fpsz
