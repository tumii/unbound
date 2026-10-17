#include "src/unbound/app/frame_scene.hpp"

#include <cmath>

#include "src/unbound/animation/sub_tick.hpp"
#include "src/unbound/core/interp.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound::app {

namespace {

// The RenderColor analogue of a bot with no roster entry.
constexpr RenderColor k_bot_body_color{0.6f, 0.6f, 0.68f, 1.0f};
constexpr RenderColor k_bot_effect_color{0.7f, 0.7f, 0.78f, 1.0f};

[[nodiscard]] AgentIdentity const* findRosterTag(std::vector<AgentIdentity> const& roster,
                                                 std::uint64_t agent_id) {
    for (AgentIdentity const& tag : roster) {
        if (tag.agent_id == agent_id) return &tag;
    }
    return nullptr;
}

[[nodiscard]] RenderColor colorFromRgb255(int r, int g, int b) {
    return RenderColor{static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f,
                       static_cast<float>(b) / 255.0f, 1.0f};
}

}  // namespace

FrameScene buildFrameScene(FrameSceneInput const& input) {
    FrameScene scene;
    scene.now_ns = input.now_ns;
    scene.snapshot_ns = input.snapshot_ns;
    scene.snapshot_arrival_ns = input.snapshot_arrival_ns;
    scene.tick_wall_ns = input.tick_wall_ns;
    scene.slice = input.slice;
    scene.app_mode = input.app_mode;
    scene.view_mode = input.view_mode;
    scene.fly_active = input.fly_active;
    scene.camera_override = input.camera_override;
    scene.debug_overlay = input.debug_overlay;
    scene.look_heading_yaw = input.look_heading_yaw;
    scene.look_view_pitch = input.look_view_pitch;
    scene.fov_target_deg = input.fov_target_deg;
    scene.fov_transition_ms = input.fov_transition_ms;
    scene.third_person_camera_yaw = input.third_person_camera_yaw;
    scene.third_person_camera_pitch = input.third_person_camera_pitch;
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
    scene.ego_body_color = input.ego_body_color;
    scene.ego_effect_color = input.ego_effect_color;
    scene.ego_name = input.ego_name;

    scene.agents.reserve(input.bots.size());
    for (PlayerState const& other : input.bots) {
        RenderAgent agent;
        agent.state = interpolate_agent(other);
        agent.presentation = presentationOf(input.presentation, other.spawn.agent_id);
        if (AgentIdentity const* tag = findRosterTag(input.roster, other.spawn.agent_id);
            tag != nullptr) {
            agent.body_color =
                colorFromRgb255(tag->body_color.r, tag->body_color.g, tag->body_color.b);
            agent.effect_color =
                colorFromRgb255(tag->effect_color.r, tag->effect_color.g, tag->effect_color.b);
            agent.name = tag->name;
        } else {
            agent.body_color = k_bot_body_color;
            agent.effect_color = k_bot_effect_color;
            agent.name = botDisplayName(other.spawn.suit_type);
        }
        scene.agents.push_back(std::move(agent));
    }

    scene.projectiles = input.projectiles;
    scene.ended_rounds = input.ended_rounds;
    scene.round_epoch = input.round_epoch;
    scene.explosions = input.explosions;
    scene.deployables = input.deployables;
    scene.flags = input.flags;
    scene.flag_presentation = input.presentation.flags;
    scene.agent_debug = input.agent_debug;
    scene.flag_stands = input.flag_stands;
    scene.mouse_x = input.mouse_x;
    scene.mouse_y = input.mouse_y;
    return scene;
}

}  // namespace unbound::app
