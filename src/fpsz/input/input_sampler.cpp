#include "src/fpsz/input/input_sampler.hpp"

#include <SDL3/SDL.h>

#include <cmath>

namespace fpsz {

PlayerInputState sampleInput(TickPoint now, Vec3d const& aim_world_target,
                             WeaponType desired_weapon) {
    bool const* keys = SDL_GetKeyboardState(nullptr);
    SDL_MouseButtonFlags const mouse_buttons = SDL_GetMouseState(nullptr, nullptr);

    PlayerInputState input;
    input.timestamp = now;
    input.move_left = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT];
    input.move_right = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT];
    input.jump_key_held = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_UP];
    input.ski_key_held = keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_DOWN];
    input.jet_modifier_held = keys[SDL_SCANCODE_W] || (mouse_buttons & SDL_BUTTON_RMASK) != 0;
    // Round the cursor-world point into fixed-point mm: exact to serialize and
    // identical client/server, so the {base, target} aim is pixel-perfect.
    input.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(aim_world_target.x)),
                                              exactLengthFromMm(std::llround(aim_world_target.y)),
                                              exactLengthFromMm(std::llround(aim_world_target.z))};
    input.fire_held = (mouse_buttons & SDL_BUTTON_LMASK) != 0;
    input.desired_weapon = desired_weapon;
    input.dash_double_tap_window = k_dash_double_tap_window;
    return input;
}

}  // namespace fpsz
