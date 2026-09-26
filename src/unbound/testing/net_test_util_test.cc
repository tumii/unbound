#include "src/unbound/testing/net_test_util.hpp"

#include "gtest/gtest.h"
#include "unbound/common/suit/suit_type.hpp"

namespace unbound {
namespace {

// makeAgent's trailing `suit` parameter (PLAN-housekeep-architecture: default
// preserves every pre-existing call site) round-trips into PlayerState::suit_type.
TEST(MakeAgentTest, DefaultsToLightSuitWhenNoSuitIsGiven) {
    PlayerState const agent = makeAgent(0.0, 0.0, 7);
    EXPECT_EQ(agent.suit_type, suit::SuitType::k_light);
}

TEST(MakeAgentTest, SuitParameterOverridesTheDefault) {
    EXPECT_EQ(makeAgent(0.0, 0.0, 1, suit::SuitType::k_medium).suit_type, suit::SuitType::k_medium);
    EXPECT_EQ(makeAgent(0.0, 0.0, 2, suit::SuitType::k_heavy).suit_type, suit::SuitType::k_heavy);
}

}  // namespace
}  // namespace unbound
