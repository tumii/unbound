/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/vec3.hpp"

#include "gtest/gtest.h"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// toRenderVec3i is documented constexpr (common/vec3.hpp's own doc comment) --
// confirm it's actually usable in a constant expression, not just marked so.
static_assert(toRenderVec3i(Vec3Point<ExactLength>{1 * mm, 2 * mm, 3 * mm}).x == 1);

// cross's own doc comment: the component type is A/B's multiplied-then-
// subtracted scalar product, so a heterogeneous cross(Vec3<double>,
// Vec3<Length>) is a Vec3<Length> -- not restricted to same-typed operands
// the way an earlier version of this function was. The standard
// right-hand-rule identity (x_axis cross y_axis == z_axis) must still hold
// with the dimensioned operand carrying the magnitude through untouched.
TEST(CrossTest, MixedDoubleAndLengthOperandsProduceALengthResult) {
    Vec3<double> const x_axis{1.0, 0.0, 0.0};
    Vec3<Length> const y_scaled{0.0 * m, 2.0 * m, 0.0 * m};

    auto const result = cross(x_axis, y_scaled);

    EXPECT_NEAR(result.x.numerical_value_in(m), 0.0, 1e-9);
    EXPECT_NEAR(result.y.numerical_value_in(m), 0.0, 1e-9);
    EXPECT_NEAR(result.z.numerical_value_in(m), 2.0, 1e-9);
}

TEST(ToRenderVec3iTest, CarriesEachComponentsRawMillimetreCountUnchanged) {
    Vec3Point<ExactLength> const p{1234 * mm, -5678 * mm, 0 * mm};

    Vec3i const rendered = toRenderVec3i(p);

    EXPECT_EQ(rendered.x, 1234);
    EXPECT_EQ(rendered.y, -5678);
    EXPECT_EQ(rendered.z, 0);
}

// Round trip: exactLengthFromMm (common/units.hpp) followed by toRenderVec3i
// must reproduce the original raw millimetre triple exactly -- ExactLength is
// already integer millimetres, so this boundary conversion is lossless.
TEST(ToRenderVec3iTest, RoundTripsThroughExactLengthFromMm) {
    Vec3Point<ExactLength> const p{exactLengthFromMm(-42), exactLengthFromMm(1'000'000),
                                   exactLengthFromMm(7)};

    Vec3i const rendered = toRenderVec3i(p);

    EXPECT_EQ(rendered.x, -42);
    EXPECT_EQ(rendered.y, 1'000'000);
    EXPECT_EQ(rendered.z, 7);
}

}  // namespace
}  // namespace unbound
