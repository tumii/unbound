#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

#include "src/fpsz/physics/collision.hpp"
#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/projectile.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"

namespace fpsz {
namespace {

// Deterministic (seeded) pseudo-random points scattered across a square
// arena -- representative of bodies spread across a real map, not
// artificially clustered (which would short-circuit overlap checks
// early) or artificially exactly-overlapping (which would force every
// substep to run unrealistically often).
std::vector<Vec3<Length>> scatteredPositions(int count, double spread_mm, unsigned seed) {
    std::vector<Vec3<Length>> positions(count);
    std::srand(seed);
    auto const rand01 = [] { return static_cast<double>(std::rand()) / RAND_MAX; };
    for (int i = 0; i < count; ++i) {
        positions[i] = Vec3<Length>{(rand01() - 0.5) * spread_mm * mm,
                                    (rand01() - 0.5) * spread_mm * mm, rand01() * spread_mm * mm};
    }
    return positions;
}

// Each start position plus a small random per-tick displacement (up to
// max_step_mm in each axis) -- representative of one tick's actual
// motion (even a 130 m/s projectile only covers ~1300mm per 10ms tick),
// not two independently-random points (which would wildly overstate
// the relative displacement the sweep has to cover, and therefore the
// substep count, between a typical pair).
std::vector<Vec3<Length>> displacedBy(std::vector<Vec3<Length>> const& starts, double max_step_mm,
                                      unsigned seed) {
    std::vector<Vec3<Length>> ends(starts.size());
    std::srand(seed);
    auto const rand_delta = [&] {
        return (static_cast<double>(std::rand()) / RAND_MAX * 2.0 - 1.0) * max_step_mm;
    };
    for (std::size_t i = 0; i < starts.size(); ++i) {
        ends[i] = starts[i] + Vec3<Length>{rand_delta() * mm, rand_delta() * mm, rand_delta() * mm};
    }
    return ends;
}

constexpr double k_arena_spread_mm = 800'000.0;  // matches the existing 800x800m map
// The ego's launch speed is the fastest thing currently in the
// simulation (~130 m/s); at 100Hz that's ~1300mm/tick -- a realistic
// upper bound for how far any one body moves in a single tick.
constexpr double k_max_per_tick_step_mm = 1300.0;

// Perf-arena positions are built as Vec3<Length> (metres); projectile state
// stores affine mm-int points, so round each into that form.
Vec3Point<ExactLength> toPoint(Vec3<Length> const& v) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(v.x.numerical_value_in(mm))),
                                  exactLengthFromMm(std::llround(v.y.numerical_value_in(mm))),
                                  exactLengthFromMm(std::llround(v.z.numerical_value_in(mm)))};
}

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
TEST(CollisionPerformanceTest, BallVsBallResolutionFitsTickBudgetAt1024Projectiles) {
    constexpr int k_projectile_count = 1024;
    std::vector<Vec3<Length>> const starts =
        scatteredPositions(k_projectile_count, k_arena_spread_mm, 1);
    std::vector<Vec3<Length>> const ends = displacedBy(starts, k_max_per_tick_step_mm, 2);

    std::vector<ProjectileState> projectiles(k_projectile_count);
    for (int i = 0; i < k_projectile_count; ++i) {
        projectiles[i].id = static_cast<std::uint64_t>(i);
        projectiles[i].kind = ProjectileKind::k_test_ball;
        projectiles[i].prev_position = toPoint(starts[i]);
        projectiles[i].position = toPoint(ends[i]);
    }
    // No agents: isolate the ball-vs-ball path (the O(n^2) the broad phase
    // targets). This exercises the *real* resolveProjectileCollisions -- broad
    // phase and all -- not the raw narrow-phase primitive in isolation.
    std::vector<PlayerState> agents;
    TickPoint const now = tickFromNanos(1'000'000'000);

    auto const begin = std::chrono::steady_clock::now();
    resolveProjectileCollisions(&agents, now, &projectiles);
    double const elapsed_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    double const tick_budget_ms = k_physics_tick.numerical_value_in(s) * 1000.0;

    std::cerr << "[CollisionPerformanceTest] ball-vs-ball resolution over " << k_projectile_count
              << " projectiles in " << elapsed_ms << " ms (tick budget: " << tick_budget_ms
              << " ms)\n";

    EXPECT_LT(elapsed_ms, tick_budget_ms)
        << "ball-vs-ball resolution exceeds the 100Hz tick budget at " << k_projectile_count
        << " projectiles even with the broad phase.";
}

TEST(CollisionPerformanceTest, BallVsCapsuleSweepFitsTickBudgetAt64CapsulesAnd1024Projectiles) {
    constexpr int k_projectile_count = 1024;
    constexpr int k_capsule_count = 64;
    double const ball_radius_mm = TestBall{}.collisionVolume().radius_mm;
    LightSuit const suit;
    double const capsule_segment_length_mm = suit.collisionVolume().segment_length_mm;

    std::vector<Vec3<Length>> const ball_starts =
        scatteredPositions(k_projectile_count, k_arena_spread_mm, 3);
    std::vector<Vec3<Length>> const ball_ends = displacedBy(ball_starts, k_max_per_tick_step_mm, 4);
    // Ego top running speed (10 m/s, ~100mm/tick) is far slower than a
    // fired projectile -- the per-tick step here is deliberately small
    // relative to the balls' to reflect that.
    std::vector<Vec3<Length>> const capsule_bottom_starts =
        scatteredPositions(k_capsule_count, k_arena_spread_mm, 5);
    std::vector<Vec3<Length>> const capsule_bottom_ends =
        displacedBy(capsule_bottom_starts, 100.0, 6);

    auto const begin = std::chrono::steady_clock::now();
    int hits = 0;
    for (int i = 0; i < k_projectile_count; ++i) {
        for (int c = 0; c < k_capsule_count; ++c) {
            Vec3<Length> const cap_offset{0.0 * mm, 0.0 * mm, capsule_segment_length_mm * mm};
            Vec3<Length> const top_start = capsule_bottom_starts[c] + cap_offset;
            Vec3<Length> const top_end = capsule_bottom_ends[c] + cap_offset;
            Vec3<double> normal{};
            Length penetration{};
            double hit_t = 0.0;
            if (sweptSphereCapsuleOverlap(ball_starts[i], ball_ends[i], ball_radius_mm * mm,
                                          capsule_bottom_starts[c], capsule_bottom_ends[c],
                                          top_start, top_end, suit.radiusMm() * mm, &hit_t, &normal,
                                          &penetration)) {
                ++hits;
            }
        }
    }
    double const elapsed_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    double const tick_budget_ms = k_physics_tick.numerical_value_in(s) * 1000.0;

    std::cerr << "[CollisionPerformanceTest] " << (k_projectile_count * k_capsule_count)
              << " ball-vs-capsule pairs (" << hits << " hits) in " << elapsed_ms
              << " ms (tick budget: " << tick_budget_ms << " ms)\n";

    EXPECT_LT(elapsed_ms, tick_budget_ms)
        << "ball-vs-capsule collision alone exceeds the 100Hz tick budget at " << k_capsule_count
        << " capsules and " << k_projectile_count << " projectiles.";
}

}  // namespace fpsz
