/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: a teamless match in which an enemy far away and out of sight carries the flag. The dead
// player presses the next-player key under its death cam; the knowledge step, the spectator cameras
// and the frame's assembly run in the app's order, and the frame shows the carrier and nobody else.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/spectator_row.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/death.hpp"
#include "src/unbound/shell/frame_assembly.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/funnel_state.hpp"
#include "src/unbound/shell/hot_reload.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {
namespace {

using Ids = std::vector<std::uint64_t>;

constexpr std::uint64_t k_other = 3;  // without a flag; lower than the carrier's id
constexpr std::uint64_t k_carrier = 5;
constexpr std::uint64_t k_player = 9;
constexpr KnowledgeSide k_side{0, k_player};

PlayerState agentAt(std::uint64_t id, std::int64_t x_mm, std::int64_t y_mm) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = 0;
    agent.live.vitals.armor = 500;
    agent.live.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    agent.live.body.grounded = true;
    return agent;
}

TEST(SpectateFlagCarrierSmokeTest, TheNextPlayerKeyFollowsTheUnseenCarrierAndShowsOnlyIt) {
    GameMap const map = flatFloor();
    // Both enemies stand behind the player's (held) body, outside its detection sphere.
    std::int64_t const far_mm =
        2 * static_cast<std::int64_t>(k_agent_detection.sparse_range.numerical_value_in(mm));
    WorldState world;
    world.tick = tickFromNanos(2'000'000'000);
    world.agents = {agentAt(k_other, far_mm, 3000), agentAt(k_carrier, far_mm, 0),
                    agentAt(k_player, 0, 0)};
    world.agents[2].live.look.view_yaw = yawToQuantum(std::numbers::pi);
    FlagState flag;
    flag.spawn.team_id = 0;
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = k_carrier;
    flag.live.position = world.agents[1].live.body.position;
    world.flags = {flag};

    auto const view = std::make_shared<SessionView>();
    view->world_tick = world.tick;
    view->team_count = 0;
    view->match.mode = ModeKind::k_ffa;
    view->local.world_tick = world.tick;
    view->local.server_team = 0;
    view->local.agent_id = k_player;
    view->local.has_body = true;
    view->local.state = world.agents[2];
    view->others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{world.agents[0], world.agents[1]});
    view->flags = std::make_shared<std::vector<FlagState> const>(world.flags);

    GameConfig const config;
    shell::ShellBindings const bindings;
    InputBindings const input_bindings;
    shell::ShellSession const session;
    shell::FrameInputs in;
    in.config = &config;
    in.bindings = &bindings;
    in.input_bindings = &input_bindings;
    in.session = &session;
    in.view = view;
    in.now_ns = 1'000'000'000;
    in.display_width = 1280.0F;
    in.display_height = 720.0F;
    in.backend_3d = true;
    in.supports_mouselook = true;

    visibility::KnowledgeTracker tracker;
    TeamKnowledge const& agents = tracker.update(world, map, k_side);
    ASSERT_EQ(infoFor(agents, world.agents[0]), (AgentInfo{0, false})) << "test setup: unseen";
    ASSERT_EQ(infoFor(agents, world.agents[1]), (AgentInfo{k_info_quarters, false}));
    RoundKnowledge const rounds{.side = k_side, .updated_at = world.tick};
    in.knowledge = &agents;
    in.round_knowledge = &rounds;

    // Under the death cam, the player presses the next-player key.
    shell::DeathState death;
    death.death_cam = shell::DeathCam{};
    death.death_cam_posed = true;
    shell::AssemblyState state = shell::makeAssemblyState(in.now_ns);
    shell::beginAssemblyFrame(state, *view, session, death, false, in.now_ns);
    ASSERT_TRUE(state.spectator_hud_active);
    shell::CameraState cameras = shell::makeCameraState(session, config, Vec3d{});
    shell::CameraContext camera_context;
    camera_context.supports_mouselook = true;
    shell::RequestState ids;
    shell::ShellRequests requests;
    std::vector<shell::ShellCommand> const keys{
        shell::SpectatorKey{{shell::SpectatorCommandKind::k_next}}};
    (void)shell::applyCameraCommands(cameras, in, keys, camera_context, ids, requests);
    shell::WatchContext watch;
    watch.death_cam_active = true;
    watch.supports_mouselook = true;
    (void)shell::updateWatching(cameras, in, shell::CameraRequest{}, watch);
    shell::SpectatorStepContext step;
    step.supports_mouselook = true;
    step.destination = CameraPose{};
    std::optional<ui::SpectatorFrame> const frame = shell::stepSpectatorCamera(cameras, in, step);
    ASSERT_TRUE(frame.has_value());
    EXPECT_EQ(frame->follow_id, std::optional<std::uint64_t>{k_carrier});

    OverviewLevels const overview_levels{.terrains = {OverviewTerrain{}}};
    OverviewStructureLevels const structures;
    std::vector<MapObjective> const flag_stands;
    shell::AssemblyContext context{.map = map,
                                   .overview_levels = overview_levels,
                                   .overview_structures = structures,
                                   .flag_stands = flag_stands};
    context.spectator_frame = frame;
    shell::FrameAssembly const a =
        shell::assembleFrame(state, in, context, shell::ScreenState{}, cameras, death,
                             shell::FunnelState{}, shell::HotReloadState{});

    EXPECT_TRUE(a.watcher);
    ASSERT_NE(a.hud.followed, nullptr);
    EXPECT_EQ(a.hud.followed->spawn.agent_id, k_carrier);
    Ids bodies;
    for (PlayerState const& b : a.scene.bots) bodies.push_back(b.spawn.agent_id);
    EXPECT_EQ(bodies, (Ids{k_carrier}));
    Ids on_overview;
    for (OverviewAgent const& o : state.overview_frame.agents) on_overview.push_back(o.agent_id);
    EXPECT_EQ(on_overview, (Ids{k_player, k_carrier}));
    Ids rows;
    for (render::SpectatorRow const& r : state.spectator_rows) {
        rows.push_back(r.agent_id);
        EXPECT_EQ(r.followed, r.agent_id == k_carrier) << r.agent_id;
    }
    EXPECT_EQ(rows, (Ids{k_carrier, k_player}));
}

}  // namespace
}  // namespace unbound::app
