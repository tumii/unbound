#include "src/fpsz/input/input_sampler.hpp"

#include <SDL3/SDL.h>

namespace fpsz {

PlayerInputState sampleInput(std::int64_t now_ns, Vec3d const& aim_world_position,
                             WeaponType desired_weapon) {
    bool const* keys = SDL_GetKeyboardState(nullptr);
    SDL_MouseButtonFlags const mouse_buttons = SDL_GetMouseState(nullptr, nullptr);

    PlayerInputState input;
    input.timestamp_ns = now_ns;
    input.move_left = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT];
    input.move_right = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT];
    input.jump_key_held = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_UP];
    input.ski_key_held = keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_DOWN];
    input.jet_modifier_held = keys[SDL_SCANCODE_W] || (mouse_buttons & SDL_BUTTON_RMASK) != 0;
    input.aim_world_position = aim_world_position;
    input.fire_held = (mouse_buttons & SDL_BUTTON_LMASK) != 0;
    input.desired_weapon = desired_weapon;
    input.dash_double_tap_window_ns = k_dash_double_tap_window_ns;
    return input;
}

}  // namespace fpsz
