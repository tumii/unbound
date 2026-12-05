/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/terrain_refine.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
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

// --- restoreLayerOrder -------------------------------------------------------

constexpr double k_e = k_layer_contact_mm;

// `rows` copies of `row`: heights that vary along x only.
std::vector<double> rowsOf(std::vector<double> const& row, std::uint32_t rows) {
    std::vector<double> out;
    for (std::uint32_t y = 0; y < rows; ++y) out.insert(out.end(), row.begin(), row.end());
    return out;
}

struct Pair {
    std::vector<double> lower_a, upper_a;  // authored
    std::uint32_t w, ht;
    int f;
    std::vector<double> lower_r, upper_before, upper_after;  // refined
};

Pair restored(std::vector<double> lower_a, std::vector<double> upper_a, std::uint32_t w,
              std::uint32_t ht, int f) {
    Pair p{std::move(lower_a), std::move(upper_a), w, ht, f, {}, {}, {}};
    p.lower_r = refineHeights(p.lower_a, w, ht, f);
    p.upper_before = refineHeights(p.upper_a, w, ht, f);
    p.upper_after = p.upper_before;
    restoreLayerOrder(p.lower_a, p.upper_a, w, ht, f, p.lower_r, &p.upper_after);
    return p;
}

bool isAuthored(std::uint32_t ix, std::uint32_t iy, int f) {
    auto const uf = static_cast<std::uint32_t>(f);
    return ix % uf == 0 && iy % uf == 0;
}

// The refined indices refineHeights places in coarse cell (cx, cy), authored ones left out.
std::vector<std::size_t> cellSamples(std::uint32_t w, std::uint32_t ht, int f, std::uint32_t cx,
                                     std::uint32_t cy) {
    auto const uf = static_cast<std::uint32_t>(f);
    std::uint32_t const rw = refinedGridSize(w, f), rh = refinedGridSize(ht, f);
    std::vector<std::size_t> out;
    for (std::uint32_t iy = 0; iy < rh; ++iy) {
        for (std::uint32_t ix = 0; ix < rw; ++ix) {
            if (isAuthored(ix, iy, f)) continue;
            if (std::min(ix / uf, w - 2) == cx && std::min(iy / uf, ht - 2) == cy) {
                out.push_back(static_cast<std::size_t>(iy) * rw + ix);
            }
        }
    }
    return out;
}

// Lower: a smoothstep from 0 to 10 across cell 1 (flat neighbours). Upper: 0.2 above at the
// cell's corners, but with steep neighbours, so its curve leaves early and arrives late and dips
// under the lower one inside the cell.
std::vector<double> const k_smooth_row = {0.0, 0.0, 10.0, 10.0};
std::vector<double> const k_steep_row = {-9.8, 0.2, 10.2, 30.2};

TEST(RestoreLayerOrder, AllCornersTouchingMakesTheUpperTheLower) {
    // Equal at cell 1's corners, different neighbours, so the two refinements differ there.
    std::vector<double> const steep = {-9.8, 0.0, 10.0, 30.0};
    Pair const p = restored(rowsOf(k_smooth_row, 3), rowsOf(steep, 3), 4, 3, 4);
    bool differed = false;
    for (std::uint32_t cy = 0; cy < 2; ++cy) {
        for (std::size_t i : cellSamples(4, 3, 4, 1, cy)) {
            differed = differed || p.upper_before[i] != p.lower_r[i];
            EXPECT_EQ(p.upper_after[i], p.lower_r[i]) << i;
        }
    }
    EXPECT_TRUE(differed) << "fixture does not exercise the class";
}

TEST(RestoreLayerOrder, UpperAboveAtEveryCornerIsRaisedWhereItDipsAndUntouchedElsewhere) {
    Pair const p = restored(rowsOf(k_smooth_row, 3), rowsOf(k_steep_row, 3), 4, 3, 4);
    bool dipped = false, kept = false;
    for (std::uint32_t cy = 0; cy < 2; ++cy) {
        for (std::size_t i : cellSamples(4, 3, 4, 1, cy)) {
            if (p.upper_before[i] < p.lower_r[i]) {
                dipped = true;
                EXPECT_EQ(p.upper_after[i], p.lower_r[i]) << i;
            } else {
                kept = true;
                EXPECT_EQ(p.upper_after[i], p.upper_before[i]) << i;
            }
        }
    }
    EXPECT_TRUE(dipped) << "fixture does not exercise the class";
    EXPECT_TRUE(kept);
}

TEST(RestoreLayerOrder, UpperBelowAtEveryCornerIsLoweredWhereItRisesAndUntouchedElsewhere) {
    // The mirror case: the steep curve below, the smoothstep under it at the corners.
    std::vector<double> upper_row;
    for (double v : k_smooth_row) upper_row.push_back(v - 0.4);
    Pair const p = restored(rowsOf(k_steep_row, 3), rowsOf(upper_row, 3), 4, 3, 4);
    bool rose = false, kept = false;
    for (std::uint32_t cy = 0; cy < 2; ++cy) {
        for (std::size_t i : cellSamples(4, 3, 4, 1, cy)) {
            if (p.upper_before[i] > p.lower_r[i]) {
                rose = true;
                EXPECT_EQ(p.upper_after[i], p.lower_r[i]) << i;
            } else {
                kept = true;
                EXPECT_EQ(p.upper_after[i], p.upper_before[i]) << i;
            }
        }
    }
    EXPECT_TRUE(rose) << "fixture does not exercise the class";
    EXPECT_TRUE(kept);
}

TEST(RestoreLayerOrder, MixedCornersAreUnchanged) {
    // Cell 0: the upper is 9.8 under the lower at x = 0 and 0.2 over it at x = 1.
    Pair const p = restored(rowsOf(k_smooth_row, 3), rowsOf(k_steep_row, 3), 4, 3, 4);
    for (std::uint32_t cy = 0; cy < 2; ++cy) {
        for (std::size_t i : cellSamples(4, 3, 4, 0, cy)) {
            EXPECT_EQ(p.upper_after[i], p.upper_before[i]) << i;
        }
    }
}

TEST(RestoreLayerOrder, TouchingAtSomeCornersAndApartAtOthersNeverCrosses) {
    // Cell 1: touching at x = 1, 0.5 apart at x = 2; the upper's steep neighbours bend it under.
    std::vector<double> const upper_row = {-30.0, 0.0, 10.5, 40.0};
    Pair const p = restored(rowsOf(k_smooth_row, 3), rowsOf(upper_row, 3), 4, 3, 4);
    bool bent_under = false;
    for (std::uint32_t cy = 0; cy < 2; ++cy) {
        for (std::size_t i : cellSamples(4, 3, 4, 1, cy)) {
            bent_under = bent_under || p.upper_before[i] < p.lower_r[i];
            EXPECT_GE(p.upper_after[i], p.lower_r[i]) << i;
        }
    }
    EXPECT_TRUE(bent_under) << "fixture does not exercise the class";
}

// The upper is the lower shifted by `delta` everywhere, so every corner differs by `delta`.
Pair shifted(double delta) {
    Grid const lower = randomGrid(5, 4, 17, 0.0, 300.0);
    std::vector<double> upper = lower.h;
    for (double& v : upper) v += delta;
    return restored(lower.h, upper, lower.w, lower.ht, 4);
}

TEST(RestoreLayerOrder, CornerDifferenceJustInsideTheContactToleranceTouches) {
    Pair const p = shifted(0.09);
    std::uint32_t const rw = refinedGridSize(p.w, p.f), rh = refinedGridSize(p.ht, p.f);
    for (std::uint32_t iy = 0; iy < rh; ++iy) {
        for (std::uint32_t ix = 0; ix < rw; ++ix) {
            if (isAuthored(ix, iy, p.f)) continue;
            EXPECT_EQ(p.upper_after[iy * rw + ix], p.lower_r[iy * rw + ix]) << ix << "," << iy;
        }
    }
}

TEST(RestoreLayerOrder, CornerDifferenceJustOutsideTheContactToleranceStaysApart) {
    Pair const p = shifted(0.11);
    std::uint32_t const rw = refinedGridSize(p.w, p.f), rh = refinedGridSize(p.ht, p.f);
    std::size_t apart = 0;
    for (std::uint32_t iy = 0; iy < rh; ++iy) {
        for (std::uint32_t ix = 0; ix < rw; ++ix) {
            if (isAuthored(ix, iy, p.f)) continue;
            std::size_t const i = static_cast<std::size_t>(iy) * rw + ix;
            // Ordered upward: max(upper, lower).
            EXPECT_EQ(p.upper_after[i], std::max(p.upper_before[i], p.lower_r[i]))
                << ix << "," << iy;
            if (p.upper_after[i] != p.lower_r[i]) ++apart;
        }
    }
    EXPECT_GT(apart, 0u);
}

TEST(RestoreLayerOrder, AuthoredSamplesAndTheLowerLayerAreUnchanged) {
    Grid const lower = randomGrid(6, 5, 21, 0.0, 100.0);
    Grid const gap = randomGrid(6, 5, 22, -50.0, 50.0);
    std::vector<double> upper = lower.h;
    for (std::size_t i = 0; i < upper.size(); ++i) upper[i] += gap.h[i];
    for (int f : {2, 3, 4}) {
        std::vector<double> const lower_r = refineHeights(lower.h, 6, 5, f);
        std::vector<double> const lower_copy = lower_r;
        std::vector<double> upper_r = refineHeights(upper, 6, 5, f);
        std::vector<double> const before = upper_r;
        restoreLayerOrder(lower.h, upper, 6, 5, f, lower_r, &upper_r);
        EXPECT_EQ(lower_r, lower_copy);
        std::uint32_t const rw = refinedGridSize(6, f);
        for (std::uint32_t y = 0; y < 5; ++y) {
            for (std::uint32_t x = 0; x < 6; ++x) {
                std::size_t const i = static_cast<std::size_t>(y * f) * rw + x * f;
                EXPECT_EQ(upper_r[i], before[i]) << x << "," << y << " f=" << f;
            }
        }
    }
}

TEST(RestoreLayerOrder, FactorOneChangesNothing) {
    Grid const lower = randomGrid(5, 5, 31, 0.0, 100.0);
    Grid const upper = randomGrid(5, 5, 32, 0.0, 100.0);
    std::vector<double> out = upper.h;
    restoreLayerOrder(lower.h, upper.h, 5, 5, 1, lower.h, &out);
    EXPECT_EQ(out, upper.h);
}

TEST(RestoreLayerOrder, IsDeterministic) {
    Pair const a = restored(rowsOf(k_smooth_row, 3), rowsOf(k_steep_row, 3), 4, 3, 4);
    Pair const b = restored(rowsOf(k_smooth_row, 3), rowsOf(k_steep_row, 3), 4, 3, 4);
    EXPECT_EQ(a.upper_after, b.upper_after);
}

// A layer ordered above `below` at every authored sample: coincident patches, small and large
// gaps and spikes.
std::vector<double> orderedAbove(std::vector<double> const& below, std::mt19937_64& rng) {
    std::uniform_int_distribution<int> kind(0, 5);
    std::uniform_real_distribution<double> small(0.0, 5.0), big(100.0, 20000.0);
    std::vector<double> out = below;
    for (double& v : out) {
        switch (kind(rng)) {
            case 0:
            case 1:
                break;  // coincident
            case 2:
                v += small(rng);
                break;
            case 3:
                v += big(rng);
                break;
            case 4:
                v += 50000.0;
                break;  // spike
            default:
                v += 1000.0;
                break;
        }
    }
    return out;
}

// Random heights with a cliff halfway along x.
std::vector<double> randomBase(std::uint32_t w, std::uint32_t ht, std::mt19937_64& rng) {
    std::uniform_real_distribution<double> d(0.0, 3000.0);
    std::vector<double> out;
    for (std::uint32_t y = 0; y < ht; ++y) {
        for (std::uint32_t x = 0; x < w; ++x) out.push_back(d(rng) + (x >= w / 2 ? 30000.0 : 0.0));
    }
    return out;
}

// The documented "afterwards" properties for one pair whose authored layers are ordered.
void expectOrderedPair(std::vector<double> const& lower_a, std::vector<double> const& upper_a,
                       std::uint32_t w, std::uint32_t ht, int f, std::vector<double> const& lower_r,
                       std::vector<double> const& upper_r) {
    auto const uf = static_cast<std::uint32_t>(f);
    std::uint32_t const rw = refinedGridSize(w, f), rh = refinedGridSize(ht, f);
    for (std::uint32_t iy = 0; iy < rh; ++iy) {
        for (std::uint32_t ix = 0; ix < rw; ++ix) {
            std::size_t const i = static_cast<std::size_t>(iy) * rw + ix;
            std::uint32_t const cx = std::min(ix / uf, w - 2), cy = std::min(iy / uf, ht - 2);
            std::size_t const c[4] = {cy * w + cx, cy * w + cx + 1, (cy + 1) * w + cx,
                                      (cy + 1) * w + cx + 1};
            bool all_touch = true;
            double lo = upper_a[c[0]], hi = upper_a[c[0]];
            for (std::size_t k : c) {
                all_touch = all_touch && std::abs(upper_a[k] - lower_a[k]) <= k_e;
                lo = std::min(lo, upper_a[k]);
                hi = std::max(hi, upper_a[k]);
            }
            ASSERT_GE(upper_r[i], lower_r[i] - k_e) << "crossed at " << ix << "," << iy;
            if (all_touch) ASSERT_EQ(upper_r[i], lower_r[i]) << "parted at " << ix << "," << iy;
            ASSERT_GE(upper_r[i], lo - k_e) << ix << "," << iy;
            ASSERT_LE(upper_r[i], hi + k_e) << ix << "," << iy;
        }
    }
}

TEST(RestoreLayerOrder, RandomOrderedPairsNeverCrossAndTouchingCellsCoincide) {
    for (std::uint64_t seed = 0; seed < 40; ++seed) {
        std::mt19937_64 rng(seed);
        std::uint32_t const w = 4 + seed % 5, ht = 3 + seed % 4;
        int const f = 2 + static_cast<int>(seed % 4);
        std::vector<double> const lower = randomBase(w, ht, rng);
        std::vector<double> const upper = orderedAbove(lower, rng);
        Pair const p = restored(lower, upper, w, ht, f);
        SCOPED_TRACE(::testing::Message() << "seed " << seed);
        expectOrderedPair(lower, upper, w, ht, f, p.lower_r, p.upper_after);
        if (HasFatalFailure()) return;
    }
}

TEST(RestoreLayerOrder, ThreeLayersBottomUpKeepBothNeighbouringPairsOrdered) {
    for (std::uint64_t seed = 100; seed < 130; ++seed) {
        std::mt19937_64 rng(seed);
        std::uint32_t const w = 5 + seed % 4, ht = 4 + seed % 3;
        int const f = 2 + static_cast<int>(seed % 3) * 2;
        std::vector<double> const l0 = randomBase(w, ht, rng);
        std::vector<double> const l1 = orderedAbove(l0, rng);
        std::vector<double> const l2 = orderedAbove(l1, rng);
        std::vector<double> const r0 = refineHeights(l0, w, ht, f);
        std::vector<double> r1 = refineHeights(l1, w, ht, f);
        std::vector<double> r2 = refineHeights(l2, w, ht, f);
        restoreLayerOrder(l0, l1, w, ht, f, r0, &r1);
        restoreLayerOrder(l1, l2, w, ht, f, r1, &r2);
        SCOPED_TRACE(::testing::Message() << "seed " << seed);
        expectOrderedPair(l0, l1, w, ht, f, r0, r1);
        expectOrderedPair(l1, l2, w, ht, f, r1, r2);
        if (HasFatalFailure()) return;
    }
}

}  // namespace
}  // namespace unbound
