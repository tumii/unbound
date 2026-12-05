/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/testing/net_test_util.hpp"

#include "gtest/gtest.h"
#include "unbound/common/suit/suit_type.hpp"

namespace unbound {
namespace {

// makeAgent's trailing `suit` parameter (the default is the light suit) round-trips into
// AgentSpawn::suit_type.
TEST(MakeAgentTest, DefaultsToLightSuitWhenNoSuitIsGiven) {
    PlayerState const agent = makeAgent(0.0, 0.0, 7);
    EXPECT_EQ(agent.spawn.suit_type, suit::SuitType::k_light);
}

TEST(MakeAgentTest, SuitParameterOverridesTheDefault) {
    EXPECT_EQ(makeAgent(0.0, 0.0, 1, suit::SuitType::k_medium).spawn.suit_type,
              suit::SuitType::k_medium);
    EXPECT_EQ(makeAgent(0.0, 0.0, 2, suit::SuitType::k_heavy).spawn.suit_type,
              suit::SuitType::k_heavy);
}

}  // namespace
}  // namespace unbound
