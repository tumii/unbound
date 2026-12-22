/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/frame_scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "src/unbound/animation/sub_tick.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound::app {

namespace {

[[nodiscard]] AgentIdentity const* findRosterTag(std::vector<AgentIdentity> const& roster,
                                                 std::uint64_t agent_id) {
    for (AgentIdentity const& tag : roster) {
        if (tag.agent_id == agent_id) return &tag;
    }
    return nullptr;
}

/// \brief `color` with alpha 255.
[[nodiscard]] Color opaque(Color color) {
    color.a = 255;
    return color;
}

}  // namespace

FrameScene buildFrameScene(FrameSceneInput const& input, ColorPalette const& palette) {
    FrameScene scene;
    scene.now_ns = input.now_ns;
    scene.snapshot_ns = input.snapshot_ns;
    scene.snapshot_arrival_ns = input.snapshot_arrival_ns;
    scene.tick_wall_ns = input.tick_wall_ns;
    scene.slice = input.slice;
    scene.aim_clamp = input.aim_clamp;
    scene.app_mode = input.app_mode;
    scene.view_mode = input.view_mode;
    scene.fly_active = input.fly_active;
    scene.camera_override = input.camera_override;
    scene.debug_overlay = input.debug_overlay;
    scene.look_heading_yaw = input.look_heading_yaw;
    scene.look_view_pitch = input.look_view_pitch;
    scene.fov_target_deg = input.fov_target_deg;
    scene.fov_transition_ms = input.fov_transition_ms;
    scene.third_person_rig = input.third_person_rig;
    scene.ego_aim_point = input.ego_aim_point;

    std::int64_t const pose_ahead_ns =
        std::llround(input.pose_frac * static_cast<double>(k_physics_tick_ns));
    scene.pose_ns = input.snapshot_ns + pose_ahead_ns;

    auto const interpolate_agent = [frac = input.agent_frac,
                                    ahead = pose_ahead_ns * ns](PlayerState agent) {
        Vec3Point<ExactLength> const blended =
            lerpPoint(agent.live.body.prev_position, agent.live.body.position, frac);
        if (agent.live.look.aim_target.has_value()) {
            agent.live.look.aim_target =
                *agent.live.look.aim_target + (blended - agent.live.body.position);
        }
        agent.live.body.position = blended;
        if (agent.live.grapple.phase == GrapplePhase::k_flying) {
            double const back_s = (frac - 1.0) * k_physics_tick.numerical_value_in(s);
            AgentGrapple& hook = agent.live.grapple;
            auto const back = [back_s](ExactLength p, ExactSpeed v) {
                double const moved = static_cast<double>(v.numerical_value_in(mm / s)) * back_s;
                return p + static_cast<std::int64_t>(std::llround(moved)) * mm;
            };
            hook.anchor = {back(hook.anchor.x, hook.hook_velocity.x),
                           back(hook.anchor.y, hook.hook_velocity.y),
                           back(hook.anchor.z, hook.hook_velocity.z)};
        }
        return subTickPoseState(std::move(agent), ahead);
    };

    scene.follow_active = input.follow_active;
    scene.follow_first_person = input.follow_first_person;
    if (input.follow_active) {
        scene.follow_state = interpolate_agent(input.follow_state);
        scene.follow_presentation =
            presentationOf(input.presentation, input.follow_state.spawn.agent_id);
    }

    scene.ego_has_body = input.ego_has_body;
    scene.ego = interpolate_agent(input.ego);
    scene.ego_presentation = presentationOf(input.presentation, input.ego.spawn.agent_id);
    ColorIdentity const ego_identity =
        input.ego_has_body
            ? ColorIdentity{input.ego.spawn.agent_id, input.ego.spawn.team_id, input.ego_player,
                            input.ego_effect}
            : ColorIdentity{palette.viewer.agent_id.value_or(input.ego.spawn.agent_id),
                            palette.viewer.team_id, input.ego_player, input.ego_effect};
    scene.ego_colors = renderAgentColorsOf(paletteAgent(palette, ego_identity));
    scene.ego_name = input.ego_name;
    scene.ego_gender = input.ego_gender;

    scene.agents.reserve(input.bots.size());
    for (PlayerState const& other : input.bots) {
        RenderAgent agent;
        agent.state = interpolate_agent(other);
        agent.presentation = presentationOf(input.presentation, other.spawn.agent_id);
        if (input.knowledge != nullptr) agent.info = infoFor(*input.knowledge, other);
        agent.gender = agentGender(input.roster, other.spawn.agent_id);
        if (AgentIdentity const* tag = findRosterTag(input.roster, other.spawn.agent_id);
            tag != nullptr) {
            agent.colors = renderAgentColorsOf(paletteAgent(
                palette, ColorIdentity{other.spawn.agent_id, other.spawn.team_id,
                                       opaque(tag->body_color), opaque(tag->effect_color)}));
            agent.name = tag->name;
        } else {
            agent.colors = renderAgentColorsOf(
                paletteAgent(palette, ColorIdentity{other.spawn.agent_id, other.spawn.team_id,
                                                    std::nullopt, std::nullopt}));
            agent.name = botDisplayName(other.spawn.suit_type);
        }
        scene.agents.push_back(std::move(agent));
    }

    scene.withheld_agents.reserve(input.withheld_agents.size());
    for (PlayerState const& withheld : input.withheld_agents) {
        scene.withheld_agents.push_back(interpolate_agent(withheld));
    }
    scene.withheld_deployables = input.withheld_deployables;

    scene.projectiles = input.projectiles;
    scene.ended_rounds = input.ended_rounds;
    scene.round_epoch = input.round_epoch;
    scene.explosions = input.explosions;
    scene.deployables = input.deployables;
    scene.rubber_patches = input.rubber_patches;
    scene.flags = input.flags;
    scene.flag_presentation = input.presentation.flags;
    scene.agent_debug = input.agent_debug;
    // ISSUE 26-12-15-03 the scene viewer seeds no map flags, so it shows no map stands
    scene.flag_stands = standsWithFlags(input.flag_stands, input.flags);
    scene.mouse_x = input.mouse_x;
    scene.mouse_y = input.mouse_y;
    return scene;
}

std::vector<MapObjective> standsWithFlags(std::vector<MapObjective> const& stands,
                                          std::vector<FlagState> const& flags) {
    std::vector<MapObjective> kept;
    for (MapObjective const& stand : stands) {
        Vec3Point<ExactLength> const point{
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(stand.x_mm))),
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(stand.y_mm))),
            exactLengthFromMm(static_cast<std::int64_t>(std::llround(stand.z_mm)))};
        bool const has_flag = std::ranges::any_of(flags, [&](FlagState const& flag) {
            return flag.spawn.team_id == stand.team_id && flag.spawn.stand.x == point.x &&
                   flag.spawn.stand.y == point.y && flag.spawn.stand.z == point.z;
        });
        if (has_flag) kept.push_back(stand);
    }
    return kept;
}

}  // namespace unbound::app
