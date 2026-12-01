/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/mesh_quality.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

// The mesh quality tokens and scale rules against their Doxygen: round trips and relations.
namespace unbound::render {
namespace {

constexpr MeshQuality k_out_of_range = static_cast<MeshQuality>(7);

TEST(MeshQualityTokenTest, BothTokensRoundTrip) {
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        EXPECT_EQ(meshQualityFromToken(meshQualityToken(q)), std::optional<MeshQuality>(q));
    }
    EXPECT_EQ(meshQualityToken(*meshQualityFromToken("high")), "high");
    EXPECT_EQ(meshQualityToken(*meshQualityFromToken("ultra")), "ultra");
}

TEST(MeshQualityTokenTest, EmptyMiscasedUntrimmedAndUnknownTokensGiveNothing) {
    for (std::string_view const token : {"", "High", "ultra ", " high", "medium"}) {
        EXPECT_FALSE(meshQualityFromToken(token).has_value()) << "'" << token << "'";
    }
}

TEST(MeshQualityTokenTest, AnOutOfRangeValueIsHigh) {
    EXPECT_EQ(meshQualityToken(k_out_of_range), "high");
}

TEST(MeshQualityScaleTest, UltraBoundsTheChordErrorBelowHigh) {
    EXPECT_GT(meshChordErrorMm(MeshQuality::k_ultra), 0.0);
    EXPECT_LT(meshChordErrorMm(MeshQuality::k_ultra), meshChordErrorMm(MeshQuality::k_high));
}

TEST(MeshQualityScaleTest, TheCellScaleIsOneAtHighAndBelowOneAtUltra) {
    EXPECT_EQ(meshCellScale(MeshQuality::k_high), 1.0);
    EXPECT_GT(meshCellScale(MeshQuality::k_ultra), 0.0);
    EXPECT_LT(meshCellScale(MeshQuality::k_ultra), 1.0);
}

TEST(MeshQualityScaleTest, TheCellScaleIsTheRootOfTheChordErrorRatio) {
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        EXPECT_NEAR(meshCellScale(q),
                    std::sqrt(meshChordErrorMm(q) / meshChordErrorMm(MeshQuality::k_high)), 1e-12);
    }
}

TEST(MeshQualityScaleTest, AnOutOfRangeValueScalesAsHigh) {
    EXPECT_EQ(meshChordErrorMm(k_out_of_range), meshChordErrorMm(MeshQuality::k_high));
    EXPECT_EQ(meshCellScale(k_out_of_range), 1.0);
}

TEST(MeshQualitySegmentTest, HighKeepsTheCount) {
    for (int const n : {1, 2, 3, 12, 24, 100}) EXPECT_EQ(segmentCount(n, MeshQuality::k_high), n);
}

TEST(MeshQualitySegmentTest, UltraIsTheCountOverTheCellScaleRoundedUp) {
    double const scale = meshCellScale(MeshQuality::k_ultra);
    for (int const n : {1, 2, 3, 5, 12, 24, 100}) {
        int const ultra = segmentCount(n, MeshQuality::k_ultra);
        EXPECT_GE(ultra, n) << n;
        EXPECT_EQ(ultra, static_cast<int>(std::ceil(n / scale))) << n;
    }
}

TEST(MeshQualitySegmentTest, IsUsableAtCompileTime) {
    static_assert(segmentCount(1, MeshQuality::k_high) == 1);
    static_assert(meshQualityFromToken("ultra") == MeshQuality::k_ultra);
    SUCCEED();
}

// --- meshSegmentTurnDeg, segmentsAround, bandsOverArc ---

constexpr std::array<MeshQuality, 2> k_levels = {MeshQuality::k_high, MeshQuality::k_ultra};

int turnCount(MeshQuality q) { return static_cast<int>(std::ceil(360.0 / meshSegmentTurnDeg(q))); }

// Radii from 1 mm to 2 m, each about 3 % above the last.
std::vector<double> radiusSweep() {
    std::vector<double> out;
    for (double r = 1.0; r <= 2000.0; r *= 1.03) out.push_back(r);
    return out;
}

TEST(MeshSegmentTurnTest, UltraTurnsLessThanHigh) {
    EXPECT_LT(meshSegmentTurnDeg(MeshQuality::k_ultra), meshSegmentTurnDeg(MeshQuality::k_high));
}

TEST(SegmentsAroundTest, AThinPartGetsTheFewestSegments) {
    for (MeshQuality const q : k_levels) {
        EXPECT_EQ(segmentsAround(1.0, q), k_mesh_min_segments);
        EXPECT_EQ(segmentsAround(2.0, q), k_mesh_min_segments);
    }
}

TEST(SegmentsAroundTest, AMiddlePartGetsTheTurnBoundsCount) {
    for (MeshQuality const q : k_levels) {
        for (double const r : {28.0, 40.0, 100.0, 180.0, 230.0}) {
            EXPECT_EQ(segmentsAround(r, q), turnCount(q)) << r;
        }
    }
}

TEST(SegmentsAroundTest, ALargePartGetsMoreThanTheTurnBoundsCount) {
    for (MeshQuality const q : k_levels) {
        for (double const r : {320.0, 600.0, 2000.0}) {
            EXPECT_GT(segmentsAround(r, q), turnCount(q)) << r;
        }
    }
}

TEST(SegmentsAroundTest, OverASweepItIsAWholeQuarterCountAboveTheFloorAndNeverFalls) {
    for (MeshQuality const q : k_levels) {
        int last = 0;
        for (double const r : radiusSweep()) {
            int const n = segmentsAround(r, q);
            EXPECT_EQ(n % 4, 0) << r;
            EXPECT_GE(n, k_mesh_min_segments) << r;
            EXPECT_GE(n, last) << r;
            last = n;
        }
    }
}

TEST(SegmentsAroundTest, UltraIsNeverBelowHigh) {
    for (double const r : radiusSweep()) {
        EXPECT_GE(segmentsAround(r, MeshQuality::k_ultra), segmentsAround(r, MeshQuality::k_high))
            << r;
    }
}

TEST(SegmentsAroundTest, FromTwentyEightMillimetresTheChordErrorIsWithinTheBound) {
    for (MeshQuality const q : k_levels) {
        for (double const r : radiusSweep()) {
            if (r < 28.0) continue;
            double const n = segmentsAround(r, q);
            EXPECT_LE(r * (1.0 - std::cos(std::numbers::pi / n)), meshChordErrorMm(q) + 1e-9) << r;
        }
    }
}

TEST(SegmentsAroundTest, WhereASegmentIsLongerThanAFacetTheTurnIsWithinTheBound) {
    for (MeshQuality const q : k_levels) {
        for (double const r : radiusSweep()) {
            double const n = segmentsAround(r, q);
            double const length = 2.0 * r * std::sin(std::numbers::pi / n);
            if (length <= 1.05 * k_mesh_facet_mm * meshCellScale(q)) continue;
            EXPECT_LE(360.0 / n, meshSegmentTurnDeg(q) + 1e-9) << r;
        }
    }
}

TEST(SegmentsAroundTest, ZeroNegativeAndNonFiniteRadiiGiveTheFewestSegments) {
    for (MeshQuality const q : k_levels) {
        for (double const r :
             {0.0, -5.0, std::numeric_limits<double>::quiet_NaN(),
              std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()}) {
            EXPECT_EQ(segmentsAround(r, q), k_mesh_min_segments) << r;
        }
    }
}

TEST(BandsOverArcTest, ATinyOrNonPositiveOrNaNArcGivesOneBand) {
    for (MeshQuality const q : k_levels) {
        EXPECT_EQ(bandsOverArc(50.0, 1e-6, q), 1);
        EXPECT_EQ(bandsOverArc(50.0, 0.0, q), 1);
        EXPECT_EQ(bandsOverArc(50.0, -1.0, q), 1);
        EXPECT_EQ(bandsOverArc(50.0, std::numeric_limits<double>::quiet_NaN(), q), 1);
    }
}

TEST(BandsOverArcTest, AHalfTurnIsHalfTheSegmentsAround) {
    for (MeshQuality const q : k_levels) {
        for (double const r : {2.0, 40.0, 500.0}) {
            int const n = segmentsAround(r, q);
            ASSERT_EQ(n % 2, 0);
            EXPECT_EQ(bandsOverArc(r, std::numbers::pi, q), n / 2) << r;
        }
    }
}

TEST(BandsOverArcTest, NeverFallsAsTheArcOrTheRadiusGrows) {
    for (MeshQuality const q : k_levels) {
        int last = 0;
        for (double a = 0.01; a <= 2.0 * std::numbers::pi; a += 0.05) {
            int const b = bandsOverArc(60.0, a, q);
            EXPECT_GE(b, last) << a;
            last = b;
        }
        last = 0;
        for (double const r : radiusSweep()) {
            int const b = bandsOverArc(r, 1.0, q);
            EXPECT_GE(b, last) << r;
            last = b;
        }
    }
}

TEST(BandsOverArcTest, ABandTurnsNoMoreThanASegment) {
    for (MeshQuality const q : k_levels) {
        for (double const r : {3.0, 40.0, 900.0}) {
            for (double a = 0.05; a <= 2.0 * std::numbers::pi; a += 0.1) {
                int const b = bandsOverArc(r, a, q);
                int const n = segmentsAround(r, q);
                double const per_turn = b * 2.0 * std::numbers::pi / a;
                EXPECT_GE(per_turn, n - 1e-9) << r << " " << a;
                EXPECT_LT((b - 1) * 2.0 * std::numbers::pi / a, n) << r << " " << a;
            }
        }
    }
}

}  // namespace
}  // namespace unbound::render
