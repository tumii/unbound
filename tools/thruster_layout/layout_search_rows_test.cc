// PLAN-compact-pods A1 for the medium and heavy: their pasted rows (`.thrusters`, the two pack
// bottom fields, `k_thruster_mount_rows`) are `searchThrusterLayout`'s output without hand edit,
// and the search's keys are its candidate's recount. The light's lives in layout_search_test.cc.

#include <gtest/gtest.h>

#include <cstring>

#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "tools/thruster_layout/layout_search.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::tools {
namespace {

// BodyProportions has no operator==; it is a plain aggregate of integer millimetre fields.
bool sameBody(BodyProportions const& a, BodyProportions const& b) {
    return std::memcmp(&a, &b, sizeof(BodyProportions)) == 0;
}

class SearchReproducesRowsTest : public ::testing::TestWithParam<suit::SuitType> {};

INSTANTIATE_TEST_SUITE_P(MediumAndHeavy, SearchReproducesRowsTest,
                         ::testing::Values(suit::SuitType::k_medium, suit::SuitType::k_heavy));

TEST_P(SearchReproducesRowsTest, ThePastedRowsAreTheSearchsOutput) {
    suit::SuitType const t = GetParam();
    SearchResult const result = searchThrusterLayout(t);
    SuitGeometryInputs const& in = k_suit_geometry_inputs[toUnderlying(t)];
    EXPECT_EQ(result.candidate.layout.pod_radius, in.thrusters.pod_radius);
    EXPECT_EQ(result.candidate.layout.pair_count, in.thrusters.pair_count);
    EXPECT_EQ(result.candidate.layout.right, in.thrusters.right);
    EXPECT_EQ(result.candidate.mounts, k_thruster_mount_rows[toUnderlying(t)]);
    EXPECT_TRUE(sameBody(result.candidate.body, in.body_proportions));
    EXPECT_EQ(result.keys, searchKeys(t, result.candidate));
}

}  // namespace
}  // namespace unbound::tools
