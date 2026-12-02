/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/speed_unit.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string_view>

// SpeedUnit's own contract: the token <-> enum round trip, the display caption, and the pure
// km/h-derived conversion. No ImGui/SDL involved -- a dependency-free leaf.
namespace unbound::render {
namespace {

// -- speedUnitFromToken / speedUnitToken --------------------------------------------------------

TEST(SpeedUnitTokenTest, EachWordRoundTripsThroughItsToken) {
    EXPECT_EQ(speedUnitFromToken(speedUnitToken(SpeedUnit::k_kmh)), SpeedUnit::k_kmh);
    EXPECT_EQ(speedUnitFromToken(speedUnitToken(SpeedUnit::k_ms)), SpeedUnit::k_ms);
    EXPECT_EQ(speedUnitFromToken(speedUnitToken(SpeedUnit::k_mph)), SpeedUnit::k_mph);
}

TEST(SpeedUnitTokenTest, TokenWordsAreTheDocumentedStrings) {
    EXPECT_EQ(speedUnitToken(SpeedUnit::k_kmh), "kmh");
    EXPECT_EQ(speedUnitToken(SpeedUnit::k_ms), "ms");
    EXPECT_EQ(speedUnitToken(SpeedUnit::k_mph), "mph");
}

// Case-sensitive, and the empty string and the CAPTION (not the token) both fail to parse as a
// token.
TEST(SpeedUnitTokenTest, UnknownOrMiscasedTokensYieldNullopt) {
    EXPECT_EQ(speedUnitFromToken("KMH"), std::nullopt);
    EXPECT_EQ(speedUnitFromToken(""), std::nullopt);
    EXPECT_EQ(speedUnitFromToken("km/h"), std::nullopt);
}

// -- speedUnitCaption ----------------------------------------------------------------------------

TEST(SpeedUnitCaptionTest, EachUnitsCaptionIsTheDocumentedString) {
    EXPECT_EQ(speedUnitCaption(SpeedUnit::k_kmh), "km/h");
    EXPECT_EQ(speedUnitCaption(SpeedUnit::k_ms), "m/s");
    EXPECT_EQ(speedUnitCaption(SpeedUnit::k_mph), "mph");
}

// -- speedInUnit -----------------------------------------------------------------------------

// 10000 mm/s = 10 m/s = 36 km/h = 36 / 1.609344 mph, per the header's own \detail.
TEST(SpeedInUnitTest, TenThousandMillimetersPerSecondConvertsToEachUnit) {
    EXPECT_NEAR(speedInUnit(10000.0, SpeedUnit::k_kmh), 36.0, 1e-6);
    EXPECT_NEAR(speedInUnit(10000.0, SpeedUnit::k_ms), 10.0, 1e-6);
    EXPECT_NEAR(speedInUnit(10000.0, SpeedUnit::k_mph), 22.369362920544025, 1e-6);
}

TEST(SpeedInUnitTest, ZeroIsZeroInEveryUnit) {
    EXPECT_EQ(speedInUnit(0.0, SpeedUnit::k_kmh), 0.0);
    EXPECT_EQ(speedInUnit(0.0, SpeedUnit::k_ms), 0.0);
    EXPECT_EQ(speedInUnit(0.0, SpeedUnit::k_mph), 0.0);
}

// Linear and sign-preserving: negating the input negates the result, in every unit.
TEST(SpeedInUnitTest, NegativeInputNegatesThePositiveResult) {
    for (SpeedUnit const unit : {SpeedUnit::k_kmh, SpeedUnit::k_ms, SpeedUnit::k_mph}) {
        EXPECT_NEAR(speedInUnit(-10000.0, unit), -speedInUnit(10000.0, unit), 1e-9);
    }
}

}  // namespace
}  // namespace unbound::render
