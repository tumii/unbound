/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/state/agent_identity.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <span>
#include <vector>

#include "unbound/common/gender.hpp"

namespace unbound {
namespace {

AgentIdentity entry(std::uint64_t id, Gender gender) {
    return AgentIdentity{.agent_id = id, .name = "p", .gender = gender};
}

TEST(AgentIdentityTest, DefaultGenderIsMale) { EXPECT_EQ(AgentIdentity{}.gender, Gender::k_male); }

TEST(AgentGenderTest, AnEmptyRosterFollowsBotGender) {
    std::span<AgentIdentity const> const none;
    for (std::uint64_t const id : {std::uint64_t{7}, std::uint64_t{8}}) {
        EXPECT_EQ(agentGender(none, id), botGender(id)) << id;
    }
}

TEST(AgentGenderTest, AnEntryWinsOverTheParityRuleBothWays) {
    std::vector<AgentIdentity> const roster{entry(4, Gender::k_female), entry(5, Gender::k_male)};
    EXPECT_EQ(agentGender(roster, 4), Gender::k_female);
    EXPECT_EQ(agentGender(roster, 5), Gender::k_male);
}

TEST(AgentGenderTest, AnIdAbsentFromANonEmptyRosterFollowsBotGender) {
    std::vector<AgentIdentity> const roster{entry(4, Gender::k_female), entry(5, Gender::k_male)};
    for (std::uint64_t const id : {std::uint64_t{9}, std::uint64_t{10}}) {
        EXPECT_EQ(agentGender(roster, id), botGender(id)) << id;
    }
}

TEST(AgentGenderTest, TheFirstOfTwoEntriesWithTheSameIdWins) {
    std::vector<AgentIdentity> const female_first{entry(6, Gender::k_female),
                                                  entry(6, Gender::k_male)};
    EXPECT_EQ(agentGender(female_first, 6), Gender::k_female);
    std::vector<AgentIdentity> const male_first{entry(3, Gender::k_male),
                                                entry(3, Gender::k_female)};
    EXPECT_EQ(agentGender(male_first, 3), Gender::k_male);
}

}  // namespace
}  // namespace unbound
