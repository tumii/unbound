/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/controls.hpp"

#include <cstddef>

#include "src/unbound/shell/ego_context.hpp"
#include "src/unbound/shell/fov_input.hpp"
#include "src/unbound/shell/sim_input_gate.hpp"
#include "src/unbound/shell/tutorial_input.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/wrist_laser.hpp"

namespace unbound::shell {

namespace {

/// \brief Whether `action` is held in `levels`.
bool level(ActionLevels const& levels, InputAction action) {
    return levels[static_cast<std::size_t>(action)];
}

/// \brief Drops the levels that use a weapon: fire, throw and melee attack.
void dropWeaponUse(ActionLevels& levels) {
    for (InputAction action :
         {InputAction::k_fire, InputAction::k_throw, InputAction::k_melee_attack}) {
        levels[static_cast<std::size_t>(action)] = false;
    }
}

/// \brief Drops every weapon-select level of `levels`.
/// \detail The weapon-select keys default to keys (1-4) that overlap the join funnel's loadout
///   keys (1-9), so the two must never both be live.
void dropWeaponSelect(ActionLevels& levels) {
    constexpr InputAction k_weapon_actions[] = {
        InputAction::k_weapon_slot_1,     InputAction::k_weapon_slot_2,
        InputAction::k_weapon_slot_3,     InputAction::k_weapon_slot_4,
        InputAction::k_weapon_slot_melee, InputAction::k_weapon_slot_arm,
        InputAction::k_weapon_next,       InputAction::k_weapon_prev,
        InputAction::k_weapon_last};
    for (InputAction action : k_weapon_actions) {
        levels[static_cast<std::size_t>(action)] = false;
    }
}

}  // namespace

ControlsState makeControlsState(GameConfig const& config) {
    ControlsState state;
    state.fov_state = render::FovControlState{static_cast<double>(config.fov_deg)};
    state.fov_rest_seen = config.fov_deg;
    state.look_fov_deg = static_cast<double>(config.fov_deg);
    return state;
}

ControlsOutput updateControls(ControlsState& state, FrameInputs const& in,
                              CameraState const& cameras, ControlsContext const& context) {
    SessionView const& view = *in.view;
    GameConfig const& config = *in.config;
    LocalPlayerView const& local = view.local;
    if (local.has_body != state.prev_ego_has_body) {
        state.key_mapper.reset();
        state.marker_laser_wait_release = true;
    }
    state.prev_ego_has_body = local.has_body;

    ControlsOutput out;
    out.input_live = app::simInputLive(
        context.app_mode, context.panels.settings_open, context.chat_input_open,
        context.panels.loadout_screen_open || context.panels.match_summary_focused,
        context.panels.tutorial_dialog_open);
    ActionLevels levels = out.input_live ? in.levels : ActionLevels{};
    if (context.panels.large_scoreboard_open) dropWeaponUse(levels);
    dropKeyLevels(*in.input_bindings, context.masked_keys, &levels);

    render::FovCommands fov_commands = app::fovCommandsFromLevels(levels, state.prev_action_levels);
    state.prev_action_levels = levels;
    fov_commands.step_in |= context.wheel_fov_step_in;
    fov_commands.step_out |= context.wheel_fov_step_out;
    render::FovRange const fov_range =
        render::normalizeFovRange(config.fov_min_deg, config.fov_deg, config.fov_max_deg);
    if (config.fov_deg != state.fov_rest_seen) {
        state.fov_rest_seen = config.fov_deg;
        state.fov_state.base_deg = fov_range.rest_deg;
    }
    out.fov_target_deg =
        render::applyFovCommands(&state.fov_state, fov_range, config.fov_step_deg, fov_commands);
    state.look_fov_deg = out.fov_target_deg;

    if (context.funnel_watching) dropWeaponSelect(levels);
    if (in.session != nullptr && in.session->tutorial_active) {
        ui::TutorialView const tutorial = view.tutorial.value_or(ui::TutorialView{});
        levels = app::applyTutorialGates(levels, tutorial.gates, tutorial.completed);
    }
    EgoContext const ego = app::egoContextFrom(view, context.facing_normal);
    out.trajectory_preview_on = app::updateHoldOrToggle(
        &state.trajectory_preview_key, level(levels, InputAction::k_trajectory_preview),
        config.trajectory_preview_toggle);
    MouseLookAngles const view_angles =
        cameras.view_mode != ViewMode::k_side
            ? MouseLookAngles{cameras.look_heading_yaw, cameras.look_view_pitch}
            : MouseLookAngles{context.side_view_yaw, 0.0};
    out.input = state.key_mapper.map(levels, ego, context.keymap_settings, tickFromNanos(in.now_ns),
                                     in.aim_world.value_or(Vec3d{}), view_angles);
    bool const laser_level = level(levels, InputAction::k_marker_laser);
    if (!laser_level) state.marker_laser_wait_release = false;
    bool const laser_key_held = app::updateLaserKey(
        &state.marker_laser_key, laser_level && !state.marker_laser_wait_release,
        config.marker_laser_toggle,
        guidedCarrierAfterSelect(local.state, out.input.intents.select_slot));
    out.input.controls.laser_held = out.input_live && laser_key_held;
    if (context.body_route.has_value()) {
        out.input.controls = app::routedBodyControls(*context.body_route, out.input.controls,
                                                     state.last_body_controls);
        out.input.intents = app::routedBodyIntents(*context.body_route, out.input.intents);
    }
    state.last_body_controls = out.input.controls;
    out.levels = levels;
    return out;
}

}  // namespace unbound::shell
