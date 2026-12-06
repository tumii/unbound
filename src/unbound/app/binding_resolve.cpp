/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/binding_resolve.hpp"

#include <cstdio>

namespace unbound::app {

SDL_Scancode resolveScancode(std::string const& name) {
    if (name.empty()) return SDL_SCANCODE_UNKNOWN;
    SDL_Scancode const code = SDL_GetScancodeFromName(name.c_str());
    if (code == SDL_SCANCODE_UNKNOWN) {
        std::printf("[config] unknown key name '%s' -- left unbound\n", name.c_str());
    }
    return code;
}

unbound::shell::ResolvedKey resolveShellKey(unbound::GameConfig::Binding const& binding) {
    unbound::shell::ResolvedKey out;
    out.keys[0] = resolveScancode(binding.primary);
    out.keys[1] = resolveScancode(binding.secondary);
    out.mouse_mask = mouseMaskForName(binding.primary) | mouseMaskForName(binding.secondary);
    return out;
}

unbound::shell::ShellBindings resolveShellBindings(unbound::GameConfig const& config) {
    unbound::shell::ShellBindings out;
    out.open_menu = resolveShellKey(config.bind_open_menu);
    out.loadout_screen = resolveShellKey(config.bind_loadout_screen);
    out.match_summary = resolveShellKey(config.bind_match_summary);
    out.chat = resolveShellKey(config.bind_chat);
    out.chat_team = resolveShellKey(config.bind_chat_team);
    out.voice_menu = resolveShellKey(config.bind_voice_menu);
    out.respawn = resolveShellKey(config.bind_respawn);
    out.map = resolveShellKey(config.bind_map);
    out.toggle_view = resolveShellKey(config.bind_toggle_view);
    out.view_first = resolveShellKey(config.bind_view_first);
    out.view_third_1 = resolveShellKey(config.bind_view_third_1);
    out.view_third_2 = resolveShellKey(config.bind_view_third_2);
    out.view_third_3 = resolveShellKey(config.bind_view_third_3);
    out.toggle_slice_view = resolveShellKey(config.bind_toggle_slice_view);
    out.screenshot = resolveShellKey(config.bind_screenshot);
    out.time_faster = resolveShellKey(config.bind_time_faster);
    out.time_slower = resolveShellKey(config.bind_time_slower);
    out.time_reset = resolveShellKey(config.bind_time_reset);
    out.time_pause = resolveShellKey(config.bind_time_pause);
    out.replay_record = resolveShellKey(config.bind_replay_record);
    out.replay_save_ring = resolveShellKey(config.bind_replay_save_ring);
    out.replay_back = resolveShellKey(config.bind_replay_back);
    out.replay_forward = resolveShellKey(config.bind_replay_forward);
    out.replay_start = resolveShellKey(config.bind_replay_start);
    out.replay_end = resolveShellKey(config.bind_replay_end);
    out.spec_next_team_1 = resolveShellKey(config.bind_spec_next_team_1);
    out.spec_next_team_2 = resolveShellKey(config.bind_spec_next_team_2);
    out.spec_prev_team_1 = resolveShellKey(config.bind_spec_prev_team_1);
    out.spec_prev_team_2 = resolveShellKey(config.bind_spec_prev_team_2);
    out.spec_top_view = resolveShellKey(config.bind_spec_top_view);
    out.spec_first_person = resolveShellKey(config.bind_spec_first_person);
    out.spec_third_person = resolveShellKey(config.bind_spec_third_person);
    out.spec_freelook = resolveShellKey(config.bind_spec_freelook);
    out.spec_toggle_free = resolveShellKey(config.bind_spec_toggle_free);
    out.spec_next = resolveShellKey(config.bind_spec_next);
    out.spec_slower = resolveShellKey(config.bind_spec_slower);
    out.spec_faster = resolveShellKey(config.bind_spec_faster);
    out.spec_pause = resolveShellKey(config.bind_spec_pause);
    out.spec_speed_reset = resolveShellKey(config.bind_spec_speed_reset);
    out.spec_hud = resolveShellKey(config.bind_spec_hud);
    out.spec_fly_boost = resolveShellKey(config.bind_spec_fly_boost);
    out.loadout[0] = resolveShellKey(config.bind_loadout_1);
    out.loadout[1] = resolveShellKey(config.bind_loadout_2);
    out.loadout[2] = resolveShellKey(config.bind_loadout_3);
    out.loadout[3] = resolveShellKey(config.bind_loadout_4);
    out.loadout[4] = resolveShellKey(config.bind_loadout_5);
    out.loadout[5] = resolveShellKey(config.bind_loadout_6);
    out.loadout[6] = resolveShellKey(config.bind_loadout_7);
    out.loadout[7] = resolveShellKey(config.bind_loadout_8);
    out.loadout[8] = resolveShellKey(config.bind_loadout_9);
    out.voice_grid[0] = resolveShellKey(config.bind_voice_top_1);
    out.voice_grid[1] = resolveShellKey(config.bind_voice_top_2);
    out.voice_grid[2] = resolveShellKey(config.bind_voice_top_3);
    out.voice_grid[3] = resolveShellKey(config.bind_voice_top_4);
    out.voice_grid[4] = resolveShellKey(config.bind_voice_top_5);
    out.voice_grid[5] = resolveShellKey(config.bind_voice_mid_1);
    out.voice_grid[6] = resolveShellKey(config.bind_voice_mid_2);
    out.voice_grid[7] = resolveShellKey(config.bind_voice_mid_3);
    out.voice_grid[8] = resolveShellKey(config.bind_voice_mid_4);
    out.voice_grid[9] = resolveShellKey(config.bind_voice_mid_5);
    out.voice_grid[10] = resolveShellKey(config.bind_voice_bot_1);
    out.voice_grid[11] = resolveShellKey(config.bind_voice_bot_2);
    out.voice_grid[12] = resolveShellKey(config.bind_voice_bot_3);
    out.voice_grid[13] = resolveShellKey(config.bind_voice_bot_4);
    out.voice_grid[14] = resolveShellKey(config.bind_voice_bot_5);
    return out;
}

SDL_MouseButtonFlags mouseMaskForName(std::string const& name) {
    if (name == "Mouse Left") return SDL_BUTTON_LMASK;
    if (name == "Mouse Middle") return SDL_BUTTON_MMASK;
    if (name == "Mouse Right") return SDL_BUTTON_RMASK;
    if (name == "Mouse X1") return SDL_BUTTON_X1MASK;
    if (name == "Mouse X2") return SDL_BUTTON_X2MASK;
    return 0;
}

std::uint8_t wheelMaskForName(std::string const& name) {
    if (name == "Mouse Wheel Up") return unbound::k_wheel_up_bit;
    if (name == "Mouse Wheel Down") return unbound::k_wheel_down_bit;
    return 0;
}

void resolveAction(unbound::GameConfig::Binding const& binding,
                   unbound::InputBindings::Action* out) {
    out->keys[0] = SDL_SCANCODE_UNKNOWN;
    out->keys[1] = SDL_SCANCODE_UNKNOWN;
    out->mouse_mask = 0;
    out->wheel_mask = 0;
    int key_slot = 0;
    for (std::string const* name : {&binding.primary, &binding.secondary}) {
        if (name->empty()) continue;
        SDL_MouseButtonFlags const mouse_mask = mouseMaskForName(*name);
        std::uint8_t const wheel_mask = wheelMaskForName(*name);
        if (mouse_mask != 0) {
            out->mouse_mask |= mouse_mask;
        } else if (wheel_mask != 0) {
            out->wheel_mask |= wheel_mask;
        } else {
            out->keys[key_slot++] = resolveScancode(*name);
        }
    }
}

}  // namespace unbound::app
