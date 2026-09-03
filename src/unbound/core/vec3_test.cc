#include "src/unbound/core/vec3.hpp"

#include "gtest/gtest.h"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// toRenderVec3i is documented constexpr (core/vec3.hpp's own doc comment) --
// confirm it's actually usable in a constant expression, not just marked so.
static_assert(toRenderVec3i(Vec3Point<ExactLength>{1 * mm, 2 * mm, 3 * mm}).x == 1);

TEST(ToRenderVec3iTest, CarriesEachComponentsRawMillimetreCountUnchanged) {
    Vec3Point<ExactLength> const p{1234 * mm, -5678 * mm, 0 * mm};

    Vec3i const rendered = toRenderVec3i(p);

    EXPECT_EQ(rendered.x, 1234);
    EXPECT_EQ(rendered.y, -5678);
    EXPECT_EQ(rendered.z, 0);
}

// Round trip: exactLengthFromMm (core/units.hpp) followed by toRenderVec3i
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
