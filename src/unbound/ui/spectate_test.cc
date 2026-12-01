/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/spectate.hpp"

#include <gtest/gtest.h>

#include "src/unbound/audio/sound_types.hpp"
#include "unbound/game/game_mode.hpp"

namespace {

unbound::PlayerState makeAgent(std::uint64_t agent_id, std::int32_t armor, std::uint8_t team_id) {
    unbound::PlayerState agent;
    agent.spawn.agent_id = agent_id;
    agent.live.vitals.armor = armor;
    agent.spawn.team_id = team_id;
    return agent;
}

TEST(SpectateTest, OnlyLiveNonSpectatorAgentsAreTargets) {
    EXPECT_TRUE(unbound::ui::spectatable(makeAgent(1, 500, 0)));
    EXPECT_FALSE(unbound::ui::spectatable(makeAgent(2, 0, 0)));
    EXPECT_FALSE(unbound::ui::spectatable(makeAgent(3, 500, unbound::k_spectator_team)));
}

TEST(SpectateTest, CycleWrapsAroundLiveAgentsInIdOrder) {
    std::vector<unbound::PlayerState> const agents{makeAgent(7, 500, 1), makeAgent(2, 500, 1),
                                                   makeAgent(4, 500, 2)};
    EXPECT_EQ(unbound::ui::nextSpectateTarget(agents, std::nullopt), 2U);
    EXPECT_EQ(unbound::ui::nextSpectateTarget(agents, 2U), 4U);
    EXPECT_EQ(unbound::ui::nextSpectateTarget(agents, 4U), 7U);
    EXPECT_EQ(unbound::ui::nextSpectateTarget(agents, 7U), 2U);
}

TEST(SpectateTest, CycleSkipsDeadAndSpectatingAgents) {
    std::vector<unbound::PlayerState> const agents{makeAgent(1, 500, 1), makeAgent(2, 0, 1),
                                                   makeAgent(3, 500, unbound::k_spectator_team),
                                                   makeAgent(4, 500, 2)};
    EXPECT_EQ(unbound::ui::nextSpectateTarget(agents, 1U), 4U);
    EXPECT_EQ(unbound::ui::nextSpectateTarget(agents, 4U), 1U);
}

TEST(SpectateTest, CycleFromAVanishedTargetRestartsAtTheLowestId) {
    std::vector<unbound::PlayerState> const agents{makeAgent(5, 500, 1), makeAgent(9, 500, 1)};
    EXPECT_EQ(unbound::ui::nextSpectateTarget(agents, 99U), 5U);
}

TEST(SpectateTest, CycleWithNoLiveAgentsHasNoTarget) {
    std::vector<unbound::PlayerState> const agents{makeAgent(1, 0, 1)};
    EXPECT_FALSE(unbound::ui::nextSpectateTarget(agents, std::nullopt).has_value());
    EXPECT_FALSE(unbound::ui::nextSpectateTarget({}, 3U).has_value());
}

TEST(SpectateTest, HudSourceIsTheFollowedAgentWhileFollowing) {
    std::vector<unbound::PlayerState> const agents{makeAgent(1, 500, 1), makeAgent(2, 250, 2)};
    unbound::ui::SpectateState spectate;
    spectate.following = true;
    spectate.target_id = 2U;
    unbound::PlayerState const* const followed = unbound::ui::followedAgent(agents, spectate);
    ASSERT_NE(followed, nullptr);
    EXPECT_EQ(followed->spawn.agent_id, 2U);
    EXPECT_EQ(followed->live.vitals.armor, 250);
}

TEST(SpectateTest, HudSourceIsNothingWhileFreeFlyingOrTargetless) {
    std::vector<unbound::PlayerState> const agents{makeAgent(1, 500, 1)};
    unbound::ui::SpectateState free_fly;
    free_fly.target_id = 1U;  // remembered target, but not following
    EXPECT_EQ(unbound::ui::followedAgent(agents, free_fly), nullptr);

    unbound::ui::SpectateState following;
    following.following = true;
    EXPECT_EQ(unbound::ui::followedAgent(agents, following), nullptr);  // no target picked yet
    following.target_id = 42U;
    EXPECT_EQ(unbound::ui::followedAgent(agents, following), nullptr);  // target left
}

TEST(SpectateTest, HudSourceDropsATargetThatDied) {
    std::vector<unbound::PlayerState> const agents{makeAgent(1, 0, 1)};
    unbound::ui::SpectateState spectate;
    spectate.following = true;
    spectate.target_id = 1U;
    EXPECT_EQ(unbound::ui::followedAgent(agents, spectate), nullptr);
}

TEST(SpectateTest, ListenerFollowsTheFollowedAgentAtTheSpectatorsViewYaw) {
    unbound::PlayerState agent = makeAgent(2, 250, 1);
    agent.live.body.position = unbound::Vec3Point<unbound::ExactLength>{
        unbound::exactLengthFromMm(1'000), unbound::exactLengthFromMm(2'000),
        unbound::exactLengthFromMm(300)};
    std::vector<unbound::PlayerState> const agents{agent};
    unbound::ui::SpectateState spectate;
    spectate.following = true;
    spectate.target_id = 2U;
    unbound::ListenerPose const fly_pose{.position = unbound::SoundVec3{9'999.0, 0.0, 0.0},
                                         .facing_yaw = 9.0};
    unbound::ListenerPose const ego_pose{.position = unbound::SoundVec3{0.0, 0.0, 0.0},
                                         .facing_yaw = 0.0};

    unbound::ListenerPose const pose =
        unbound::ui::listenerPose(agents, spectate, /*spectating=*/true,
                                  /*view_yaw=*/1.25, fly_pose, ego_pose);

    EXPECT_DOUBLE_EQ(pose.position.x, 1'000.0);
    EXPECT_DOUBLE_EQ(pose.position.y, 2'000.0);
    EXPECT_DOUBLE_EQ(pose.position.z, 300.0);
    EXPECT_DOUBLE_EQ(pose.facing_yaw, 1.25);
}

TEST(SpectateTest, ListenerFollowingCarriesTheAgentsVelocityAndId) {
    using unbound::mm;
    using unbound::s;
    unbound::PlayerState agent = makeAgent(2, 250, 1);
    agent.live.body.velocity =
        unbound::Vec3<unbound::ExactSpeed>{4'000 * mm / s, -5'000 * mm / s, 600 * mm / s};
    std::vector<unbound::PlayerState> const agents{agent};
    unbound::ui::SpectateState spectate;
    spectate.following = true;
    spectate.target_id = 2U;
    unbound::ListenerPose const fly_pose{.velocity = unbound::SoundVec3{1.0, 1.0, 1.0},
                                         .agent_id = 9U};

    unbound::ListenerPose const pose = unbound::ui::listenerPose(
        agents, spectate, /*spectating=*/true, /*view_yaw=*/0.0, fly_pose, fly_pose);

    EXPECT_DOUBLE_EQ(pose.velocity.x, 4'000.0);
    EXPECT_DOUBLE_EQ(pose.velocity.y, -5'000.0);
    EXPECT_DOUBLE_EQ(pose.velocity.z, 600.0);
    EXPECT_EQ(pose.agent_id, std::optional<std::uint64_t>{2U});
}

TEST(SpectateTest, ListenerUsesTheFlyCameraWhileFreeFlying) {
    std::vector<unbound::PlayerState> const agents;  // no target -- free-flying
    unbound::ui::SpectateState const spectate;       // following == false
    unbound::ListenerPose const fly_pose{.position = unbound::SoundVec3{5.0, 6.0, 7.0},
                                         .facing_yaw = 2.5};
    unbound::ListenerPose const ego_pose{.position = unbound::SoundVec3{0.0, 0.0, 0.0},
                                         .facing_yaw = 0.0};

    unbound::ListenerPose const pose =
        unbound::ui::listenerPose(agents, spectate, /*spectating=*/true,
                                  /*view_yaw=*/0.0, fly_pose, ego_pose);

    EXPECT_DOUBLE_EQ(pose.position.x, 5.0);
    EXPECT_DOUBLE_EQ(pose.position.y, 6.0);
    EXPECT_DOUBLE_EQ(pose.position.z, 7.0);
    EXPECT_DOUBLE_EQ(pose.facing_yaw, 2.5);
}

TEST(SpectateTest, ListenerIsTheEgoWhenNotSpectating) {
    std::vector<unbound::PlayerState> const agents{makeAgent(1, 500, 1)};
    unbound::ui::SpectateState spectate;
    spectate.following = true;  // stale state from a previous spectate session
    spectate.target_id = 1U;
    unbound::ListenerPose const fly_pose{.position = unbound::SoundVec3{5.0, 6.0, 7.0},
                                         .facing_yaw = 2.5};
    unbound::ListenerPose const ego_pose{.position = unbound::SoundVec3{11.0, 12.0, 13.0},
                                         .facing_yaw = 3.5};

    unbound::ListenerPose const pose =
        unbound::ui::listenerPose(agents, spectate, /*spectating=*/false,
                                  /*view_yaw=*/0.0, fly_pose, ego_pose);

    EXPECT_DOUBLE_EQ(pose.position.x, 11.0);
    EXPECT_DOUBLE_EQ(pose.position.y, 12.0);
    EXPECT_DOUBLE_EQ(pose.position.z, 13.0);
    EXPECT_DOUBLE_EQ(pose.facing_yaw, 3.5);
}

}  // namespace
