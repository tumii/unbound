#include "src/unbound/app/binding_resolve.hpp"

#include <cstdio>

namespace unbound::app {

namespace {

namespace sh = unbound::shell;
static_assert(sh::k_key_1 == SDL_SCANCODE_1 && sh::k_key_2 == SDL_SCANCODE_2 &&
              sh::k_key_3 == SDL_SCANCODE_3 && sh::k_key_4 == SDL_SCANCODE_4 &&
              sh::k_key_5 == SDL_SCANCODE_5 && sh::k_key_6 == SDL_SCANCODE_6 &&
              sh::k_key_7 == SDL_SCANCODE_7 && sh::k_key_8 == SDL_SCANCODE_8 &&
              sh::k_key_9 == SDL_SCANCODE_9);
static_assert(sh::k_key_unknown == SDL_SCANCODE_UNKNOWN &&
              sh::k_key_return == SDL_SCANCODE_RETURN && sh::k_key_escape == SDL_SCANCODE_ESCAPE &&
              sh::k_key_tab == SDL_SCANCODE_TAB);
static_assert(sh::k_key_f1 == SDL_SCANCODE_F1 && sh::k_key_f2 == SDL_SCANCODE_F2 &&
              sh::k_key_f3 == SDL_SCANCODE_F3 && sh::k_key_f4 == SDL_SCANCODE_F4 &&
              sh::k_key_f5 == SDL_SCANCODE_F5 && sh::k_key_f8 == SDL_SCANCODE_F8 &&
              sh::k_key_f9 == SDL_SCANCODE_F9 && sh::k_key_f10 == SDL_SCANCODE_F10 &&
              sh::k_key_f11 == SDL_SCANCODE_F11);
static_assert(sh::k_key_home == SDL_SCANCODE_HOME && sh::k_key_end == SDL_SCANCODE_END &&
              sh::k_key_right == SDL_SCANCODE_RIGHT && sh::k_key_left == SDL_SCANCODE_LEFT);
static_assert(sh::k_key_kp_enter == SDL_SCANCODE_KP_ENTER && sh::k_key_kp_1 == SDL_SCANCODE_KP_1 &&
              sh::k_key_kp_2 == SDL_SCANCODE_KP_2 && sh::k_key_kp_3 == SDL_SCANCODE_KP_3 &&
              sh::k_key_kp_4 == SDL_SCANCODE_KP_4 && sh::k_key_kp_5 == SDL_SCANCODE_KP_5 &&
              sh::k_key_kp_6 == SDL_SCANCODE_KP_6 && sh::k_key_kp_7 == SDL_SCANCODE_KP_7 &&
              sh::k_key_kp_8 == SDL_SCANCODE_KP_8 && sh::k_key_kp_9 == SDL_SCANCODE_KP_9);
static_assert(sh::k_key_lshift == SDL_SCANCODE_LSHIFT && sh::k_key_lalt == SDL_SCANCODE_LALT &&
              sh::k_key_rshift == SDL_SCANCODE_RSHIFT && sh::k_key_ralt == SDL_SCANCODE_RALT);
static_assert(sh::k_mod_shift == SDL_KMOD_SHIFT && sh::k_mod_ctrl == SDL_KMOD_CTRL &&
              sh::k_mod_alt == SDL_KMOD_ALT && sh::k_mod_gui == SDL_KMOD_GUI);
static_assert(sh::k_button_left == SDL_BUTTON_LEFT && sh::k_button_middle == SDL_BUTTON_MIDDLE &&
              sh::k_button_right == SDL_BUTTON_RIGHT && sh::k_button_x1 == SDL_BUTTON_X1 &&
              sh::k_button_x2 == SDL_BUTTON_X2);
static_assert(sh::buttonMask(sh::k_button_left) == SDL_BUTTON_LMASK &&
              sh::buttonMask(sh::k_button_middle) == SDL_BUTTON_MMASK &&
              sh::buttonMask(sh::k_button_right) == SDL_BUTTON_RMASK &&
              sh::buttonMask(sh::k_button_x1) == SDL_BUTTON_X1MASK &&
              sh::buttonMask(sh::k_button_x2) == SDL_BUTTON_X2MASK);

}  // namespace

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
    out.chat = resolveShellKey(config.bind_chat);
    out.chat_team = resolveShellKey(config.bind_chat_team);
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
    out.loadout[0] = resolveShellKey(config.bind_loadout_1);
    out.loadout[1] = resolveShellKey(config.bind_loadout_2);
    out.loadout[2] = resolveShellKey(config.bind_loadout_3);
    out.loadout[3] = resolveShellKey(config.bind_loadout_4);
    out.loadout[4] = resolveShellKey(config.bind_loadout_5);
    out.loadout[5] = resolveShellKey(config.bind_loadout_6);
    out.loadout[6] = resolveShellKey(config.bind_loadout_7);
    out.loadout[7] = resolveShellKey(config.bind_loadout_8);
    out.loadout[8] = resolveShellKey(config.bind_loadout_9);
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

bool matchesBinding(std::uint32_t pressed, std::uint32_t const (&slots)[2]) {
    if (pressed == SDL_SCANCODE_UNKNOWN) return false;
    return pressed == slots[0] || pressed == slots[1];
}

}  // namespace unbound::app
