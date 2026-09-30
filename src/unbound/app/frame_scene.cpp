#include "src/unbound/app/frame_scene.hpp"

#include <cmath>

#include "src/unbound/animation/sub_tick.hpp"
#include "src/unbound/core/interp.hpp"
#include "unbound/game/bot_name.hpp"

namespace unbound::app {

namespace {

// The RenderColor analogue of a bot with no roster entry -- main.cpp's old
// k_bot_body_color / k_bot_effect_color, moved here with the code that used
// them (A.1's factor-out); main.cpp itself no longer has a copy.
constexpr RenderColor k_bot_body_color{0.6f, 0.6f, 0.68f, 1.0f};
constexpr RenderColor k_bot_effect_color{0.7f, 0.7f, 0.78f, 1.0f};

[[nodiscard]] PlayerTag const* findRosterTag(std::vector<PlayerTag> const& roster,
                                             std::uint64_t agent_id) {
    for (PlayerTag const& tag : roster) {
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
    scene.allow_camera_input = input.allow_camera_input;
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
            lerpPoint(agent.body.prev_position, agent.body.position, frac);
        if (agent.look.aim_target.has_value()) {
            agent.look.aim_target = *agent.look.aim_target + (blended - agent.body.position);
        }
        agent.body.position = blended;
        return subTickPoseState(std::move(agent), ahead);
    };

    scene.follow_active = input.follow_active;
    scene.follow_first_person = input.follow_first_person;
    if (input.follow_active) scene.follow_state = interpolate_agent(input.follow_state);

    scene.ego_has_body = input.ego_has_body;
    scene.ego = interpolate_agent(input.ego);
    scene.ego_body_color = input.ego_body_color;
    scene.ego_effect_color = input.ego_effect_color;
    scene.ego_name = input.ego_name;

    scene.agents.reserve(input.bots.size());
    for (PlayerState const& other : input.bots) {
        RenderAgent agent;
        agent.state = interpolate_agent(other);
        if (PlayerTag const* tag = findRosterTag(input.roster, other.agent_id); tag != nullptr) {
            agent.body_color = colorFromRgb255(tag->color_r, tag->color_g, tag->color_b);
            agent.effect_color = colorFromRgb255(tag->effect_r, tag->effect_g, tag->effect_b);
            agent.name = tag->name;
        } else {
            agent.body_color = k_bot_body_color;
            agent.effect_color = k_bot_effect_color;
            agent.name = botDisplayName(other.suit_type);
        }
        scene.agents.push_back(std::move(agent));
    }

    scene.projectiles = input.projectiles;
    scene.ended_rounds = input.ended_rounds;
    scene.round_epoch = input.round_epoch;
    scene.explosions = input.explosions;
    scene.deployables = input.deployables;
    scene.flags = input.flags;
    scene.agent_debug = input.agent_debug;
    scene.flag_stands = input.flag_stands;
    scene.mouse_x = input.mouse_x;
    scene.mouse_y = input.mouse_y;
    return scene;
}

}  // namespace unbound::app
