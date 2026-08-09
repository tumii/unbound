#include "src/unbound/core/interp.hpp"

#include <cstdint>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"

namespace unbound {
namespace {

// ---------------------------------------------------------------------------
// lerpLen
// ---------------------------------------------------------------------------

TEST(LerpLenTest, TZeroReturnsA) {
    EXPECT_EQ(toMillimeters(lerpLen(exactLengthFromMm(42), exactLengthFromMm(99), 0.0)), 42);
}

TEST(LerpLenTest, TOneReturnsB) {
    EXPECT_EQ(toMillimeters(lerpLen(exactLengthFromMm(42), exactLengthFromMm(99), 1.0)), 99);
}

TEST(LerpLenTest, THalfReturnsMidpoint) {
    EXPECT_EQ(toMillimeters(lerpLen(exactLengthFromMm(0), exactLengthFromMm(100), 0.5)), 50);
}

TEST(LerpLenTest, NonSymmetricCoords) {
    // a=10, b=210: midpoint = 110
    EXPECT_EQ(toMillimeters(lerpLen(exactLengthFromMm(10), exactLengthFromMm(210), 0.5)), 110);
    // a=-50, b=50: midpoint = 0
    EXPECT_EQ(toMillimeters(lerpLen(exactLengthFromMm(-50), exactLengthFromMm(50), 0.5)), 0);
}

// ---------------------------------------------------------------------------
// lerpPoint
// ---------------------------------------------------------------------------

TEST(LerpPointTest, TZeroReturnsA) {
    Vec3Point<ExactLength> const a{exactLengthFromMm(1), exactLengthFromMm(2),
                                   exactLengthFromMm(3)};
    Vec3Point<ExactLength> const b{exactLengthFromMm(9), exactLengthFromMm(8),
                                   exactLengthFromMm(7)};
    auto const r = lerpPoint(a, b, 0.0);
    EXPECT_EQ(toMillimeters(r.x), 1);
    EXPECT_EQ(toMillimeters(r.y), 2);
    EXPECT_EQ(toMillimeters(r.z), 3);
}

TEST(LerpPointTest, TOneReturnsB) {
    Vec3Point<ExactLength> const a{exactLengthFromMm(1), exactLengthFromMm(2),
                                   exactLengthFromMm(3)};
    Vec3Point<ExactLength> const b{exactLengthFromMm(9), exactLengthFromMm(8),
                                   exactLengthFromMm(7)};
    auto const r = lerpPoint(a, b, 1.0);
    EXPECT_EQ(toMillimeters(r.x), 9);
    EXPECT_EQ(toMillimeters(r.y), 8);
    EXPECT_EQ(toMillimeters(r.z), 7);
}

TEST(LerpPointTest, THalfReturnsMidpoint) {
    Vec3Point<ExactLength> const a{exactLengthFromMm(0), exactLengthFromMm(10),
                                   exactLengthFromMm(20)};
    Vec3Point<ExactLength> const b{exactLengthFromMm(100), exactLengthFromMm(210),
                                   exactLengthFromMm(320)};
    auto const r = lerpPoint(a, b, 0.5);
    EXPECT_EQ(toMillimeters(r.x), 50);
    EXPECT_EQ(toMillimeters(r.y), 110);
    EXPECT_EQ(toMillimeters(r.z), 170);
}

TEST(LerpPointTest, NonSymmetricCoords) {
    Vec3Point<ExactLength> const a{exactLengthFromMm(-100), exactLengthFromMm(0),
                                   exactLengthFromMm(500)};
    Vec3Point<ExactLength> const b{exactLengthFromMm(100), exactLengthFromMm(400),
                                   exactLengthFromMm(900)};
    auto const r = lerpPoint(a, b, 0.5);
    EXPECT_EQ(toMillimeters(r.x), 0);
    EXPECT_EQ(toMillimeters(r.y), 200);
    EXPECT_EQ(toMillimeters(r.z), 700);
}

// ---------------------------------------------------------------------------
// subTickFraction
// ---------------------------------------------------------------------------

TEST(SubTickFractionTest, NegativeArrivalReturnsZero) {
    EXPECT_DOUBLE_EQ(subTickFraction(1'000'000, -1, 10'000'000), 0.0);
}

TEST(SubTickFractionTest, ZeroTickNsReturnsZero) {
    EXPECT_DOUBLE_EQ(subTickFraction(1'000'000, 0, 0), 0.0);
}

TEST(SubTickFractionTest, NegativeTickNsReturnsZero) {
    EXPECT_DOUBLE_EQ(subTickFraction(1'000'000, 0, -1), 0.0);
}

TEST(SubTickFractionTest, NowEqualsArrivalReturnsZero) {
    EXPECT_DOUBLE_EQ(subTickFraction(5'000'000, 5'000'000, 10'000'000), 0.0);
}

TEST(SubTickFractionTest, NowEqualsArrivalPlusTickReturnsOne) {
    EXPECT_DOUBLE_EQ(subTickFraction(15'000'000, 5'000'000, 10'000'000), 1.0);
}

TEST(SubTickFractionTest, NowBeyondArrivalPlusTickClampsToOne) {
    EXPECT_DOUBLE_EQ(subTickFraction(25'000'000, 5'000'000, 10'000'000), 1.0);
}

TEST(SubTickFractionTest, NowBeforeArrivalClampsToZero) {
    EXPECT_DOUBLE_EQ(subTickFraction(4'999'999, 5'000'000, 10'000'000), 0.0);
}

TEST(SubTickFractionTest, MidpointReturnsHalf) {
    EXPECT_DOUBLE_EQ(subTickFraction(10'000'000, 5'000'000, 10'000'000), 0.5);
}

}  // namespace
}  // namespace unbound
