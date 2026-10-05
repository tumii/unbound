#include "tools/thruster_layout/layout_search.hpp"

#include <gtest/gtest.h>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::tools {
namespace {

TEST(SearchThrusterLayoutTest, LightFindsAZeroViolationLayoutThatKeepsTheRelations) {
    SearchResult const result = searchThrusterLayout(suit::SuitType::k_light);
    EXPECT_EQ(result.violations, 0U);
    EXPECT_TRUE(
        thrusterPlacementRelationsHold(suit::SuitType::k_light, result.body, result.layout));
    EXPECT_EQ(result.violations, layoutViolationCount(result.body, result.layout));
    EXPECT_EQ(result.score, layoutScore(suit::SuitType::k_light, result.layout));
}

}  // namespace
}  // namespace unbound::tools
