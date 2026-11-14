#include "src/unbound/world/terrain_refine.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

// refinedGridSize, limitedCubic and refineHeights against terrain_refine.hpp's contract.
namespace unbound {
namespace {

constexpr double k_rel = 1e-9;

double tolFor(double a, double b) { return k_rel * std::max({1.0, std::abs(a), std::abs(b)}); }

bool between(double v, double a, double b) {
    double const tol = tolFor(a, b);
    return v >= std::min(a, b) - tol && v <= std::max(a, b) + tol;
}

// --- refinedGridSize ---------------------------------------------------------

TEST(RefinedGridSize, OneSampleStaysOne) {
    for (int f : {1, 2, 7, k_max_refine}) EXPECT_EQ(refinedGridSize(1, f), 1u) << f;
}

TEST(RefinedGridSize, FactorOneKeepsTheSize) {
    for (std::uint32_t n : {1u, 2u, 5u, 1025u}) EXPECT_EQ(refinedGridSize(n, 1), n) << n;
}

TEST(RefinedGridSize, IsSizeMinusOneTimesFactorPlusOne) {
    EXPECT_EQ(refinedGridSize(2, 2), 3u);
    EXPECT_EQ(refinedGridSize(5, 3), 13u);
    EXPECT_EQ(refinedGridSize(257, 4), 1025u);
    EXPECT_EQ(refinedGridSize(10, k_max_refine), 9u * k_max_refine + 1u);
}

// --- limitedCubic ------------------------------------------------------------

struct Quad {
    double p0, p1, p2, p3;
};

TEST(LimitedCubic, HitsP1AtZeroAndP2AtOne) {
    for (Quad const q : {Quad{0, 1, 3, 4}, Quad{5, 2, -1, 7}, Quad{0, 0, 100, 100},
                         Quad{-3, 8, 8, 1}, Quad{1e3, 2e3, 2.5e3, -4e3}}) {
        EXPECT_NEAR(limitedCubic(q.p0, q.p1, q.p2, q.p3, 0.0), q.p1, tolFor(q.p1, q.p2));
        EXPECT_NEAR(limitedCubic(q.p0, q.p1, q.p2, q.p3, 1.0), q.p2, tolFor(q.p1, q.p2));
    }
}

// Every value on a fine t grid lies between p1 and p2 and moves monotonically with sign(p2 - p1).
void expectBoundedMonotone(Quad const& q) {
    double prev = limitedCubic(q.p0, q.p1, q.p2, q.p3, 0.0);
    double const tol = tolFor(q.p1, q.p2);
    for (int i = 1; i <= 200; ++i) {
        double const t = i / 200.0;
        double const v = limitedCubic(q.p0, q.p1, q.p2, q.p3, t);
        ASSERT_TRUE(between(v, q.p1, q.p2))
            << q.p0 << " " << q.p1 << " " << q.p2 << " " << q.p3 << " t=" << t << " v=" << v;
        if (q.p2 > q.p1) {
            ASSERT_GE(v, prev - tol) << "t=" << t;
        } else if (q.p2 < q.p1) {
            ASSERT_LE(v, prev + tol) << "t=" << t;
        }
        prev = v;
    }
}

TEST(LimitedCubic, RisingSamplesStayBetweenAndRise) { expectBoundedMonotone({0, 1, 3, 4}); }

TEST(LimitedCubic, FallingSamplesStayBetweenAndFall) { expectBoundedMonotone({9, 6, 2, 1}); }

TEST(LimitedCubic, PeakAtP1HasZeroTangentThereAndStaysBetween) {
    Quad const q{0, 10, 4, 3};
    expectBoundedMonotone(q);
    // A zero tangent at p1: the curve leaves p1 slower than the chord does.
    double const t = 1e-3;
    double const v = limitedCubic(q.p0, q.p1, q.p2, q.p3, t);
    EXPECT_LT(std::abs(v - q.p1), std::abs(q.p2 - q.p1) * t);
}

TEST(LimitedCubic, PeakAtP2HasZeroTangentThereAndStaysBetween) {
    Quad const q{3, 4, 10, 0};
    expectBoundedMonotone(q);
    double const t = 1.0 - 1e-3;
    double const v = limitedCubic(q.p0, q.p1, q.p2, q.p3, t);
    EXPECT_LT(std::abs(q.p2 - v), std::abs(q.p2 - q.p1) * (1.0 - t));
}

TEST(LimitedCubic, FlatPairIsConstant) {
    for (int i = 0; i <= 20; ++i) {
        double const t = i / 20.0;
        EXPECT_NEAR(limitedCubic(-50.0, 7.0, 7.0, 300.0, t), 7.0, tolFor(7.0, 7.0)) << t;
    }
}

TEST(LimitedCubic, ArithmeticProgressionIsTheStraightLine) {
    for (int i = 0; i <= 20; ++i) {
        double const t = i / 20.0;
        EXPECT_NEAR(limitedCubic(1.0, 4.0, 7.0, 10.0, t), 4.0 + 3.0 * t, tolFor(4.0, 7.0)) << t;
        EXPECT_NEAR(limitedCubic(10.0, 7.0, 4.0, 1.0, t), 7.0 - 3.0 * t, tolFor(4.0, 7.0)) << t;
    }
}

TEST(LimitedCubic, StepIsAnSCurveThatNeverLeavesItsEnds) {
    Quad const q{0, 0, 100, 100};
    expectBoundedMonotone(q);
    double const quarter = limitedCubic(q.p0, q.p1, q.p2, q.p3, 0.25);
    double const half = limitedCubic(q.p0, q.p1, q.p2, q.p3, 0.5);
    double const three_q = limitedCubic(q.p0, q.p1, q.p2, q.p3, 0.75);
    EXPECT_LT(quarter, 25.0);  // flat start: below the chord early
    EXPECT_GT(three_q, 75.0);  // flat end: above the chord late
    EXPECT_NEAR(half, 50.0, tolFor(0, 100));
}

TEST(LimitedCubic, VerySteepNeighbourStillStaysBetween) {
    expectBoundedMonotone({-500.0, 0.0, 1.0, 1.5});
    expectBoundedMonotone({0.0, 1.0, 1.5, 800.0});
    expectBoundedMonotone({900.0, 1.0, 0.0, -400.0});
}

TEST(LimitedCubic, RandomQuadruplesAreBoundedAndMonotone) {
    std::mt19937_64 rng(1234);
    std::uniform_real_distribution<double> d(-1000.0, 1000.0);
    for (int i = 0; i < 2000; ++i) {
        expectBoundedMonotone({d(rng), d(rng), d(rng), d(rng)});
        if (HasFatalFailure()) return;
    }
}

// --- refineHeights -----------------------------------------------------------

struct Grid {
    std::vector<double> h;
    std::uint32_t w, ht;
    double at(std::uint32_t x, std::uint32_t y) const { return h[y * w + x]; }
};

Grid randomGrid(std::uint32_t w, std::uint32_t ht, std::uint64_t seed, double lo, double hi) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> d(lo, hi);
    Grid g{{}, w, ht};
    g.h.resize(static_cast<std::size_t>(w) * ht);
    for (double& v : g.h) v = d(rng);
    return g;
}

Grid cliffGrid() {
    Grid g{{}, 9, 7};
    for (std::uint32_t y = 0; y < g.ht; ++y) {
        for (std::uint32_t x = 0; x < g.w; ++x)
            g.h.push_back(x < 4 ? 10.0 : (y < 3 ? 410.0 : 610.0));
    }
    return g;
}

Grid spikeGrid() {
    Grid g{std::vector<double>(64, 5.0), 8, 8};
    g.h[3 * 8 + 4] = 900.0;
    g.h[6 * 8 + 1] = -700.0;
    return g;
}

Grid checkerGrid() {
    Grid g{{}, 7, 6};
    for (std::uint32_t y = 0; y < g.ht; ++y) {
        for (std::uint32_t x = 0; x < g.w; ++x) g.h.push_back((x + y) % 2 == 0 ? 0.0 : 250.0);
    }
    return g;
}

// Every refined sample within its coarse cell's corner range, exactly, and finite.
void expectNoOvershoot(Grid const& g, int f) {
    std::vector<double> const r = refineHeights(g.h, g.w, g.ht, f);
    std::uint32_t const rw = refinedGridSize(g.w, f);
    std::uint32_t const rh = refinedGridSize(g.ht, f);
    ASSERT_EQ(r.size(), static_cast<std::size_t>(rw) * rh);
    auto const uf = static_cast<std::uint32_t>(f);
    for (std::uint32_t iy = 0; iy < rh; ++iy) {
        for (std::uint32_t ix = 0; ix < rw; ++ix) {
            std::uint32_t const cx = std::min(ix / uf, g.w - 2);
            std::uint32_t const cy = std::min(iy / uf, g.ht - 2);
            double const a = g.at(cx, cy), b = g.at(cx + 1, cy), c = g.at(cx, cy + 1),
                         d = g.at(cx + 1, cy + 1);
            double const v = r[iy * rw + ix];
            ASSERT_TRUE(std::isfinite(v)) << ix << "," << iy;
            ASSERT_GE(v, std::min({a, b, c, d})) << "f=" << f << " at " << ix << "," << iy;
            ASSERT_LE(v, std::max({a, b, c, d})) << "f=" << f << " at " << ix << "," << iy;
        }
    }
}

TEST(RefineHeights, FactorOneReturnsTheInput) {
    Grid const g = randomGrid(6, 4, 7, -100, 100);
    EXPECT_EQ(refineHeights(g.h, g.w, g.ht, 1), g.h);
}

TEST(RefineHeights, SizeIsRefinedGridSizeOnBothAxes) {
    for (Grid const& g : {randomGrid(5, 5, 1, 0, 10), randomGrid(7, 3, 2, 0, 10)}) {
        for (int f : {2, 3, 4, k_max_refine}) {
            EXPECT_EQ(refineHeights(g.h, g.w, g.ht, f).size(),
                      static_cast<std::size_t>(refinedGridSize(g.w, f)) * refinedGridSize(g.ht, f))
                << g.w << "x" << g.ht << " f=" << f;
        }
    }
}

TEST(RefineHeights, AuthoredSamplesKeepTheirValuesBitForBit) {
    Grid const g = randomGrid(7, 5, 3, -321.5, 987.25);
    for (int f : {2, 3, 4, k_max_refine}) {
        std::vector<double> const r = refineHeights(g.h, g.w, g.ht, f);
        std::uint32_t const rw = refinedGridSize(g.w, f);
        for (std::uint32_t y = 0; y < g.ht; ++y) {
            for (std::uint32_t x = 0; x < g.w; ++x) {
                EXPECT_EQ(r[(y * f) * rw + x * f], g.at(x, y)) << x << "," << y << " f=" << f;
            }
        }
    }
}

TEST(RefineHeights, NoValueLeavesItsCellsCornerRangeOnRandomGrids) {
    for (std::uint64_t seed = 0; seed < 20; ++seed) {
        for (int f : {2, 3, 4, k_max_refine}) {
            expectNoOvershoot(randomGrid(6 + seed % 3, 5 + seed % 4, seed, -500, 500), f);
            if (HasFatalFailure()) return;
        }
    }
}

TEST(RefineHeights, NoValueLeavesItsCellsCornerRangeOnCliffsSpikesAndCheckerboards) {
    for (Grid const& g : {cliffGrid(), spikeGrid(), checkerGrid()}) {
        for (int f : {2, 3, 4, 5, k_max_refine}) {
            expectNoOvershoot(g, f);
            if (HasFatalFailure()) return;
        }
    }
}

TEST(RefineHeights, ConstantGridStaysConstant) {
    std::vector<double> const h(30, 42.5);
    for (int f : {2, 4, k_max_refine}) {
        for (double v : refineHeights(h, 6, 5, f)) ASSERT_EQ(v, 42.5) << f;
    }
}

// A plane stays the plane in the interior: cells whose 4 x 4 stencil lies on the grid.
void expectPlane(double ax, double ay) {
    std::uint32_t const w = 8, ht = 7;
    std::vector<double> h;
    for (std::uint32_t y = 0; y < ht; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) h.push_back(3.0 + ax * x + ay * y);
    }
    double const range = std::abs(ax) * (w - 1) + std::abs(ay) * (ht - 1);
    for (int f : {2, 3, 4}) {
        std::vector<double> const r = refineHeights(h, w, ht, f);
        std::uint32_t const rw = refinedGridSize(w, f);
        for (std::uint32_t iy = f; iy < static_cast<std::uint32_t>((ht - 2) * f); ++iy) {
            for (std::uint32_t ix = f; ix < static_cast<std::uint32_t>((w - 2) * f); ++ix) {
                double const expected = 3.0 + ax * ix / f + ay * iy / f;
                ASSERT_NEAR(r[iy * rw + ix], expected, 1e-9 * range)
                    << ax << "," << ay << " f=" << f << " at " << ix << "," << iy;
            }
        }
    }
}

TEST(RefineHeights, TiltedPlaneStaysThePlaneInTheInterior) {
    expectPlane(2.5, 0.0);
    expectPlane(0.0, -4.0);
    expectPlane(1.5, 3.25);
}

TEST(RefineHeights, BorderCellsAreFiniteAndInRange) {
    // expectNoOvershoot covers every cell including the borders; here a grid that rises steeply
    // towards every edge, so the border stencils clamp onto extreme samples.
    Grid g{{}, 6, 6};
    for (std::uint32_t y = 0; y < 6; ++y) {
        for (std::uint32_t x = 0; x < 6; ++x) {
            bool const edge = x == 0 || y == 0 || x == 5 || y == 5;
            g.h.push_back(edge ? 500.0 + 37.0 * x : 1.0 * y);
        }
    }
    for (int f : {2, 3, k_max_refine}) expectNoOvershoot(g, f);
}

TEST(RefineHeights, SmallestGridTwoByTwo) {
    Grid const g{{1.0, 9.0, -4.0, 2.0}, 2, 2};
    for (int f : {1, 2, 5, k_max_refine}) {
        expectNoOvershoot(g, f);
        std::vector<double> const r = refineHeights(g.h, 2, 2, f);
        std::uint32_t const rw = refinedGridSize(2, f);
        EXPECT_EQ(r[0], 1.0);
        EXPECT_EQ(r[rw - 1], 9.0);
        EXPECT_EQ(r[(rw - 1) * rw], -4.0);
        EXPECT_EQ(r[rw * rw - 1], 2.0);
    }
}

TEST(RefineHeights, IsDeterministic) {
    Grid const g = randomGrid(9, 6, 99, -800, 800);
    EXPECT_EQ(refineHeights(g.h, g.w, g.ht, 5), refineHeights(g.h, g.w, g.ht, 5));
}

}  // namespace
}  // namespace unbound
