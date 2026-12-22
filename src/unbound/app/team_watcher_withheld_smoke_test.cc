/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: a team-1 player plays one frame and is under its death cam in the next. An enemy its team
// does not know of carries the team-1 flag with its laser on. Both frames go through assembleFrame,
// buildAssembledScene, the debris field and assembleOverlays, as the app and its 3D renderer do.
// In a third frame the enemy has died, while the overlay parts still hold its beam.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/app/world_overlays.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/render/debris.hpp"
#include "src/unbound/render/flag_holder.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/death.hpp"
#include "src/unbound/shell/frame_assembly.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/funnel_state.hpp"
#include "src/unbound/shell/hot_reload.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {
namespace {

constexpr std::uint64_t k_mate = 1;
constexpr std::uint64_t k_enemy = 3;
constexpr std::uint64_t k_player = 9;
constexpr KnowledgeSide k_side{1, k_player};
constexpr std::int64_t k_frame_ns = 16'000'000;

PlayerState laseringAgent(std::uint64_t id, std::uint8_t team, std::int64_t x_mm) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    agent.live.vitals.armor = 500;
    agent.live.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    agent.live.body.grounded = true;
    agent.live.look.laser_on = true;
    agent.live.look.laser_warmup_ns = k_laser_warmup_ns;
    return agent;
}

bool drawsAgent(FrameScene const& scene, std::uint64_t id) {
    return std::ranges::any_of(scene.agents,
                               [id](RenderAgent const& a) { return a.state.spawn.agent_id == id; });
}

bool drawsBeamOf(PreviewOverlays const& overlays, std::uint64_t id) {
    return std::ranges::any_of(overlays.agent_beams,
                               [id](MarkerBeam const& b) { return b.wrist_agent == id; });
}

std::vector<render::DebrisSuit> suitsOf(FrameScene const& scene) {
    std::vector<render::DebrisSuit> suits;
    for (RenderAgent const& agent : scene.agents) {
        render::DebrisSuit suit;
        suit.state = agent.state;
        suit.aim = weaponAimOf(agent.state, scene.aim_clamp);
        suits.push_back(suit);
    }
    return suits;
}

TEST(TeamWatcherWithheldSmokeTest, AHiddenFlagCarrierLeavesNoDebrisAndNoBeamButHoldsItsFlag) {
    GameMap const map = flatFloor();
    WorldState world;
    world.tick = tickFromNanos(2'000'000'000);
    world.agents = {laseringAgent(k_mate, 1, 0), laseringAgent(k_enemy, 2, 5000),
                    laseringAgent(k_player, 1, -5000)};
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = k_enemy;
    flag.live.position = world.agents[1].live.body.position;
    world.flags = {flag};

    auto const view = std::make_shared<SessionView>();
    view->world_tick = world.tick;
    view->team_count = 2;
    view->match.mode = ModeKind::k_ctf;
    view->local.world_tick = world.tick;
    view->local.server_team = k_side.team_id;
    view->local.agent_id = k_player;
    view->local.has_body = true;
    view->local.state = world.agents[2];
    view->others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{world.agents[0], world.agents[1]});
    view->flags = std::make_shared<std::vector<FlagState> const>(world.flags);

    // The team knows nothing of the enemy.
    TeamKnowledge const agents{.side = k_side, .updated_at = world.tick};
    RoundKnowledge const rounds{.side = k_side, .updated_at = world.tick};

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
    in.knowledge = &agents;
    in.round_knowledge = &rounds;
    OverviewLevels const overview_levels{.terrains = {OverviewTerrain{}}};
    OverviewStructureLevels const structures;
    std::vector<MapObjective> const flag_stands;
    shell::AssemblyContext const context{.map = map,
                                         .overview_levels = overview_levels,
                                         .overview_structures = structures,
                                         .flag_stands = flag_stands};
    shell::AssemblyState state = shell::makeAssemblyState(in.now_ns);
    shell::DeathState death;
    ColorPalette const palette;
    auto const scene_of_frame = [&] {
        shell::beginAssemblyFrame(state, *in.view, session, death, false, in.now_ns);
        return shell::buildAssembledScene(
            shell::assembleFrame(state, in, context, shell::ScreenState{}, shell::CameraState{},
                                 death, shell::FunnelState{}, shell::HotReloadState{}),
            palette);
    };
    WorldOverlayInputs overlay_inputs;
    overlay_inputs.world = &world;
    overlay_inputs.map = &map;
    overlay_inputs.constraint = freeHeading();
    overlay_inputs.ego_has_body = true;
    overlay_inputs.ego_id = k_player;
    WorldOverlayParts const parts = buildWorldOverlayParts(overlay_inputs);

    // Playing: everything is drawn, and the debris field remembers both suits.
    FrameScene const playing = scene_of_frame();
    ASSERT_TRUE(drawsAgent(playing, k_enemy));
    EXPECT_TRUE(drawsBeamOf(assembleOverlays({}, &parts, playing, palette, false), k_enemy));
    render::DebrisField field;
    render::updateDebrisField(field, suitsOf(playing), {}, map, 0, 0);

    // The next frame: under the death cam.
    in.now_ns += k_frame_ns;
    death.death_cam = shell::DeathCam{};
    death.death_cam_posed = true;
    FrameScene const watching = scene_of_frame();
    ASSERT_TRUE(state.spectator_hud_active) << "test setup: under the death cam";
    EXPECT_FALSE(drawsAgent(watching, k_enemy));
    EXPECT_TRUE(drawsAgent(watching, k_mate));

    render::DebrisField unforgotten = field;
    render::updateDebrisField(unforgotten, suitsOf(watching), {}, map, k_frame_ns, 0);
    EXPECT_FALSE(unforgotten.pieces.empty()) << "test setup: the enemy was a suit of last frame";
    std::vector<std::uint64_t> withheld;
    for (PlayerState const& a : watching.withheld_agents) withheld.push_back(a.spawn.agent_id);
    render::forgetDebrisSuits(field, withheld);
    render::updateDebrisField(field, suitsOf(watching), {}, map, k_frame_ns, 0);
    EXPECT_TRUE(field.pieces.empty());

    PreviewOverlays const overlays = assembleOverlays({}, &parts, watching, palette, true);
    EXPECT_FALSE(drawsBeamOf(overlays, k_enemy));
    EXPECT_TRUE(drawsBeamOf(overlays, k_mate));

    ASSERT_EQ(watching.flags.size(), 1U);
    PlayerState const* const holder = render::flagHolderOf(watching, watching.flags[0].live.holder);
    ASSERT_NE(holder, nullptr);
    EXPECT_EQ(holder->spawn.agent_id, k_enemy);

    // The enemy dies: it is gone from the view, so the frame neither draws nor withholds it.
    auto const later = std::make_shared<SessionView>(*view);
    later->others =
        std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{world.agents[0]});
    later->flags = std::make_shared<std::vector<FlagState> const>();
    in.view = later;
    in.now_ns += k_frame_ns;
    FrameScene const after_death = scene_of_frame();
    ASSERT_FALSE(drawsAgent(after_death, k_enemy)) << "test setup";
    ASSERT_TRUE(after_death.withheld_agents.empty()) << "test setup: in neither list";
    ASSERT_TRUE(drawsAgent(after_death, k_mate)) << "test setup";
    PreviewOverlays const trailing = assembleOverlays({}, &parts, after_death, palette, true);
    EXPECT_FALSE(drawsBeamOf(trailing, k_enemy));
    EXPECT_TRUE(drawsBeamOf(trailing, k_mate));
}

}  // namespace
}  // namespace unbound::app
