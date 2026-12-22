/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/local_knowledge.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "src/unbound/app/knowledge_worker.hpp"
#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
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

std::shared_ptr<GameMap const> flatMap() { return std::make_shared<GameMap const>(flatFloor()); }

profile::ThreadProfileSettings workerSettings() {
    return profile::ThreadProfileSettings{"knowledge", std::nullopt, 0, std::nullopt};
}

TEST(UpdateLocalKnowledgeTest, AReplayGivesNothingAndLeavesTheWorkerUntouched) {
    std::shared_ptr<GameMap const> const map = flatMap();
    SessionView view = playView(k_t0);
    view.replay_playback.active = true;
    KnowledgeWorker worker(workerSettings());
    EXPECT_EQ(updateLocalKnowledge(worker, view, map, k_local_id, std::nullopt), nullptr);
    worker.waitIdle();
    worker.collect();
    EXPECT_EQ(worker.steps(), 0u);
    EXPECT_EQ(worker.held(), nullptr);
}

TEST(UpdateLocalKnowledgeTest, NoSideGivesNothingAndLeavesTheWorkerUntouched) {
    std::shared_ptr<GameMap const> const map = flatMap();
    SessionView view = playView(k_t0);
    KnowledgeWorker worker(workerSettings());
    (void)updateLocalKnowledge(worker, view, map, k_local_id, std::nullopt);
    worker.waitIdle();
    worker.collect();
    std::uint64_t const steps = worker.steps();
    ASSERT_NE(worker.held(), nullptr);
    TeamKnowledge const held = *worker.held();

    view.local.server_team = k_spectator_team;
    view.world_tick = k_t0 + visibility::k_knowledge_period;
    EXPECT_EQ(updateLocalKnowledge(worker, view, map, k_local_id, std::nullopt), nullptr);
    worker.waitIdle();
    // Collecting here would pick up any step the call submitted; there is none.
    worker.collect();
    EXPECT_EQ(worker.steps(), steps);
    ASSERT_NE(worker.held(), nullptr);
    EXPECT_EQ(*worker.held(), held);
}

TEST(UpdateLocalKnowledgeTest, WithASideTheFirstCallGivesEmptyKnowledge) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(workerSettings());
    TeamKnowledge const* got =
        updateLocalKnowledge(worker, playView(k_t0), map, k_local_id, std::nullopt);
    ASSERT_NE(got, nullptr);
    EXPECT_TRUE(got->agents.empty());
    worker.waitIdle();
}

TEST(UpdateLocalKnowledgeTest, WaitingIdleGivesTheTrackersKnowledgeOneCallLater) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(workerSettings());
    visibility::KnowledgeTracker direct;
    KnowledgeSide const side{1, k_local_id};
    std::optional<TeamKnowledge> previous;
    for (int frame = 0; frame < 30; ++frame) {
        SessionView const view = playView(k_t0 + visibility::k_knowledge_period * frame / 3);
        TeamKnowledge const* got =
            updateLocalKnowledge(worker, view, map, k_local_id, std::nullopt);
        worker.waitIdle();
        ASSERT_NE(got, nullptr) << frame;
        if (previous.has_value()) EXPECT_EQ(*got, *previous) << frame;
        previous = direct.update(worldOf(view), *map, side);
    }
}

TEST(UpdateLocalKnowledgeTest, NothingDueMeansNoStep) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(workerSettings());
    (void)updateLocalKnowledge(worker, playView(k_t0), map, k_local_id, std::nullopt);
    worker.waitIdle();
    (void)updateLocalKnowledge(worker, playView(k_t0), map, k_local_id, std::nullopt);
    worker.waitIdle();
    worker.collect();
    std::uint64_t const steps = worker.steps();
    // Every submitted step is one worker profile frame, due or not: the frame count tells a
    // skipped submit apart from a submit that stepped nothing.
    std::size_t const frames = worker.capture().frames.size();
    SessionView const later =
        playView(k_t0 + (visibility::k_knowledge_period - std::int64_t{1} * ns));
    ASSERT_FALSE(worker.wants(later.world_tick, KnowledgeSide{1, k_local_id}));
    TeamKnowledge const* got = updateLocalKnowledge(worker, later, map, k_local_id, std::nullopt);
    worker.waitIdle();
    worker.collect();
    EXPECT_EQ(worker.steps(), steps);
    EXPECT_EQ(worker.capture().frames.size(), frames);
    EXPECT_EQ(got, worker.held());
}

// A replay of the play view: every agent, the recorded viewer included, is in `others`.
SessionView replayView(TickPoint tick) {
    SessionView view = playView(tick);
    view.replay_playback.active = true;
    view.local.has_body = false;
    view.local.server_team = k_spectator_team;
    view.others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{agentAt(3, 1, 0), agentAt(4, 2, 60'000), agentAt(5, 0, 30'000)});
    return view;
}

TEST(UpdateLocalKnowledgeTest, OutsideAReplayABodiedTeamOneViewStepsItsOwnSide) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(workerSettings());
    TeamKnowledge const* got = updateLocalKnowledge(worker, playView(k_t0), map, k_local_id, 1);
    worker.waitIdle();
    ASSERT_NE(got, nullptr);
    EXPECT_EQ(got->side, (KnowledgeSide{1, k_local_id}));
    got = updateLocalKnowledge(worker, playView(k_t0), map, k_local_id, 1);
    worker.waitIdle();
    ASSERT_NE(got, nullptr);
    EXPECT_EQ(got->side, (KnowledgeSide{1, k_local_id}));
}

TEST(UpdateLocalKnowledgeTest, InATeamModeABodilessTeamZeroViewGivesNothingDespiteAPov) {
    std::shared_ptr<GameMap const> const map = flatMap();
    SessionView view = playView(k_t0);
    view.team_count = 2;
    view.local.has_body = false;
    view.local.server_team = 0;
    KnowledgeWorker worker(workerSettings());
    EXPECT_EQ(updateLocalKnowledge(worker, view, map, k_local_id, 1), nullptr);
    worker.waitIdle();
    worker.collect();
    EXPECT_EQ(worker.steps(), 0u);
    EXPECT_EQ(worker.held(), nullptr);
}

// The spectator view is neutral: a player who spectates while its own teamless marker still marks
// an enemy gathers no side, so no tracked tube of that marker is drawn for it.
TEST(UpdateLocalKnowledgeTest, ASpectatorOwningALiveMarkerGivesNothing) {
    std::shared_ptr<GameMap const> const map = flatMap();
    DeployableState marker;
    marker.spawn.id = 9;
    marker.spawn.owner = k_local_id;
    marker.spawn.team_id = 0;
    marker.spawn.kind = DeployableKind::k_marker_turret;
    marker.live.marked_agent = 1;
    marker.live.tracked_agent = 1;
    SessionView view = playView(k_t0);
    view.local.has_body = false;
    view.local.server_team = k_spectator_team;
    view.local.state = agentAt(k_local_id, 0, 0);
    view.others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{agentAt(1, 0, 60'000)});
    view.deployables =
        std::make_shared<std::vector<DeployableState> const>(std::vector<DeployableState>{marker});
    KnowledgeWorker worker(workerSettings());
    EXPECT_EQ(updateLocalKnowledge(worker, view, map, k_local_id, std::nullopt), nullptr);
    worker.waitIdle();
    worker.collect();
    EXPECT_EQ(worker.steps(), 0u);
}

TEST(UpdateLocalKnowledgeTest, ADeadTeamlessPlayerWithoutABodyKeepsItsOwnSide) {
    std::shared_ptr<GameMap const> const map = flatMap();
    SessionView view = playView(k_t0);
    view.team_count = 0;
    view.local.has_body = false;
    view.local.server_team = 0;
    KnowledgeWorker worker(workerSettings());
    TeamKnowledge const* got = updateLocalKnowledge(worker, view, map, k_local_id, std::nullopt);
    worker.waitIdle();
    ASSERT_NE(got, nullptr);
    EXPECT_EQ(got->side, (KnowledgeSide{0, k_local_id}));
    worker.collect();
    EXPECT_GT(worker.steps(), 0u);
}

TEST(UpdateLocalKnowledgeTest, AReplayWithAnUnknownPovGivesNothingAndLeavesTheWorkerUntouched) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(workerSettings());
    EXPECT_EQ(updateLocalKnowledge(worker, replayView(k_t0), map, k_local_id, 99), nullptr);
    worker.waitIdle();
    worker.collect();
    EXPECT_EQ(worker.steps(), 0u);
    EXPECT_EQ(worker.held(), nullptr);
}

TEST(UpdateLocalKnowledgeTest, AReplayPovOfTeamTwoStepsThatAgentsSide) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(workerSettings());
    KnowledgeSide const side{2, 4};
    TeamKnowledge const* got = updateLocalKnowledge(worker, replayView(k_t0), map, k_local_id, 4);
    worker.waitIdle();
    ASSERT_NE(got, nullptr);
    EXPECT_EQ(got->side, side);
    got = updateLocalKnowledge(worker, replayView(k_t0), map, k_local_id, 4);
    worker.waitIdle();
    ASSERT_NE(got, nullptr);
    EXPECT_EQ(got->side, side);
    worker.collect();
    EXPECT_GT(worker.steps(), 0u);
}

TEST(UpdateLocalKnowledgeTest, AReplayPovOfTeamZeroStepsThatAgentsOwnSide) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(workerSettings());
    TeamKnowledge const* got = updateLocalKnowledge(worker, replayView(k_t0), map, k_local_id, 5);
    worker.waitIdle();
    ASSERT_NE(got, nullptr);
    EXPECT_EQ(got->side, (KnowledgeSide{0, 5}));
}

TEST(UpdateLocalKnowledgeTest, AReplayPovGivesTheTrackersKnowledgeOneCallLater) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(workerSettings());
    visibility::KnowledgeTracker direct;
    KnowledgeSide const side{1, 3};
    std::optional<TeamKnowledge> previous;
    for (int frame = 0; frame < 30; ++frame) {
        SessionView const view = replayView(k_t0 + visibility::k_knowledge_period * frame / 3);
        TeamKnowledge const* got = updateLocalKnowledge(worker, view, map, k_local_id, 3);
        worker.waitIdle();
        ASSERT_NE(got, nullptr) << frame;
        if (previous.has_value()) EXPECT_EQ(*got, *previous) << frame;
        previous = direct.update(worldOf(view), *map, side);
    }
}

TEST(UpdateLocalKnowledgeTest, ALivePlaybackWithAPovGivesNothingAndLeavesTheWorkerUntouched) {
    std::shared_ptr<GameMap const> const map = flatMap();
    SessionView view = replayView(k_t0);
    view.replay_playback.live = true;
    KnowledgeWorker worker(workerSettings());
    EXPECT_EQ(updateLocalKnowledge(worker, view, map, k_local_id, 4), nullptr);
    worker.waitIdle();
    worker.collect();
    EXPECT_EQ(worker.steps(), 0u);
    EXPECT_EQ(worker.held(), nullptr);
}

}  // namespace
}  // namespace unbound::app
