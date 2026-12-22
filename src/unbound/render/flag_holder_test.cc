/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/flag_holder.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/render/renderer_api.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::render {
namespace {

constexpr std::uint64_t k_ego = 1;
constexpr std::uint64_t k_drawn = 2;
constexpr std::uint64_t k_withheld = 3;

PlayerState agentOf(std::uint64_t id) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    return agent;
}

// The ego with a body, two drawn agents and two withheld ones.
FrameScene sceneOfAll() {
    FrameScene scene;
    scene.ego_has_body = true;
    scene.ego = agentOf(k_ego);
    scene.agents.resize(2);
    scene.agents[0].state = agentOf(20);
    scene.agents[1].state = agentOf(k_drawn);
    scene.withheld_agents = {agentOf(30), agentOf(k_withheld)};
    return scene;
}

TEST(FlagHolderOfTest, TheEgoWithABodyHoldsItsFlag) {
    FrameScene const scene = sceneOfAll();
    EXPECT_EQ(flagHolderOf(scene, k_ego), &scene.ego);
}

TEST(FlagHolderOfTest, AnEgoWithoutABodyHoldsNothing) {
    FrameScene scene = sceneOfAll();
    scene.ego_has_body = false;
    EXPECT_EQ(flagHolderOf(scene, k_ego), nullptr);
}

// Debug spectate: the ego is drawn as one of the agents.
TEST(FlagHolderOfTest, ABodilessEgosIdFindsItsEntryAmongTheAgents) {
    FrameScene scene = sceneOfAll();
    scene.ego_has_body = false;
    scene.agents[0].state = agentOf(k_ego);
    EXPECT_EQ(flagHolderOf(scene, k_ego), &scene.agents[0].state);
}

TEST(FlagHolderOfTest, ADrawnAgentIsFound) {
    FrameScene const scene = sceneOfAll();
    EXPECT_EQ(flagHolderOf(scene, k_drawn), &scene.agents[1].state);
}

TEST(FlagHolderOfTest, AWithheldAgentIsFound) {
    FrameScene const scene = sceneOfAll();
    EXPECT_EQ(flagHolderOf(scene, k_withheld), &scene.withheld_agents[1]);
}

TEST(FlagHolderOfTest, AnIdNobodyHasGivesNone) {
    FrameScene const scene = sceneOfAll();
    EXPECT_EQ(flagHolderOf(scene, 99), nullptr);
}

}  // namespace
}  // namespace unbound::render
