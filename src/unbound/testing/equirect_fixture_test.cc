/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/testing/equirect_fixture.hpp"

#include <cstddef>
#include <cstdint>

#include "gtest/gtest.h"

namespace unbound::testing {
namespace {

std::uint8_t at(EquirectFixture const& f, std::uint32_t x, std::uint32_t y, int channel) {
    std::size_t const i =
        (static_cast<std::size_t>(y) * f.width + x) * 3 + static_cast<std::size_t>(channel);
    return f.rgb[i];
}

TEST(EquirectFixtureTest, TopRowIsZenithWhiteAndBottomRowIsNadirBlack) {
    EquirectFixture const f = buildLabelledEquirectFixture(64, 32);
    EXPECT_EQ(at(f, 0, 0, 0), 255);
    EXPECT_EQ(at(f, 0, 0, 1), 255);
    EXPECT_EQ(at(f, 0, 0, 2), 255);
    EXPECT_EQ(at(f, 32, 31, 0), 0);
    EXPECT_EQ(at(f, 32, 31, 1), 0);
    EXPECT_EQ(at(f, 32, 31, 2), 0);
}

TEST(EquirectFixtureTest, MiddleBandsCentreOnEachSideDirectionsLongitude) {
    EquirectFixture const f = buildLabelledEquirectFixture(64, 32);
    std::uint32_t const mid_row = 16;
    // u = 0 (the wrap seam, x = 0) -> -X, blue.
    EXPECT_EQ(at(f, 0, mid_row, 2), 255);
    EXPECT_EQ(at(f, 0, mid_row, 0), 0);
    // u = 0.25 (x = width / 4) -> +Y, green.
    EXPECT_EQ(at(f, 16, mid_row, 1), 255);
    EXPECT_EQ(at(f, 16, mid_row, 0), 0);
    // u = 0.5 (x = width / 2) -> +X, red.
    EXPECT_EQ(at(f, 32, mid_row, 0), 255);
    EXPECT_EQ(at(f, 32, mid_row, 1), 0);
    // u = 0.75 (x = 3 * width / 4) -> -Y, yellow.
    EXPECT_EQ(at(f, 48, mid_row, 0), 255);
    EXPECT_EQ(at(f, 48, mid_row, 1), 255);
    EXPECT_EQ(at(f, 48, mid_row, 2), 0);
}

TEST(EquirectFixtureTest, DimensionsMatchRequest) {
    EquirectFixture const f = buildLabelledEquirectFixture(64, 32);
    EXPECT_EQ(f.width, 64u);
    EXPECT_EQ(f.height, 32u);
    EXPECT_EQ(f.rgb.size(), 64u * 32u * 3u);
}

}  // namespace
}  // namespace unbound::testing
