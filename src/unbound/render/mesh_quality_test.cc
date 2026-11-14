#include "src/unbound/render/mesh_quality.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>
#include <string_view>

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

}  // namespace
}  // namespace unbound::render
