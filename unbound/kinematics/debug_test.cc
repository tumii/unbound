/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/debug.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace unbound {
namespace {

AgentDebugSample sample(std::uint64_t id, double ground_height_mm) {
    AgentDebugSample s;
    s.agent_id = id;
    s.info.ground_height_mm = ground_height_mm;
    return s;
}

TEST(AgentDebugOfTest, ReturnsTheFirstMatchingSample) {
    std::vector<AgentDebugSample> const samples{sample(1, 10.0), sample(2, 20.0), sample(2, 30.0)};
    EXPECT_DOUBLE_EQ(agentDebugOf(samples, 1).ground_height_mm, 10.0);
    EXPECT_DOUBLE_EQ(agentDebugOf(samples, 2).ground_height_mm, 20.0);
}

TEST(AgentDebugOfTest, UnknownAgentGetsADefaultInfo) {
    std::vector<AgentDebugSample> const samples{sample(1, 10.0)};
    PlayerDebugInfo const fallback;
    EXPECT_DOUBLE_EQ(agentDebugOf(samples, 9).ground_height_mm, fallback.ground_height_mm);
    EXPECT_DOUBLE_EQ(agentDebugOf(samples, 9).jet_clearance_mm, fallback.jet_clearance_mm);
    EXPECT_DOUBLE_EQ(agentDebugOf({}, 1).jet_clearance_mm, fallback.jet_clearance_mm);
}

}  // namespace
}  // namespace unbound
