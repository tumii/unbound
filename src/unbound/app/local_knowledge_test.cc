#include "src/unbound/app/local_knowledge.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <vector>

#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {
namespace {

constexpr std::uint64_t k_local_id = 0;

PlayerState agentAt(std::uint64_t id, std::uint8_t team, std::int64_t x_mm) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.vitals.energy = suit::describe(agent.spawn.suit_type).energy;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    agent.live.body.grounded = true;
    return agent;
}

// The local player (team 1) with a body at the origin facing an enemy 60 m along +x.
SessionView playView(TickPoint tick) {
    SessionView view;
    view.world_tick = tick;
    view.local.has_body = true;
    view.local.agent_id = k_local_id;
    view.local.server_team = 1;
    view.local.state = agentAt(k_local_id, 1, 0);
    view.others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{agentAt(1, 2, 60'000)});
    return view;
}

WorldState worldOf(SessionView const& view) {
    PreviewFrame frame;
    frame.tick = view.world_tick;
    frame.ego_has_body = view.local.has_body;
    frame.ego = view.local.state;
    frame.others = view.others.get();
    frame.deployables = view.deployables.get();
    frame.flags = view.flags.get();
    return previewWorld(frame);
}

TickPoint const k_t0 = tickFromNanos(5'000'000'000);

TEST(UpdateLocalKnowledgeTest, AReplayGivesNothingAndLeavesTheTrackerUntouched) {
    GameMap const map = flatFloor();
    SessionView view = playView(k_t0);
    view.replay_playback.active = true;
    visibility::KnowledgeTracker tracker;
    EXPECT_EQ(updateLocalKnowledge(tracker, view, map, k_local_id), nullptr);
    EXPECT_EQ(tracker.steps(), 0u);
    EXPECT_EQ(tracker.held(), nullptr);
}

TEST(UpdateLocalKnowledgeTest, NoSideGivesNothingAndLeavesTheTrackerUntouched) {
    GameMap const map = flatFloor();
    SessionView view = playView(k_t0);
    visibility::KnowledgeTracker tracker;
    (void)updateLocalKnowledge(tracker, view, map, k_local_id);
    std::uint64_t const steps = tracker.steps();
    TeamKnowledge const held = *tracker.held();

    view.local.server_team = k_spectator_team;
    view.world_tick = k_t0 + visibility::k_knowledge_period;
    EXPECT_EQ(updateLocalKnowledge(tracker, view, map, k_local_id), nullptr);
    EXPECT_EQ(tracker.steps(), steps);
    ASSERT_NE(tracker.held(), nullptr);
    EXPECT_EQ(*tracker.held(), held);
}

TEST(UpdateLocalKnowledgeTest, WithASideItMatchesCallingTheTrackerEveryFrame) {
    GameMap const map = flatFloor();
    visibility::KnowledgeTracker via_app;
    visibility::KnowledgeTracker direct;
    KnowledgeSide const side{1, k_local_id};
    for (int frame = 0; frame < 30; ++frame) {
        SessionView const view = playView(k_t0 + visibility::k_knowledge_period * frame / 3);
        TeamKnowledge const* got = updateLocalKnowledge(via_app, view, map, k_local_id);
        TeamKnowledge const& expected = direct.update(worldOf(view), map, side);
        ASSERT_NE(got, nullptr) << frame;
        EXPECT_EQ(*got, expected) << frame;
        EXPECT_EQ(via_app.steps(), direct.steps()) << frame;
    }
}

TEST(UpdateLocalKnowledgeTest, NothingDueMeansNoStep) {
    GameMap const map = flatFloor();
    visibility::KnowledgeTracker tracker;
    (void)updateLocalKnowledge(tracker, playView(k_t0), map, k_local_id);
    std::uint64_t const steps = tracker.steps();
    SessionView const later =
        playView(k_t0 + (visibility::k_knowledge_period - std::int64_t{1} * ns));
    ASSERT_FALSE(tracker.due(later.world_tick, KnowledgeSide{1, k_local_id}));
    TeamKnowledge const* got = updateLocalKnowledge(tracker, later, map, k_local_id);
    EXPECT_EQ(tracker.steps(), steps);
    EXPECT_EQ(got, tracker.held());
}

}  // namespace
}  // namespace unbound::app
