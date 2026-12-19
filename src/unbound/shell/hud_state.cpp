/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/hud_state.hpp"

#include "unbound/common/angle.hpp"
#include "unbound/kinematics/arm_pouch.hpp"
#include "unbound/kinematics/debug.hpp"
#include "unbound/kinematics/presentation_fold.hpp"

namespace unbound::app {

std::array<std::string, 64> hudLinesFromConfig(GameConfig const& config) {
    return {
        config.hud_element_1,  config.hud_element_2,  config.hud_element_3,  config.hud_element_4,
        config.hud_element_5,  config.hud_element_6,  config.hud_element_7,  config.hud_element_8,
        config.hud_element_9,  config.hud_element_10, config.hud_element_11, config.hud_element_12,
        config.hud_element_13, config.hud_element_14, config.hud_element_15, config.hud_element_16,
        config.hud_element_17, config.hud_element_18, config.hud_element_19, config.hud_element_20,
        config.hud_element_21, config.hud_element_22, config.hud_element_23, config.hud_element_24,
        config.hud_element_25, config.hud_element_26, config.hud_element_27, config.hud_element_28,
        config.hud_element_29, config.hud_element_30, config.hud_element_31, config.hud_element_32,
        config.hud_element_33, config.hud_element_34, config.hud_element_35, config.hud_element_36,
        config.hud_element_37, config.hud_element_38, config.hud_element_39, config.hud_element_40,
        config.hud_element_41, config.hud_element_42, config.hud_element_43, config.hud_element_44,
        config.hud_element_45, config.hud_element_46, config.hud_element_47, config.hud_element_48,
        config.hud_element_49, config.hud_element_50, config.hud_element_51, config.hud_element_52,
        config.hud_element_53, config.hud_element_54, config.hud_element_55, config.hud_element_56,
        config.hud_element_57, config.hud_element_58, config.hud_element_59, config.hud_element_60,
        config.hud_element_61, config.hud_element_62, config.hud_element_63, config.hud_element_64,
    };
}

std::array<std::string, 64> spectatorHudLinesFromConfig(GameConfig const& config) {
    return {
        config.spectator_element_1,  config.spectator_element_2,  config.spectator_element_3,
        config.spectator_element_4,  config.spectator_element_5,  config.spectator_element_6,
        config.spectator_element_7,  config.spectator_element_8,  config.spectator_element_9,
        config.spectator_element_10, config.spectator_element_11, config.spectator_element_12,
        config.spectator_element_13, config.spectator_element_14, config.spectator_element_15,
        config.spectator_element_16, config.spectator_element_17, config.spectator_element_18,
        config.spectator_element_19, config.spectator_element_20, config.spectator_element_21,
        config.spectator_element_22, config.spectator_element_23, config.spectator_element_24,
        config.spectator_element_25, config.spectator_element_26, config.spectator_element_27,
        config.spectator_element_28, config.spectator_element_29, config.spectator_element_30,
        config.spectator_element_31, config.spectator_element_32, config.spectator_element_33,
        config.spectator_element_34, config.spectator_element_35, config.spectator_element_36,
        config.spectator_element_37, config.spectator_element_38, config.spectator_element_39,
        config.spectator_element_40, config.spectator_element_41, config.spectator_element_42,
        config.spectator_element_43, config.spectator_element_44, config.spectator_element_45,
        config.spectator_element_46, config.spectator_element_47, config.spectator_element_48,
        config.spectator_element_49, config.spectator_element_50, config.spectator_element_51,
        config.spectator_element_52, config.spectator_element_53, config.spectator_element_54,
        config.spectator_element_55, config.spectator_element_56, config.spectator_element_57,
        config.spectator_element_58, config.spectator_element_59, config.spectator_element_60,
        config.spectator_element_61, config.spectator_element_62, config.spectator_element_63,
        config.spectator_element_64,
    };
}

std::string crosshairNameFromLayout(render::HudLayout const& layout) {
    for (render::HudElement const& e : layout.elements) {
        if (e.enabled && e.type == render::HudElementType::k_crosshair) return e.file;
    }
    return "";
}

HudKeyLevels hudKeyLevelsFromActionLevels(ActionLevels const& levels) {
    auto const at = [&](InputAction action) { return levels[static_cast<std::size_t>(action)]; };
    bool const up_jump = at(InputAction::k_up_jump);
    bool const up_jet = at(InputAction::k_up_jet);
    bool const up_jump_jet = at(InputAction::k_up_jump_jet);
    bool const ski_down = at(InputAction::k_ski_down);
    HudKeyLevels keys;
    keys.up = at(InputAction::k_up) || up_jump || up_jet || up_jump_jet;
    keys.jump = at(InputAction::k_jump) || up_jump || up_jump_jet;
    keys.down = at(InputAction::k_down) || ski_down;
    keys.ski = at(InputAction::k_ski) || ski_down;
    keys.jet = at(InputAction::k_jet) || up_jet || up_jump_jet;
    keys.move_left = at(InputAction::k_move_left);
    keys.move_right = at(InputAction::k_move_right);
    keys.move_forward = at(InputAction::k_move_forward);
    keys.move_back = at(InputAction::k_move_back);
    keys.fire = at(InputAction::k_fire);
    keys.reload = at(InputAction::k_reload);
    keys.mark = at(InputAction::k_marker_laser);
    keys.arm = at(InputAction::k_throw) || at(InputAction::k_weapon_slot_arm);
    return keys;
}

HudKeyLevels hudKeyLevelsFromInput(PlayerInputState const& input) {
    HudKeyLevels keys;
    keys.up = input.controls.thrust_z > 0;
    keys.jump = input.intents.jump_pressed;
    keys.down = input.controls.thrust_z < 0;
    keys.ski = input.controls.ski_held;
    keys.jet = input.controls.jet_held;
    keys.move_left = input.controls.move_left;
    keys.move_right = input.controls.move_right;
    keys.move_forward = input.controls.move_forward;
    keys.move_back = input.controls.move_back;
    keys.fire = input.controls.fire_held;
    keys.reload = input.intents.reload_pressed;
    keys.mark = input.controls.laser_held;
    keys.arm = input.intents.throw_held ||
               input.intents.select_slot == static_cast<std::uint8_t>(InventorySlot::k_arm);
    return keys;
}

std::optional<HudKeyLevels> followedReplayKeys(SessionView const& view,
                                               PlayerState const* followed) {
    if (!view.replay_playback.active || followed == nullptr) {
        return std::nullopt;
    }
    for (ReplayAgentInput const& entry : *view.replay_inputs) {
        if (entry.agent_id == followed->spawn.agent_id) {
            HudKeyLevels keys = hudKeyLevelsFromInput(entry.input);
            keys.fire = keys.fire || entry.input.intents.fire_pressed;
            return keys;
        }
    }
    return std::nullopt;
}

HudState buildHudState(HudStateInput const& input) {
    HudState hud_state;
    hud_state.has_player_state = !input.spectating || input.followed != nullptr;
    hud_state.snapshot = input.followed != nullptr ? *input.followed : input.snapshot;
    hud_state.snapshot_presentation =
        input.presentation != nullptr
            ? presentationOf(*input.presentation, hud_state.snapshot.spawn.agent_id)
            : AgentPresentation{};
    hud_state.snapshot_debug = agentDebugOf(input.agent_debug, hud_state.snapshot.spawn.agent_id);
    hud_state.now = input.world_tick;
    hud_state.app_mode = input.app_mode;
    hud_state.pending_suit_type = input.pending_suit_type;
    hud_state.fps = input.fps;
    hud_state.max_fps = input.max_fps;
    hud_state.session_profile = input.session_profile;
    hud_state.projectile_count = input.projectile_count;
    hud_state.ping = input.ping;
    hud_state.layout = input.layout;
    hud_state.crosshair = input.crosshair;
    hud_state.keys = input.keys;
    hud_state.keymap_followed = input.keymap_followed;
    hud_state.weapon_keys = input.weapon_keys;
    hud_state.key_labels = input.key_labels;
    hud_state.hide_melee_slot = input.hide_melee_slot;
    hud_state.hide_arm_slot = input.hide_arm_slot;
    hud_state.show_debug_panel = input.show_debug_panel;
    hud_state.overview = input.overview;
    hud_state.overview_terrain = input.overview_terrain;
    hud_state.overview_structures = input.overview_structures;
    hud_state.play_field = input.play_field;
    hud_state.modal_open = input.modal_open;
    hud_state.speed_unit = input.speed_unit;
    hud_state.bar_stat_visible = input.bar_stat_visible;
    hud_state.live_owned_placed = input.live_owned_placed;
    hud_state.match = input.match;
    hud_state.local_team =
        input.followed != nullptr ? input.followed->spawn.team_id : input.local_team;
    hud_state.flags = input.flags;
    hud_state.fov_deg = input.fov_deg;
    hud_state.compass_yaw_rad =
        hud_state.has_player_state
            ? std::optional<double>(yawFromQuantum(hud_state.snapshot.live.look.view_yaw))
            : std::nullopt;
    hud_state.announcements = input.announcements;
    hud_state.event_log = input.event_log;
    hud_state.spectator_layout = input.spectator_layout;
    hud_state.spectator_rows = input.spectator_rows;
    hud_state.playback = input.playback;
    hud_state.follow_announcement = input.follow_announcement;
    return hud_state;
}

HudStateInput hudStateInputFrom(SessionView const& view, ShellHudInputs const& shell) {
    HudStateInput input;
    input.snapshot = view.local.state;
    input.agent_debug = *view.agent_debug;
    input.world_tick = view.local.world_tick;
    input.spectating = shell.spectating;
    input.followed = shell.followed;
    input.presentation = view.presentation.get();
    input.app_mode = shell.app_mode;
    input.pending_suit_type = shell.pending_suit_type;
    input.fps = shell.fps;
    input.max_fps = shell.max_fps;
    input.session_profile = view.session_profile;
    input.projectile_count = static_cast<int>(view.projectiles->size());
    input.ping = view.ping;
    input.layout = shell.layout;
    input.crosshair = shell.crosshair;
    std::optional<HudKeyLevels> const recorded = followedReplayKeys(view, shell.followed);
    input.keys = recorded.value_or(shell.keys);
    input.keymap_followed = recorded.has_value();
    input.weapon_keys = shell.weapon_keys;
    input.key_labels = shell.key_labels;
    input.hide_melee_slot = view.tutorial.has_value() && view.tutorial->hide_melee;
    input.hide_arm_slot = view.tutorial.has_value() && view.tutorial->hide_arm;
    input.show_debug_panel = shell.show_debug_panel;
    input.overview = shell.overview;
    input.overview_terrain = shell.overview_terrain;
    input.overview_structures = shell.overview_structures;
    input.play_field = shell.play_field;
    input.modal_open = shell.modal_open;
    input.speed_unit = shell.speed_unit;
    input.bar_stat_visible = shell.bar_stat_visible;
    PlayerState const& shown = shell.followed != nullptr ? *shell.followed : view.local.state;
    input.live_owned_placed = livePlacedCountForArm(*view.deployables, shown.spawn.agent_id,
                                                    shown.live.arm.item, shown.spawn.arm_weapon);
    input.match = shell.match;
    input.local_team = view.local.server_team;
    input.flags = view.flags.get();
    input.fov_deg = shell.fov_deg;
    input.announcements = shell.announcements;
    input.event_log = shell.event_log;
    input.spectator_layout = shell.spectator_layout;
    input.spectator_rows = shell.spectator_rows;
    input.playback = view.replay_playback.active ? &view.replay_playback : nullptr;
    input.follow_announcement = shell.follow_announcement;
    return input;
}

}  // namespace unbound::app
