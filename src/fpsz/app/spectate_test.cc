#include "src/fpsz/app/spectate.hpp"

#include <gtest/gtest.h>

#include "src/fpsz/audio/sound.hpp"
#include "src/fpsz/world/game_mode.hpp"

namespace {

fpsz::PlayerState makeAgent(std::uint64_t agent_id, std::int32_t armor, std::uint8_t team_id) {
    fpsz::PlayerState agent;
    agent.agent_id = agent_id;
    agent.armor = armor;
    agent.team_id = team_id;
    return agent;
}

TEST(SpectateTest, OnlyLiveNonSpectatorAgentsAreTargets) {
    EXPECT_TRUE(fpsz::app::spectatable(makeAgent(1, 500, 0)));
    EXPECT_FALSE(fpsz::app::spectatable(makeAgent(2, 0, 0)));
    EXPECT_FALSE(fpsz::app::spectatable(makeAgent(3, 500, fpsz::k_spectator_team)));
}

TEST(SpectateTest, CycleWrapsAroundLiveAgentsInIdOrder) {
    std::vector<fpsz::PlayerState> const agents{makeAgent(7, 500, 1), makeAgent(2, 500, 1),
                                                makeAgent(4, 500, 2)};
    EXPECT_EQ(fpsz::app::nextSpectateTarget(agents, std::nullopt), 2U);
    EXPECT_EQ(fpsz::app::nextSpectateTarget(agents, 2U), 4U);
    EXPECT_EQ(fpsz::app::nextSpectateTarget(agents, 4U), 7U);
    EXPECT_EQ(fpsz::app::nextSpectateTarget(agents, 7U), 2U);
}

TEST(SpectateTest, CycleSkipsDeadAndSpectatingAgents) {
    std::vector<fpsz::PlayerState> const agents{makeAgent(1, 500, 1), makeAgent(2, 0, 1),
                                                makeAgent(3, 500, fpsz::k_spectator_team),
                                                makeAgent(4, 500, 2)};
    EXPECT_EQ(fpsz::app::nextSpectateTarget(agents, 1U), 4U);
    EXPECT_EQ(fpsz::app::nextSpectateTarget(agents, 4U), 1U);
}

TEST(SpectateTest, CycleFromAVanishedTargetRestartsAtTheLowestId) {
    std::vector<fpsz::PlayerState> const agents{makeAgent(5, 500, 1), makeAgent(9, 500, 1)};
    EXPECT_EQ(fpsz::app::nextSpectateTarget(agents, 99U), 5U);
}

TEST(SpectateTest, CycleWithNoLiveAgentsHasNoTarget) {
    std::vector<fpsz::PlayerState> const agents{makeAgent(1, 0, 1)};
    EXPECT_FALSE(fpsz::app::nextSpectateTarget(agents, std::nullopt).has_value());
    EXPECT_FALSE(fpsz::app::nextSpectateTarget({}, 3U).has_value());
}

TEST(SpectateTest, HudSourceIsTheFollowedAgentWhileFollowing) {
    std::vector<fpsz::PlayerState> const agents{makeAgent(1, 500, 1), makeAgent(2, 250, 2)};
    fpsz::app::SpectateState spectate;
    spectate.following = true;
    spectate.target_id = 2U;
    fpsz::PlayerState const* const followed = fpsz::app::followedAgent(agents, spectate);
    ASSERT_NE(followed, nullptr);
    EXPECT_EQ(followed->agent_id, 2U);
    EXPECT_EQ(followed->armor, 250);
}

TEST(SpectateTest, HudSourceIsNothingWhileFreeFlyingOrTargetless) {
    std::vector<fpsz::PlayerState> const agents{makeAgent(1, 500, 1)};
    fpsz::app::SpectateState free_fly;
    free_fly.target_id = 1U;  // remembered target, but not following
    EXPECT_EQ(fpsz::app::followedAgent(agents, free_fly), nullptr);

    fpsz::app::SpectateState following;
    following.following = true;
    EXPECT_EQ(fpsz::app::followedAgent(agents, following), nullptr);  // no target picked yet
    following.target_id = 42U;
    EXPECT_EQ(fpsz::app::followedAgent(agents, following), nullptr);  // target left
}

TEST(SpectateTest, HudSourceDropsATargetThatDied) {
    std::vector<fpsz::PlayerState> const agents{makeAgent(1, 0, 1)};
    fpsz::app::SpectateState spectate;
    spectate.following = true;
    spectate.target_id = 1U;
    EXPECT_EQ(fpsz::app::followedAgent(agents, spectate), nullptr);
}

TEST(SpectateTest, ListenerFollowsTheFollowedAgentAtTheSpectatorsViewYaw) {
    fpsz::PlayerState agent = makeAgent(2, 250, 1);
    agent.position = fpsz::Vec3Point<fpsz::ExactLength>{fpsz::exactLengthFromMm(1'000),
                                                        fpsz::exactLengthFromMm(2'000),
                                                        fpsz::exactLengthFromMm(300)};
    std::vector<fpsz::PlayerState> const agents{agent};
    fpsz::app::SpectateState spectate;
    spectate.following = true;
    spectate.target_id = 2U;
    fpsz::ListenerPose const fly_pose{fpsz::SoundVec3{9'999.0, 0.0, 0.0}, 9.0};
    fpsz::ListenerPose const ego_pose{fpsz::SoundVec3{0.0, 0.0, 0.0}, 0.0};

    fpsz::ListenerPose const pose = fpsz::app::listenerPose(agents, spectate, /*spectating=*/true,
                                                            /*view_yaw=*/1.25, fly_pose, ego_pose);

    EXPECT_DOUBLE_EQ(pose.position.x, 1'000.0);
    EXPECT_DOUBLE_EQ(pose.position.y, 2'000.0);
    EXPECT_DOUBLE_EQ(pose.position.z, 300.0);
    EXPECT_DOUBLE_EQ(pose.facing_yaw, 1.25);
}

TEST(SpectateTest, ListenerUsesTheFlyCameraWhileFreeFlying) {
    std::vector<fpsz::PlayerState> const agents;  // no target -- free-flying
    fpsz::app::SpectateState const spectate;      // following == false
    fpsz::ListenerPose const fly_pose{fpsz::SoundVec3{5.0, 6.0, 7.0}, 2.5};
    fpsz::ListenerPose const ego_pose{fpsz::SoundVec3{0.0, 0.0, 0.0}, 0.0};

    fpsz::ListenerPose const pose = fpsz::app::listenerPose(agents, spectate, /*spectating=*/true,
                                                            /*view_yaw=*/0.0, fly_pose, ego_pose);

    EXPECT_DOUBLE_EQ(pose.position.x, 5.0);
    EXPECT_DOUBLE_EQ(pose.position.y, 6.0);
    EXPECT_DOUBLE_EQ(pose.position.z, 7.0);
    EXPECT_DOUBLE_EQ(pose.facing_yaw, 2.5);
}

TEST(SpectateTest, ListenerIsTheEgoWhenNotSpectating) {
    std::vector<fpsz::PlayerState> const agents{makeAgent(1, 500, 1)};
    fpsz::app::SpectateState spectate;
    spectate.following = true;  // stale state from a previous spectate session
    spectate.target_id = 1U;
    fpsz::ListenerPose const fly_pose{fpsz::SoundVec3{5.0, 6.0, 7.0}, 2.5};
    fpsz::ListenerPose const ego_pose{fpsz::SoundVec3{11.0, 12.0, 13.0}, 3.5};

    fpsz::ListenerPose const pose = fpsz::app::listenerPose(agents, spectate, /*spectating=*/false,
                                                            /*view_yaw=*/0.0, fly_pose, ego_pose);

    EXPECT_DOUBLE_EQ(pose.position.x, 11.0);
    EXPECT_DOUBLE_EQ(pose.position.y, 12.0);
    EXPECT_DOUBLE_EQ(pose.position.z, 13.0);
    EXPECT_DOUBLE_EQ(pose.facing_yaw, 3.5);
}

}  // namespace
