#include "src/unbound/render/buckler_slice.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

// bucklerSliceHalfStadium: the guarded half of an upright stadium, checked through its stated
// properties (convex, counter-clockwise, inside both half-planes and the stadium, reaching the
// farthest point along the cut normal) and areas relative to the exact stadium.
namespace unbound::render {
namespace {

using Polygon = std::vector<std::array<double, 2>>;

constexpr double k_cs = 120.0;
constexpr double k_cz = 1000.0;
constexpr double k_core = 600.0;
constexpr double k_r = 330.0;
constexpr int k_segments = 64;
// The chord approximation at k_segments per half circle stays well inside this relative band.
constexpr double k_area_rel = 2e-3;
constexpr double k_no_floor = -1e9;

double exactStadiumArea(double core, double r) { return 4.0 * core * r + std::numbers::pi * r * r; }

double signedArea(Polygon const& p) {
    double a = 0.0;
    for (std::size_t i = 0; i < p.size(); ++i) {
        auto const& u = p[i];
        auto const& v = p[(i + 1) % p.size()];
        a += u[0] * v[1] - v[0] * u[1];
    }
    return 0.5 * a;
}

double distToCore(std::array<double, 2> const& v, double core) {
    double const z = std::clamp(v[1], k_cz - core, k_cz + core);
    return std::hypot(v[0] - k_cs, v[1] - z);
}

// Every documented property of a non-empty result.
void expectWellFormed(Polygon const& p, double core, double cut_s, double cut_z, double min_z,
                      bool expect_far_point) {
    ASSERT_GE(p.size(), 3u);
    EXPECT_GT(signedArea(p), 0.0) << "counter-clockwise";
    double const len = std::hypot(cut_s, cut_z);
    double const ns = cut_s / len;
    double const nz = cut_z / len;
    double far = -1e300;
    for (std::size_t i = 0; i < p.size(); ++i) {
        auto const& a = p[i];
        auto const& b = p[(i + 1) % p.size()];
        auto const& c = p[(i + 2) % p.size()];
        EXPECT_FALSE(a[0] == b[0] && a[1] == b[1]) << "repeated vertex " << i;
        double const cross = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]);
        EXPECT_GE(cross, -1e-6) << "convex at " << i;
        double const side = (a[0] - k_cs) * ns + (a[1] - k_cz) * nz;
        EXPECT_GE(side, -1e-9) << "cut half-plane " << i;
        EXPECT_GE(a[1], min_z - 1e-9) << "floor " << i;
        EXPECT_LE(distToCore(a, core), k_r + 1e-9) << "inside stadium " << i;
        far = std::max(far, side);
    }
    if (expect_far_point) {
        EXPECT_NEAR(far, core * std::abs(nz) + k_r, 1e-6) << "farthest stadium point reached";
    }
}

TEST(BucklerSliceHalfStadiumTest, UpwardCutIsTheUpperHalf) {
    Polygon const p =
        bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 0.0, 1.0, k_no_floor, k_segments);
    expectWellFormed(p, k_core, 0.0, 1.0, k_no_floor, true);
    for (auto const& v : p) EXPECT_GE(v[1], k_cz - 1e-9);
    EXPECT_NEAR(signedArea(p), exactStadiumArea(k_core, k_r) / 2.0,
                k_area_rel * exactStadiumArea(k_core, k_r));
}

TEST(BucklerSliceHalfStadiumTest, ForwardCutIsTheFrontHalfOverTheWholeHeight) {
    Polygon const p =
        bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 1.0, 0.0, k_no_floor, k_segments);
    expectWellFormed(p, k_core, 1.0, 0.0, k_no_floor, true);
    double top = -1e300;
    double bottom = 1e300;
    for (auto const& v : p) {
        EXPECT_GE(v[0], k_cs - 1e-9);
        top = std::max(top, v[1]);
        bottom = std::min(bottom, v[1]);
    }
    EXPECT_NEAR(top, k_cz + k_core + k_r, 1e-6);
    EXPECT_NEAR(bottom, k_cz - k_core - k_r, 1e-6);
    EXPECT_NEAR(signedArea(p), exactStadiumArea(k_core, k_r) / 2.0,
                k_area_rel * exactStadiumArea(k_core, k_r));
}

TEST(BucklerSliceHalfStadiumTest, DiagonalCutIsHalfAndIgnoresTheNormalsLength) {
    double const h = std::sqrt(0.5);
    Polygon const unit =
        bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, h, h, k_no_floor, k_segments);
    Polygon const longer =
        bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 1.0, 1.0, k_no_floor, k_segments);
    expectWellFormed(unit, k_core, h, h, k_no_floor, true);
    expectWellFormed(longer, k_core, 1.0, 1.0, k_no_floor, true);
    EXPECT_NEAR(signedArea(unit), exactStadiumArea(k_core, k_r) / 2.0,
                k_area_rel * exactStadiumArea(k_core, k_r));
    ASSERT_EQ(unit.size(), longer.size());
    for (std::size_t i = 0; i < unit.size(); ++i) {
        EXPECT_NEAR(unit[i][0], longer[i][0], 1e-6) << i;
        EXPECT_NEAR(unit[i][1], longer[i][1], 1e-6) << i;
    }
}

TEST(BucklerSliceHalfStadiumTest, BackwardAndDownwardCutsAreWellFormedHalves) {
    for (auto const& n : {std::array<double, 2>{-1.0, 0.0}, std::array<double, 2>{0.3, -0.9}}) {
        Polygon const p =
            bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, n[0], n[1], k_no_floor, k_segments);
        expectWellFormed(p, k_core, n[0], n[1], k_no_floor, true);
        EXPECT_NEAR(signedArea(p), exactStadiumArea(k_core, k_r) / 2.0,
                    k_area_rel * exactStadiumArea(k_core, k_r));
    }
}

TEST(BucklerSliceHalfStadiumTest, ZeroCoreIsAHalfDisc) {
    Polygon const p =
        bucklerSliceHalfStadium(k_cs, k_cz, 0.0, k_r, 0.4, 0.7, k_no_floor, k_segments);
    expectWellFormed(p, 0.0, 0.4, 0.7, k_no_floor, true);
    double const half_disc = std::numbers::pi * k_r * k_r / 2.0;
    EXPECT_NEAR(signedArea(p), half_disc, k_area_rel * 2.0 * half_disc);
}

TEST(BucklerSliceHalfStadiumTest, FloorAtOrBelowTheLowestPointChangesNothing) {
    Polygon const free =
        bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 1.0, 0.0, k_no_floor, k_segments);
    double const lowest = k_cz - k_core - k_r;
    for (double const floor : {lowest - 50.0, lowest}) {
        Polygon const p =
            bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 1.0, 0.0, floor, k_segments);
        expectWellFormed(p, k_core, 1.0, 0.0, floor, true);
        EXPECT_NEAR(signedArea(p), signedArea(free), 1e-6 * signedArea(free)) << floor;
    }
}

TEST(BucklerSliceHalfStadiumTest, FloorAtTheCentreUnderAnUpwardCutChangesNothing) {
    Polygon const free =
        bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 0.0, 1.0, k_no_floor, k_segments);
    Polygon const p = bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 0.0, 1.0, k_cz, k_segments);
    expectWellFormed(p, k_core, 0.0, 1.0, k_cz, true);
    EXPECT_NEAR(signedArea(p), signedArea(free), 1e-6 * signedArea(free));
}

TEST(BucklerSliceHalfStadiumTest, FloorAtTheCentreUnderAForwardCutLeavesAQuarter) {
    Polygon const p = bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 1.0, 0.0, k_cz, k_segments);
    expectWellFormed(p, k_core, 1.0, 0.0, k_cz, true);
    for (auto const& v : p) {
        EXPECT_GE(v[0], k_cs - 1e-9);
        EXPECT_GE(v[1], k_cz - 1e-9);
    }
    EXPECT_NEAR(signedArea(p), exactStadiumArea(k_core, k_r) / 4.0,
                k_area_rel * exactStadiumArea(k_core, k_r));
}

TEST(BucklerSliceHalfStadiumTest, FloorAboveTheTopIsEmpty) {
    double const above = k_cz + k_core + k_r + 10.0;
    EXPECT_TRUE(
        bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 0.0, 1.0, above, k_segments).empty());
    EXPECT_TRUE(
        bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 1.0, 0.0, above, k_segments).empty());
}

TEST(BucklerSliceHalfStadiumTest, CutNormalAcrossTheSliceIsEmpty) {
    EXPECT_TRUE(
        bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 0.0, 0.0, k_no_floor, k_segments).empty());
    EXPECT_TRUE(
        bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 5e-7, -5e-7, k_no_floor, k_segments)
            .empty());
}

TEST(BucklerSliceHalfStadiumTest, FewestChordsStillWellFormed) {
    Polygon const p = bucklerSliceHalfStadium(k_cs, k_cz, k_core, k_r, 0.5, 0.2, k_cz - 200.0, 2);
    expectWellFormed(p, k_core, 0.5, 0.2, k_cz - 200.0, true);
}

}  // namespace
}  // namespace unbound::render
